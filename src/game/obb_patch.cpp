#include "game/obb_patch.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "core/common.h"
#include "core/crc32.h"
#include "game/custom_music.h"
#include "game/paths.h"
#include "game/prefs.h"
#include "game/setup.h"
#include "hle/file_cache.h"

namespace game::obb_patch {

namespace {

u16 rd16(const std::string& s, size_t o) { return (u16)((u8)s[o] | (u8)s[o + 1] << 8); }
u32 rd32(const std::string& s, size_t o) { return (u32)rd16(s, o) | (u32)rd16(s, o + 2) << 16; }
void wr16(std::string& s, size_t o, u16 v) { s[o] = (char)(v & 0xFF), s[o + 1] = (char)(v >> 8); }
void wr32(std::string& s, size_t o, u32 v) { wr16(s, o, (u16)v), wr16(s, o + 2, (u16)(v >> 16)); }
void put16(std::string& s, u16 v) { s.push_back((char)(v & 0xFF)), s.push_back((char)(v >> 8)); }
void put32(std::string& s, u32 v) { put16(s, (u16)v), put16(s, (u16)(v >> 16)); }

// FNV-1 (32-bit), the hash of each SBIN chunk.
u32 fnv1(const std::string& s) {
    u32 h = 0x811C9DC5u;
    for (unsigned char c : s) h = (h * 0x01000193u) ^ c;
    return h;
}

// ---- texts ---------------------------------------------------------------------
bool is_key(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}

// Lower-case letters anywhere (Latin or Cyrillic), or a script without case
// (CJK, Hangul, kana): then "Switch", else "SWITCH" (a title in capitals).
bool mixed_case(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        u32 c = (u8)s[i];
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (n == 2 && i + 1 < s.size()) c = (c & 0x1F) << 6 | ((u8)s[i + 1] & 0x3F);
        else if (n == 3 && i + 2 < s.size()) c = (c & 0x0F) << 12 | ((u8)s[i + 1] & 0x3F) << 6 | ((u8)s[i + 2] & 0x3F);
        i += n;
        if ((c >= 'a' && c <= 'z') || (c >= 0xDF && c <= 0xFF) || (c >= 0x430 && c <= 0x45F)) return true;
        if (c >= 0x2E80) return true;  // CJK, kana, Hangul
    }
    return false;
}

void replace_all(std::string& s, const std::string& from, const std::string& to) {
    for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size())) s.replace(p, from.size(), to);
}

// The Options screen's MORE GAMES button (EA's other games, online) opens the
// port's achievements instead (0.4.0, game/port_menu.h): its text in each of
// the game's languages, in capitals as the other Options buttons.
const char* achievements_text(const std::string& lang, bool caps) {
    if (lang == "FRE_FR") return caps ? "SUCC\xC3\x88S" : "Succ\xC3\xA8s";
    if (lang == "GER_DE") return caps ? "ERFOLGE" : "Erfolge";
    if (lang == "ITA_IT") return caps ? "OBIETTIVI" : "Obiettivi";
    if (lang == "SPA_ES") return caps ? "LOGROS" : "Logros";
    if (lang == "POR_BR") return caps ? "CONQUISTAS" : "Conquistas";
    if (lang == "DUT_NL") return caps ? "PRESTATIES" : "Prestaties";
    if (lang == "RUS_RU")  // ДОСТИЖЕНИЯ, Достижения
        return caps ? "\xD0\x94\xD0\x9E\xD0\xA1\xD0\xA2\xD0\x98\xD0\x96\xD0\x95\xD0\x9D\xD0\x98\xD0\xAF"
                    : "\xD0\x94\xD0\xBE\xD1\x81\xD1\x82\xD0\xB8\xD0\xB6\xD0\xB5\xD0\xBD\xD0\xB8\xD1\x8F";
    if (lang == "JPN_JP") return "\xE5\xAE\x9F\xE7\xB8\xBE";  // 実績
    if (lang == "KOR_KR") return "\xEC\x97\x85\xEC\xA0\x81";  // 업적
    if (lang == "CHS_CN") return "\xE6\x88\x90\xE5\xB0\xB1";  // 成就
    return caps ? "ACHIEVEMENTS" : "Achievements";
}

// The pause menu's HELP button opens the port's save states instead (0.4.0;
// the help pages stay in the Options screen).
const char* states_text(const std::string& lang) {
    if (lang == "FRE_FR") return "SAUVEGARDES";
    if (lang == "GER_DE") return "SPEICHERST\xC3\x84NDE";
    if (lang == "ITA_IT") return "STATI";
    if (lang == "SPA_ES") return "ESTADOS";
    if (lang == "POR_BR") return "ESTADOS";
    if (lang == "DUT_NL") return "SAVE STATES";
    if (lang == "RUS_RU") return "\xD0\xA1\xD0\x9E\xD0\xA5\xD0\xA0\xD0\x90\xD0\x9D\xD0\x95\xD0\x9D\xD0\x98\xD0\xAF";  // СОХРАНЕНИЯ
    if (lang == "JPN_JP") return "\xE3\x82\xBB\xE3\x83\xBC\xE3\x83\x96";  // セーブ
    if (lang == "KOR_KR") return "\xEC\xA0\x80\xEC\x9E\xA5";  // 저장
    if (lang == "CHS_CN") return "\xE5\xAD\x98\xE6\xA1\xA3";  // 存档
    return "SAVE STATES";
}

// The Options screen's USAGE SHARING button (EA's usage statistics, sent
// online: the port is offline) opens the port's GAME SETTINGS instead (0.4.0,
// game/settings_page.h).
const char* settings_text(const std::string& lang) {
    if (lang == "FRE_FR") return "PARAM\xC3\x88TRES DU JEU";
    if (lang == "GER_DE") return "SPIELEINSTELLUNGEN";
    if (lang == "ITA_IT") return "IMPOSTAZIONI DI GIOCO";
    if (lang == "SPA_ES") return "AJUSTES DEL JUEGO";
    if (lang == "POR_BR") return "CONFIGURA\xC3\x87\xC3\x95""ES DO JOGO";
    if (lang == "DUT_NL") return "SPELINSTELLINGEN";
    if (lang == "RUS_RU")  // НАСТРОЙКИ ИГРЫ
        return "\xD0\x9D\xD0\x90\xD0\xA1\xD0\xA2\xD0\xA0\xD0\x9E\xD0\x99\xD0\x9A\xD0\x98 \xD0\x98\xD0\x93\xD0\xA0\xD0\xAB";
    if (lang == "JPN_JP") return "\xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0\xE8\xA8\xAD\xE5\xAE\x9A";  // ゲーム設定
    if (lang == "KOR_KR") return "\xEA\xB2\x8C\xEC\x9E\x84 \xEC\x84\xA4\xEC\xA0\x95";  // 게임 설정
    if (lang == "CHS_CN") return "\xE6\xB8\xB8\xE6\x88\x8F\xE8\xAE\xBE\xE7\xBD\xAE";  // 游戏设置
    return "GAME SETTINGS";
}

// The new text for a string pair, or the old one.
std::string new_text(const std::string& key, const std::string& value, const std::string& lang) {
    // The button shows UI_MORE_GAMES in capitals; OPTIONS_BUTTON_MOREGAMES too,
    // in case another screen shows that one.
    if (key == "OPTIONS_BUTTON_MOREGAMES") return achievements_text(lang, true);
    if (key == "UI_MORE_GAMES") return achievements_text(lang, false);
    if (key == "PAUSE_BUTTON_HELP") return states_text(lang);
    if (key == "OPTIONS_BUTTON_USAGESHARING") return settings_text(lang);
    // The button labels of the controls pages.
    if (key == "UI_MOGA_START") return "+";
    if (key == "UI_MOGA_SELECT") return "-";
    std::string v = value;
    // "Tap the Start button to" PAUSE: the Switch's pause button is +.
    if (key == "TUTORIAL_MOGA_PAUSE_DESCRIPTION")
        for (const char* start : {"START", "Start", "\xE5\xBC\x80\xE5\xA7\x8B" /* 开始 */, "\xEC\x8B\x9C\xEC\x9E\x91" /* 시작 */}) {
            const size_t p = v.find(start);
            if (p != std::string::npos) {
                v.replace(p, std::strlen(start), "+");
                break;
            }
        }
    if (v.find("MOGA") != std::string::npos) replace_all(v, "MOGA", mixed_case(v) ? "Switch" : "SWITCH");
    return v;
}

// The menu controls page (Options > Controls) has a callout line for each face
// button, placed for the MOGA's arrangement (Y top, X left, B right, A
// bottom). The port's picture has the Switch's (X top, Y left, A right, B
// bottom), so the texts at the ends of those lines trade places: the line to
// the top button now says what X does, and so on.
const std::pair<const char*, const char*> kSwapped[] = {
    {"MOGA_CONTROLS_SHOP", "MOGA_CONTROLS_MOST_WANTED"},
    {"MOGA_CONTROLS_BACK", "MOGA_CONTROLS_CONFIRM"},
};

// SBIN chunks: tag, size, FNV-1 hash, data.
struct Chunk {
    std::string tag, data;
};
// Each chunk starts at a multiple of 4 bytes (zero padding before it if
// needed).
bool split_chunks(const std::string& sbin, std::vector<Chunk>& chunks) {
    if (sbin.size() < 8 || sbin.compare(0, 4, "SBIN") != 0) return false;
    for (size_t p = 8; p + 12 <= sbin.size();) {
        const u32 size = rd32(sbin, p + 4);
        if (p + 12 + size > sbin.size()) return false;
        chunks.push_back({sbin.substr(p, 4), sbin.substr(p + 12, size)});
        p += 12 + size;
        while (p % 4 && p < sbin.size() && sbin[p] == 0) p++;
    }
    return true;
}
std::string join_chunks(const std::string& sbin, const std::vector<Chunk>& chunks) {
    std::string out = sbin.substr(0, 8);
    for (const Chunk& c : chunks) {
        while (out.size() % 4) out.push_back('\0');
        out += c.tag;
        put32(out, (u32)c.data.size());
        put32(out, fnv1(c.data));
        out += c.data;
    }
    return out;
}

}  // namespace

namespace {
std::mutex g_texts_mutex;
std::unordered_map<std::string, std::string> g_texts[2];  // English, Spanish: key -> text
}  // namespace

std::string game_text(const std::string& key, bool spanish) {
    std::lock_guard lk(g_texts_mutex);
    auto& m = g_texts[spanish ? 1 : 0];
    auto it = m.find(key);
    if (it != m.end()) return it->second;
    if (spanish) {
        auto en = g_texts[0].find(key);
        if (en != g_texts[0].end()) return en->second;
    }
    return {};
}

std::string patch_string_table(const std::string& sbin, int* changed, const std::string& lang) {
    if (changed) *changed = 0;
    std::vector<Chunk> chunks;
    if (!split_chunks(sbin, chunks)) return sbin;
    Chunk *chdr = nullptr, *cdat = nullptr, *data = nullptr;
    for (Chunk& c : chunks) {
        if (c.tag == "CHDR") chdr = &c;
        if (c.tag == "CDAT") cdat = &c;
        if (c.tag == "DATA") data = &c;
    }
    if (!chdr || !cdat || !data || chdr->data.size() % 8) return sbin;
    const size_t n = chdr->data.size() / 8;
    std::vector<std::string> strs(n);
    for (size_t i = 0; i < n; i++) {
        const u32 off = rd32(chdr->data, i * 8), len = rd32(chdr->data, i * 8 + 4);
        if ((u64)off + len > cdat->data.size()) return sbin;
        strs[i] = cdat->data.substr(off, len);
    }
    // StringPair records in DATA: string ids of the key and of the text,
    // then 0xFFFFFFFF. Texts are shared: "START" is the text of UI_MOGA_START
    // and of the race's HUD_INGAME_START, "CONFIRM" of a MOGA key and of the
    // age gate's button. So a change never touches a shared string: the new
    // text is added to the table and only that key's record points at it.
    struct Record {
        size_t at;
        u16 key, text;
    };
    std::vector<Record> records;
    std::unordered_map<std::string, std::string> text_of;  // key -> its original text
    for (size_t p = 0; p + 8 <= data->data.size(); p += 4) {
        if (rd32(data->data, p + 4) != 0xFFFFFFFFu) continue;
        const u16 k = rd16(data->data, p), v = rd16(data->data, p + 2);
        if (k < n && v < n && is_key(strs[k])) {
            records.push_back({p, k, v});
            text_of.emplace(strs[k], strs[v]);
        }
    }
    if (lang == "ENG_US" || lang == "SPA_ES") {  // kept for the port's pages (event names)
        std::lock_guard lk(g_texts_mutex);
        g_texts[lang == "SPA_ES" ? 1 : 0] = text_of;
    }
    std::unordered_map<std::string, std::string> swapped;  // key -> the text it shows now
    for (const auto& [k1, k2] : kSwapped)
        if (text_of.count(k1) && text_of.count(k2)) {
            swapped[k1] = text_of[k2];
            swapped[k2] = text_of[k1];
        }
    std::unordered_map<std::string, u16> added;  // new text -> its string id
    u32 next_id = (u32)n;
    int count = 0;
    for (const Record& r : records) {
        const std::string& key = strs[r.key];
        const auto sw = swapped.find(key);
        const std::string text = sw != swapped.end() ? sw->second : new_text(key, strs[r.text], lang);
        if (text == strs[r.text]) continue;
        auto it = added.find(text);
        if (it == added.end()) {
            if (next_id > 0xFFFF) break;  // string ids are 16-bit
            put32(chdr->data, (u32)cdat->data.size());
            put32(chdr->data, (u32)text.size());
            cdat->data += text;
            cdat->data.push_back('\0');
            it = added.emplace(text, (u16)next_id++).first;
        }
        wr16(data->data, r.at + 2, it->second);
        count++;
        static const bool dump = std::getenv("NFSMW_OBB_PATCH_DUMP") != nullptr;  // debugging: every change
        if (dump) LOGD("OBB text: %s: \"%s\" -> \"%s\"", key.c_str(), strs[r.text].c_str(), text.c_str());
    }
    if (changed) *changed = count;
    if (!count) return sbin;
    return join_chunks(sbin, chunks);
}

namespace {

// One field of one object in the layouts file's DATA chunk: the object's
// index (its place in OHDR), the byte offset in the object, the size (2 or 4)
// and the value it has in 1.3.128 and the new one. Floats as their bits.
struct Edit {
    u32 object, offset, size, from, to;
};
u32 bits(float f) {
    u32 b;
    std::memcpy(&b, &f, 4);
    return b;
}
// Entities: type (u16), entity id (u16 + 2), then the rectangle: top-left x,
// y, anchor x, anchor y, bottom-right x, y, anchor x, anchor y (floats; layout
// units around the page's centre).
constexpr u32 kTlX = 6, kTlY = 10, kBrX = 22, kBrY = 26;
void move_rect(std::vector<Edit>& e, u32 obj, float x0, float y0, float x1, float y1, float nx0, float ny0,
               float nx1, float ny1) {
    e.push_back({obj, kTlX, 4, bits(x0), bits(nx0)});
    e.push_back({obj, kTlY, 4, bits(y0), bits(ny0)});
    e.push_back({obj, kBrX, 4, bits(x1), bits(nx1)});
    e.push_back({obj, kBrY, 4, bits(y1), bits(ny1)});
}
void shift_y(std::vector<Edit>& e, u32 obj, float x0, float y0, float x1, float y1, float dy) {
    move_rect(e, obj, x0, y0, x1, y1, x0, y0 + dy, x1, y1 + dy);
}

// The changes to the two controller pages, so that every callout line ends on
// its button in the port's picture (game/controller_art.h): the Switch's
// arrangement, with - and + at the top.
std::vector<Edit> layout_edits() {
    std::vector<Edit> e;
    constexpr u32 kHalignCentre = 1, kHalignRight = 2;
    constexpr u32 kGuideLeft = 1438, kGuideLeft2 = 1441;  // string ids: options_help_guide_left / _left2
    // Game controls page (options_help_moga_game).
    // Drift: the line ends on A, now right of the cluster.
    move_rect(e, 14723, 70, -6, 203, 14, 95.5f, -6, 203, 14);
    // Pause: "Tap the + button to" and PAUSE above the picture, its line down
    // to + at the top (a line that ends at its lower right).
    move_rect(e, 14705, -203, 74, -52, 94, -35, -53.1f, 27.3f, -33.1f);
    e.push_back({14706, 2, 2, kGuideLeft2, kGuideLeft});
    move_rect(e, 14668, -226, 53, -144, 88, -54, -80, 34, -70);
    e.push_back({14669, 2, 4, kHalignRight, kHalignCentre});
    move_rect(e, 14663, -145, 96, -145, 96, -10, -67, -10, -67);
    e.push_back({14664, 2, 4, kHalignRight, kHalignCentre});
    // Menu controls page (options_help_moga_menu): everything 20 units lower,
    // where the game controls page has its picture, so that there is room
    // above it.
    shift_y(e, 14752, -141, -79, 142, 89, 20);   // the picture
    shift_y(e, 14762, 158, -75, 215, -55, 20);   // MENU (right)
    shift_y(e, 14772, 142, -49, 203, -30, 20);   // SHOP (the top button's line)
    shift_y(e, 14777, -170, -75, -170, -75, 20); // MENU (left)
    shift_y(e, 14782, 54, 95, 54, 94, 20);       // MOST WANTED
    shift_y(e, 14787, 142, 94, 142, 94, 20);     // CONFIRM
    shift_y(e, 14792, -133, -39, -133, -39, 20); // NAVIGATION
    shift_y(e, 14797, 147, 18, 208, 37, 20);     // BACK
    shift_y(e, 14802, -217, -81, -58, -61, 20);  // their lines
    shift_y(e, 14808, -228, -47, -74, -27, 20);
    shift_y(e, 14814, -12, 31, 87, 51, 20);
    shift_y(e, 14832, 55, -83, 206, -63, 20);
    shift_y(e, 14838, 70, -55, 203, -35, 20);
    shift_y(e, 14844, 47, 38, 132, 58, 20);
    shift_y(e, 14850, 90, -5, 207, 15, 20);
    // ORIGIN (- , the EA Origin account: offline in the port): off the page.
    move_rect(e, 14767, -161, 43, -161, 43, -4000, 43, -4000, 43);
    move_rect(e, 14820, -214, 21, -52, 41, -4000, 21, -3900, 41);
    // EASYDRIVE (+): above the picture, its line down to +, as on the game page.
    move_rect(e, 14826, -214, 53, -52, 73, -35, -53.1f, 27.3f, -33.1f);
    e.push_back({14827, 2, 2, kGuideLeft2, kGuideLeft});
    move_rect(e, 14757, -129, 76, -129, 76, -12, -66, -12, -66);
    e.push_back({14758, 2, 4, kHalignRight, kHalignCentre});
    // The map's EasyDrive button: its label, now "+" instead of "START", in
    // the larger font and moved right, to the middle of the round button
    // ("START" filled it from its left edge).
    constexpr u32 kFontBlack8 = 321, kFontBlack12 = 146;  // string ids: mw_black_8 / _12
    move_rect(e, 1855, 6, 18, 39, 28, 19, 18, 52, 28);
    e.push_back({1856, 10, 2, kFontBlack8, kFontBlack12});
    // 0.4.0: the Options screen's MORE GAMES button is now ACHIEVEMENTS (the
    // port's page): the EA logo at its right end (btn_more_games) off the page.
    move_rect(e, 3914, -42, -8, -9, 8, -4042, -8, -4009, 8);
    return e;
}

}  // namespace

std::string patch_layouts(const std::string& sbin, int* changed) {
    if (changed) *changed = 0;
    std::vector<Chunk> chunks;
    if (!split_chunks(sbin, chunks)) return sbin;
    Chunk *data = nullptr, *ohdr = nullptr;
    for (Chunk& c : chunks) {
        if (c.tag == "DATA") data = &c;
        if (c.tag == "OHDR") ohdr = &c;
    }
    if (!data || !ohdr) return sbin;
    // OHDR: each object's start in DATA, in bits.
    const std::vector<Edit> edits = layout_edits();
    auto where = [&](const Edit& ed, size_t& at) {
        if ((u64)ed.object * 4 + 4 > ohdr->data.size()) return false;
        at = rd32(ohdr->data, ed.object * 4) / 8 + ed.offset;
        return at + ed.size <= data->data.size();
    };
    for (const Edit& ed : edits) {  // all or nothing: a different file stays as it is
        size_t at = 0;
        if (!where(ed, at)) return sbin;
        const u32 now = ed.size == 2 ? rd16(data->data, at) : rd32(data->data, at);
        if (now != ed.from) {
            LOGW("OBB: the controls pages' layout is not the one the port knows (object %u); left as it is",
                 ed.object);
            return sbin;
        }
    }
    for (const Edit& ed : edits) {
        size_t at = 0;
        where(ed, at);
        if (ed.size == 2) wr16(data->data, at, (u16)ed.to);
        else wr32(data->data, at, ed.to);
    }
    if (changed) *changed = 1;
    return join_chunks(sbin, chunks);
}

// ---- playlists ------------------------------------------------------------------
// playlists.sb is a tree of objects in DATA, each found through OHDR (its
// start in bits, the low 3 bits its kind: 1 a dictionary, 2 an array):
//   dictionary: u16 count, u16 size in bytes, then per entry u16 key (a string
//               id), u16 type (0x0D string, 0x0F object), u32 offset of the
//               value in the object, and the value there (u16 string id or
//               u32 object index)
//   array:      u16 type, u16 0, u32 count, the values (u32 object indices)
// The root's Playlists array holds one dictionary per playlist {name,
// Tracks}, Tracks an array of track dictionaries {filePath, artist, title}.
std::string patch_playlists(const std::string& sbin, const std::vector<PlaylistTrack>& tracks, bool only,
                            int* added) {
    if (added) *added = 0;
    if (tracks.empty()) return sbin;
    std::vector<Chunk> chunks;
    if (!split_chunks(sbin, chunks)) return sbin;
    Chunk *ohdr = nullptr, *data = nullptr, *chdr = nullptr, *cdat = nullptr;
    for (Chunk& c : chunks) {
        if (c.tag == "OHDR") ohdr = &c;
        if (c.tag == "DATA") data = &c;
        if (c.tag == "CHDR") chdr = &c;
        if (c.tag == "CDAT") cdat = &c;
    }
    if (!ohdr || !data || !chdr || !cdat || ohdr->data.size() % 4 || chdr->data.size() % 8) return sbin;
    const std::string& D = data->data;
    const u32 objects = (u32)(ohdr->data.size() / 4);
    std::vector<std::string> strs;
    for (size_t i = 0; i + 8 <= chdr->data.size(); i += 8) {
        const u32 off = rd32(chdr->data, i), len = rd32(chdr->data, i + 4);
        if ((u64)off + len > cdat->data.size()) return sbin;
        strs.push_back(cdat->data.substr(off, len));
    }
    auto sid = [&](const char* s) -> int {
        for (size_t i = 0; i < strs.size(); i++)
            if (strs[i] == s) return (int)i;
        return -1;
    };
    auto start = [&](u32 obj, u32 kind) -> long {
        if (obj >= objects) return -1;
        const u32 v = rd32(ohdr->data, obj * 4);
        if ((v & 7) != kind || v / 8 + 4 > D.size()) return -1;
        return (long)(v / 8);
    };
    // A dictionary entry's value offset (in DATA), or -1.
    auto entry = [&](long obj_at, int key, u16 type) -> long {
        const u16 count = rd16(D, obj_at), size = rd16(D, obj_at + 2);
        if (obj_at + size > (long)D.size()) return -1;
        long p = obj_at + 4;
        for (u16 i = 0; i < count && p + 8 <= obj_at + size; i++) {
            const u16 k = rd16(D, p), t = rd16(D, p + 2);
            const u32 off = rd32(D, p + 4);
            const long val = obj_at + off;
            const int vsize = t == 0x0D ? 2 : t == 0x0F ? 4 : -1;
            if (vsize < 0 || val + vsize > obj_at + size) return -1;
            if (k == key && t == type) return val;
            p = val + vsize;
        }
        return -1;
    };
    const int k_playlists = sid("Playlists"), k_name = sid("name"), k_tracks = sid("Tracks"),
              k_path = sid("filePath"), k_artist = sid("artist"), k_title = sid("title"), s_inrace = sid("InRace");
    if (k_playlists < 0 || k_name < 0 || k_tracks < 0 || k_path < 0 || k_artist < 0 || k_title < 0 || s_inrace < 0)
        return sbin;
    const long root = start(0, 1);
    const long lists_val = root < 0 ? -1 : entry(root, k_playlists, 0x0F);
    const long lists = lists_val < 0 ? -1 : start(rd32(D, lists_val), 2);
    if (lists < 0) return sbin;
    long tracks_val = -1;  // where the InRace playlist's Tracks value is
    const u32 n_lists = rd32(D, lists + 4);
    for (u32 i = 0; i < n_lists && lists + 8 + 4 * (i + 1) <= (long)D.size(); i++) {
        const long pl = start(rd32(D, lists + 8 + 4 * i), 1);
        if (pl < 0) continue;
        const long name = entry(pl, k_name, 0x0D);
        if (name >= 0 && rd16(D, name) == s_inrace) tracks_val = entry(pl, k_tracks, 0x0F);
    }
    const long old_list = tracks_val < 0 ? -1 : start(rd32(D, tracks_val), 2);
    if (old_list < 0) {
        LOGW("OBB: the game's race playlist was not found; the player's songs are not added");
        return sbin;
    }
    std::vector<u32> list;
    if (!only)
        for (u32 i = 0, n = rd32(D, old_list + 4); i < n && old_list + 8 + 4 * (i + 1) <= (long)D.size(); i++)
            list.push_back(rd32(D, old_list + 8 + 4 * i));
    // New strings, track dictionaries and the new array, at the end.
    auto add_string = [&](const std::string& s) -> u16 {
        for (size_t i = 1; i < strs.size(); i++)
            if (strs[i] == s) return (u16)i;
        put32(chdr->data, (u32)cdat->data.size());
        put32(chdr->data, (u32)s.size());
        cdat->data += s;
        cdat->data.push_back('\0');
        strs.push_back(s);
        return (u16)(strs.size() - 1);
    };
    std::string& W = data->data;
    u32 next = objects;
    for (const PlaylistTrack& t : tracks) {
        if (strs.size() + 3 > 0xFFFF) break;
        while (W.size() % 4) W.push_back('\0');
        const u16 path = add_string(t.zip_name), artist = add_string(t.artist), title = add_string(t.title);
        std::string o;
        put16(o, 3), put16(o, 34);
        put16(o, (u16)k_path), put16(o, 0x0D), put32(o, 12), put16(o, path);
        put16(o, (u16)k_artist), put16(o, 0x0D), put32(o, 22), put16(o, artist);
        put16(o, (u16)k_title), put16(o, 0x0D), put32(o, 32), put16(o, title);
        o.append(2, '\0');
        put32(ohdr->data, (u32)W.size() * 8 + 1);
        W += o;
        list.push_back(next++);
    }
    while (W.size() % 4) W.push_back('\0');
    put32(ohdr->data, (u32)W.size() * 8 + 2);
    put16(W, 0x0F), put16(W, 0), put32(W, (u32)list.size());
    for (u32 v : list) put32(W, v);
    wr32(W, (size_t)tracks_val, next);  // InRace's Tracks: the new array
    if (added) *added = (int)(next - objects);
    return join_chunks(sbin, chunks);
}

namespace {

bool read_at(FILE* f, u64 off, size_t n, std::string& out) {
    out.resize(n);
    return fseeko(f, (off_t)off, SEEK_SET) == 0 && std::fread(out.data(), 1, n, f) == n;
}

// The pieces to append to the OBB: the changed entries, stored uncompressed,
// the player's songs (a local header in memory, the data read from the card),
// then the whole zip directory again (pointing at them, with the songs added)
// and its end record.
hle::filecache::Tail build_tail(const std::string& path) {
    const auto t0 = std::chrono::steady_clock::now();
    hle::filecache::Tail tail;
    // The player's songs first: they decide what the playlists get.
    const int mode = prefs::get().custom_music;
    std::vector<custom_music::Track> songs;
    if (mode != custom_music::kOff) songs = custom_music::scan();
    else LOGI("custom music: off (settings.ini: custom_music=off)");
    const auto t_songs = std::chrono::steady_clock::now();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    do {
        if (fseeko(f, 0, SEEK_END) != 0) break;
        const u64 size = (u64)ftello(f);
        const u64 look = std::min<u64>(size, 0xFFFF + 22);
        std::string end;
        if (!read_at(f, size - look, (size_t)look, end)) break;
        size_t e = std::string::npos;
        for (size_t p = end.size() - 22 + 1; p-- > 0;)
            if (rd32(end, p) == 0x06054B50u) {
                e = p;
                break;
            }
        if (e == std::string::npos) break;
        std::string eocd = end.substr(e);
        const u32 cd_size = rd32(eocd, 12), cd_off = rd32(eocd, 16);
        std::string cd;
        if ((u64)cd_off + cd_size > size || !read_at(f, cd_off, cd_size, cd)) break;
        std::string entries;  // the changed entries (local header + data)
        int files = 0, texts = 0, tables = 0, layout_lines = 0, playlist_tracks = 0;
        std::vector<PlaylistTrack> playlist;
        for (const custom_music::Track& t : songs) playlist.push_back({t.zip_name, t.artist, t.title});
        for (size_t p = 0; p + 46 <= cd.size() && rd32(cd, p) == 0x02014B50u;) {
            const u16 method = rd16(cd, p + 10), nlen = rd16(cd, p + 28), xlen = rd16(cd, p + 30), clen = rd16(cd, p + 32);
            const u32 csize = rd32(cd, p + 20), usize = rd32(cd, p + 24), local = rd32(cd, p + 42);
            const std::string name = cd.substr(p + 46, nlen);
            const size_t next = p + 46 + nlen + xlen + clen;
            const bool strings =
                name.rfind("published/stringdata/", 0) == 0 && name.find("/nfsmw_android.sb") != std::string::npos;
            const bool layouts = name == "published/layouts/layouts.sb";
            const bool playlists = name == "published/sounds/music/playlists.sb" && !playlist.empty();
            if ((strings || layouts || playlists) && (method == 0 || method == 8) && usize < (16u << 20)) {
                std::string lh, comp;
                if (read_at(f, local, 30, lh) && rd32(lh, 0) == 0x04034B50u &&
                    read_at(f, (u64)local + 30 + rd16(lh, 26) + rd16(lh, 28), csize, comp)) {
                    std::string plain;
                    if (method == 0) plain = comp;
                    else {
                        plain.resize(usize);
                        if (!setup::inflate_raw(comp.data(), comp.size(), plain.data(), plain.size())) plain.clear();
                    }
                    int n = 0;
                    // published/stringdata/<language>/nfsmw_android.sb
                    const std::string lang = strings ? name.substr(21, name.find('/', 21) - 21) : std::string();
                    const std::string patched =
                        plain.empty() ? plain
                        : strings     ? patch_string_table(plain, &n, lang)
                        : layouts     ? patch_layouts(plain, &n)
                                      : patch_playlists(plain, playlist, mode == custom_music::kOnly, &n);
                    if (n > 0) {
                        const u32 crc = checksum::crc32(0, patched.data(), patched.size());
                        const u32 at = (u32)(size + entries.size());
                        // Local header: stored, no data descriptor.
                        std::string h;
                        put32(h, 0x04034B50u);
                        put16(h, 10);                                // version needed
                        put16(h, (u16)(rd16(cd, p + 8) & 0x0800));   // flags: keep "UTF-8 names" only
                        put16(h, 0);                                 // stored
                        put16(h, rd16(cd, p + 12)), put16(h, rd16(cd, p + 14));  // time, date
                        put32(h, crc), put32(h, (u32)patched.size()), put32(h, (u32)patched.size());
                        put16(h, nlen), put16(h, 0);
                        entries += h + name + patched;
                        // The directory record now points at it.
                        wr16(cd, p + 8, (u16)(rd16(cd, p + 8) & 0x0800));
                        wr16(cd, p + 10, 0);
                        wr32(cd, p + 16, crc);
                        wr32(cd, p + 20, (u32)patched.size());
                        wr32(cd, p + 24, (u32)patched.size());
                        wr32(cd, p + 42, at);
                        files++;
                        if (strings) texts += n, tables++;
                        else if (layouts) layout_lines += n;
                        else playlist_tracks = n;
                    }
                }
            }
            p = next;
        }
        if (!files) break;
        tail.push_back({entries});
        u64 at = size + entries.size();
        // The songs: a local header, then the file itself, read from the card.
        // Only the ones the playlist got (all of them, unless it was full).
        int songs_added = 0;
        u16 count = rd16(eocd, 10);
        std::string song_records;
        for (int i = 0; i < playlist_tracks && i < (int)songs.size(); i++) {
            const custom_music::Track& t = songs[i];
            if (count == 0xFFFF) break;
            const u64 need = 30 + t.zip_name.size() + t.size;
            if (at + need + cd.size() + song_records.size() + 46 + t.zip_name.size() + eocd.size() > 0xFFFFFFFFull) {
                LOGW("custom music: the songs from %s on do not fit (4 GB at most with the game's data)",
                     paths::display(t.path).c_str());
                break;
            }
            std::string h;
            put32(h, 0x04034B50u);
            put16(h, 10), put16(h, 0), put16(h, 0);
            put16(h, 0), put16(h, 0x5821);  // 2024-01-01
            put32(h, t.crc), put32(h, (u32)t.size), put32(h, (u32)t.size);
            put16(h, (u16)t.zip_name.size()), put16(h, 0);
            h += t.zip_name;
            std::string r;
            put32(r, 0x02014B50u);
            put16(r, 20), put16(r, 10), put16(r, 0), put16(r, 0);
            put16(r, 0), put16(r, 0x5821);
            put32(r, t.crc), put32(r, (u32)t.size), put32(r, (u32)t.size);
            put16(r, (u16)t.zip_name.size()), put16(r, 0), put16(r, 0), put16(r, 0), put16(r, 0);
            put32(r, 0), put32(r, (u32)at);
            r += t.zip_name;
            song_records += r;
            hle::filecache::TailPiece header;
            header.bytes = h;
            tail.push_back(header);
            hle::filecache::TailPiece data;
            data.file = t.path;
            data.size = t.size;
            tail.push_back(data);
            at += need;
            count++;
            songs_added++;
        }
        if (songs_added < playlist_tracks)
            LOGW("custom music: %d of %d songs could be added", songs_added, playlist_tracks);
        cd += song_records;
        if (at + cd.size() + eocd.size() > 0xFFFFFFFFull) {  // no zip64
            tail.clear();
            break;
        }
        wr16(eocd, 8, count), wr16(eocd, 10, count);
        wr32(eocd, 12, (u32)cd.size());
        wr32(eocd, 16, (u32)at);
        tail.push_back({cd + eocd});
        LOGI("OBB: %d string tables with %d texts changed for the Switch (MOGA -> Switch, ACHIEVEMENTS, GAME SETTINGS), controller "
             "pages' layout %s, %d of the player's songs in the race playlist, %zu KiB added in memory, %.0f ms "
             "(songs %.0f ms)",
             tables, texts, layout_lines ? "changed" : "left as it is", songs_added,
             (entries.size() + cd.size() + eocd.size()) / 1024,
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
             std::chrono::duration<double, std::milli>(t_songs - t0).count());
        if (songs_added) custom_music::set_added(songs_added);
    } while (false);
    std::fclose(f);
    if (tail.empty()) LOGW("OBB: the game's texts could not be changed for the Switch; they keep saying MOGA");
    return tail;
}

}  // namespace

void start(const std::string& obb_host_path) {
    if (std::getenv("NFSMW_NO_OBB_PATCH")) return;
    hle::filecache::set_tail(obb_host_path, [obb_host_path] { return build_tail(obb_host_path); });
}

}  // namespace game::obb_patch
