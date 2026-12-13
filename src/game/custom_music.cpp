#include "game/custom_music.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

#include "core/common.h"
#include "core/crc32.h"
#include "core/cpu.h"
#include "core/elf.h"
#include "core/hook.h"
#include "core/memory.h"
#include "core/thunks.h"
#include "game/paths.h"

namespace game::custom_music {

namespace {

std::vector<Track> g_tracks;

bool is_dir(const std::string& p) {
    struct stat st {};
    return ::stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
std::atomic<bool> g_playing_custom{false};
std::atomic<int> g_custom_played{0};

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

std::string extension(const std::string& name) {
    const size_t dot = name.rfind('.');
    return dot == std::string::npos ? std::string() : lower(name.substr(dot + 1));
}

// ---- text -------------------------------------------------------------------------
void put_utf8(std::string& out, u32 c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) out += (char)(0xC0 | c >> 6), out += (char)(0x80 | (c & 0x3F));
    else if (c < 0x10000) out += (char)(0xE0 | c >> 12), out += (char)(0x80 | ((c >> 6) & 0x3F)), out += (char)(0x80 | (c & 0x3F));
    else out += (char)(0xF0 | c >> 18), out += (char)(0x80 | ((c >> 12) & 0x3F)), out += (char)(0x80 | ((c >> 6) & 0x3F)), out += (char)(0x80 | (c & 0x3F));
}

// Valid UTF-8 kept, anything else read as Latin-1 (older tags and names).
std::string to_utf8(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const u8 c = (u8)s[i];
        int n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        bool ok = n > 0 && i + n <= s.size();
        for (int k = 1; ok && k < n; k++) ok = ((u8)s[i + k] & 0xC0) == 0x80;
        if (ok && n > 1 && c < 0xC2) ok = false;  // overlong
        if (ok) {
            out.append(s, i, n);
            i += n;
        } else {
            put_utf8(out, c);
            i++;
        }
    }
    return out;
}

// One line of text for the game's menus: no control characters, spaces
// trimmed, at most `max` characters (whole UTF-8 sequences).
std::string clean(const std::string& in, size_t max = 60) {
    std::string s;
    for (char c : in) s += ((u8)c < 0x20 || c == 0x7F) ? ' ' : c;
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    if (a == std::string::npos) return {};
    s = s.substr(a, b - a + 1);
    std::string out;
    size_t chars = 0;
    for (size_t i = 0; i < s.size();) {
        const u8 c = (u8)s[i];
        const size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        if (chars == max) {
            out += "...";
            break;
        }
        out.append(s, i, std::min(n, s.size() - i));
        i += n;
        chars++;
    }
    return out;
}

// ID3v2 text frame: an encoding byte, then the text.
std::string id3_text(const u8* p, size_t n) {
    if (!n) return {};
    const u8 enc = p[0];
    p++, n--;
    std::string out;
    if (enc == 0) {  // Latin-1
        for (size_t i = 0; i < n && p[i]; i++) put_utf8(out, p[i]);
    } else if (enc == 3) {  // UTF-8
        for (size_t i = 0; i < n && p[i]; i++) out += (char)p[i];
        out = to_utf8(out);
    } else {  // UTF-16 with a byte order mark (1) or big-endian (2)
        bool be = enc == 2;
        size_t i = 0;
        if (enc == 1 && n >= 2) {
            if (p[0] == 0xFE && p[1] == 0xFF) be = true, i = 2;
            else if (p[0] == 0xFF && p[1] == 0xFE) be = false, i = 2;
        }
        for (; i + 1 < n; i += 2) {
            u32 c = be ? (u32)p[i] << 8 | p[i + 1] : (u32)p[i + 1] << 8 | p[i];
            if (!c) break;
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) {
                const u32 lo = be ? (u32)p[i + 2] << 8 | p[i + 3] : (u32)p[i + 3] << 8 | p[i + 2];
                if (lo >= 0xDC00 && lo < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00), i += 2;
            }
            put_utf8(out, c);
        }
    }
    return out;
}

u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
u32 syncsafe(const u8* p) { return (u32)(p[0] & 0x7F) << 21 | (u32)(p[1] & 0x7F) << 14 | (u32)(p[2] & 0x7F) << 7 | (p[3] & 0x7F); }
u32 le32(const u8* p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

// Artist and title from an ID3v2 tag (versions 2.2 to 2.4).
void id3v2_tags(const u8* tag, size_t size, std::string& artist, std::string& title) {
    if (size < 10) return;
    const int ver = tag[3];
    const u8 flags = tag[5];
    size_t p = 10;
    if ((flags & 0x40) && ver >= 3 && size >= 14) {  // extended header
        const u32 ext = ver == 4 ? syncsafe(tag + 10) : be32(tag + 10) + 4;
        p += ext;
    }
    while (p + (ver == 2 ? 6 : 10) <= size) {
        std::string id;
        u32 len;
        size_t head;
        if (ver == 2) {
            id.assign((const char*)tag + p, 3);
            len = (u32)tag[p + 3] << 16 | (u32)tag[p + 4] << 8 | tag[p + 5];
            head = 6;
        } else {
            id.assign((const char*)tag + p, 4);
            len = ver == 4 ? syncsafe(tag + p + 4) : be32(tag + p + 4);
            head = 10;
        }
        if (id[0] == 0 || len == 0 || p + head + len > size) break;
        const u8* d = tag + p + head;
        if ((id == "TPE1" || id == "TP1") && artist.empty()) artist = id3_text(d, len);
        if ((id == "TIT2" || id == "TT2") && title.empty()) title = id3_text(d, len);
        p += head + len;
    }
}

// ---- MP3 --------------------------------------------------------------------------
struct Frame {
    int version;  // 3 = MPEG-1, 2 = MPEG-2, 0 = MPEG-2.5
    int layer;    // 1, 2 or 3
    int rate;
    int bytes;
    int samples;
};

bool mp3_frame(const u8* h, Frame& f) {
    if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return false;
    const int ver = (h[1] >> 3) & 3, lay = (h[1] >> 1) & 3, br = h[2] >> 4, sr = (h[2] >> 2) & 3, pad = (h[2] >> 1) & 1;
    if (ver == 1 || lay == 0 || br == 0 || br == 15 || sr == 3) return false;
    if ((h[3] & 3) == 2) return false;  // reserved emphasis
    static const int kBitrate[2][3][15] = {
        {{0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448},
         {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384},
         {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}},
        {{0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256},
         {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160},
         {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}}};
    static const int kRate[4][3] = {{11025, 12000, 8000}, {0, 0, 0}, {22050, 24000, 16000}, {44100, 48000, 32000}};
    f.version = ver;
    f.layer = 4 - lay;
    const int kbps = kBitrate[ver == 3 ? 0 : 1][f.layer - 1][br];
    f.rate = kRate[ver][sr];
    if (f.layer == 1) {
        f.bytes = (12 * kbps * 1000 / f.rate + pad) * 4;
        f.samples = 384;
    } else if (f.layer == 2 || ver == 3) {
        f.bytes = 144 * kbps * 1000 / f.rate + pad;
        f.samples = 1152;
    } else {
        f.bytes = 72 * kbps * 1000 / f.rate + pad;
        f.samples = 576;
    }
    return f.bytes >= 21;
}

bool same_stream(const Frame& a, const Frame& b) { return a.version == b.version && a.layer == b.layer && a.rate == b.rate; }

// A run of `n` frames of the same stream starting at p.
bool chain(const std::vector<u8>& d, size_t p, const Frame& first, int n) {
    for (int i = 0; i < n; i++) {
        Frame f;
        if (p + 4 > d.size() || !mp3_frame(&d[p], f) || !same_stream(f, first)) return false;
        p += f.bytes;
    }
    return true;
}

std::string mmss(double s) {
    char b[16];
    const int t = (int)s;
    std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
    return b;
}

Check check_mp3(const std::vector<u8>& d) {
    Check c;
    size_t p = 0;
    // ID3v2 tags (there can be more than one) and the padding after them.
    for (;;) {
        while (p < d.size() && d[p] == 0) p++;
        if (p + 10 <= d.size() && !std::memcmp(&d[p], "ID3", 3) && d[p + 3] >= 2 && d[p + 3] <= 4) {
            const size_t size = 10 + syncsafe(&d[p + 6]) + ((d[p + 5] & 0x10) ? 10 : 0);
            if (p + size > d.size()) {
                c.why = "its ID3 tag is longer than the file";
                return c;
            }
            if (c.artist.empty() && c.title.empty()) id3v2_tags(&d[p], size, c.artist, c.title);
            p += size;
            continue;
        }
        break;
    }
    // The end of the audio: before an ID3v1 tag ("TAG", 128 bytes at the end)
    // and an APE tag.
    size_t end = d.size();
    if (end >= 128 && !std::memcmp(&d[end - 128], "TAG", 3)) {
        if (c.title.empty()) c.title = to_utf8(std::string((const char*)&d[end - 125], strnlen((const char*)&d[end - 125], 30)));
        if (c.artist.empty()) c.artist = to_utf8(std::string((const char*)&d[end - 95], strnlen((const char*)&d[end - 95], 30)));
        end -= 128;
    }
    // The first frame: where three frames follow one another.
    Frame first{};
    size_t start = std::string::npos;
    for (size_t q = p; q + 4 <= end && q < p + 64 * 1024; q++) {
        Frame f;
        if (mp3_frame(&d[q], f) && chain(d, q, f, 4)) {
            first = f, start = q;
            break;
        }
    }
    if (start == std::string::npos) {
        c.why = "no MP3 audio found in it";
        return c;
    }
    if (first.layer == 1) {
        c.why = "MPEG layer I audio (only layers II and III play)";
        return c;
    }
    // Every frame to the end; damage is skipped up to the next good run.
    u64 frames = 0, samples = 0, damaged = 0;
    double damaged_at = -1;
    size_t q = start;
    while (q + 4 <= end) {
        Frame f;
        if (mp3_frame(&d[q], f) && same_stream(f, first) && q + f.bytes <= end + 1) {
            frames++, samples += f.samples;
            q += f.bytes;
            continue;
        }
        // Not a frame: the rest may be a tag or a few stray bytes at the end.
        if (end - q < 1024 || !std::memcmp(&d[q], "APETAGEX", 8) || !std::memcmp(&d[q], "LYRICS", 6) ||
            !std::memcmp(&d[q], "TAG", 3))
            break;
        size_t r = q + 1;
        while (r + 4 <= end) {
            Frame g;
            if (mp3_frame(&d[r], g) && same_stream(g, first) && chain(d, r, g, 3)) break;
            r++;
        }
        if (damaged_at < 0) damaged_at = (double)samples / first.rate;
        damaged += r - q;
        q = r;
    }
    c.seconds = (double)samples / first.rate;
    if (frames < 40) {
        c.why = "too short (less than a second of audio)";
        return c;
    }
    // A few bad bytes are skipped by the decoder; more is a damaged file.
    if (damaged > 64 * 1024 || damaged * 50 > (u64)(end - start)) {
        c.why = "damaged after " + mmss(damaged_at);
        return c;
    }
    c.ok = true;
    return c;
}

// ---- FLAC -------------------------------------------------------------------------
u8 crc8(const u8* p, size_t n) {
    u8 c = 0;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (u8)(c & 0x80 ? (c << 1) ^ 0x07 : c << 1);
    }
    return c;
}

// A frame header at p: sync, fields that are not reserved, and its CRC-8.
// `first`: the frame's first sample (its frame number times the block size
// for a stream of fixed blocks), `block`: its samples (0 if from STREAMINFO).
bool flac_frame(const std::vector<u8>& d, size_t p, u64* first = nullptr, u32 fixed_block = 0) {
    if (p + 6 > d.size() || d[p] != 0xFF || (d[p + 1] & 0xFE) != 0xF8) return false;
    const bool variable = d[p + 1] & 1;
    const int bs = d[p + 2] >> 4, sr = d[p + 2] & 15, ch = d[p + 3] >> 4, ss = (d[p + 3] >> 1) & 7;
    if (bs == 0 || sr == 15 || ch > 10 || ss == 3 || (d[p + 3] & 1)) return false;
    size_t q = p + 4;
    // The frame or sample number, UTF-8 style (1 to 7 bytes).
    const u8 b = d[q];
    int more = b < 0x80 ? 0 : (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3
             : (b & 0xFC) == 0xF8 ? 4 : (b & 0xFE) == 0xFC ? 5 : b == 0xFE ? 6 : -1;
    if (more < 0 || q + 1 + more > d.size()) return false;
    u64 num = more == 0 ? b : more == 6 ? 0 : (u64)(b & (0x3F >> more));
    for (int k = 1; k <= more; k++) {
        if ((d[q + k] & 0xC0) != 0x80) return false;
        num = num << 6 | (d[q + k] & 0x3F);
    }
    q += 1 + more;
    if (bs == 6) q += 1;
    else if (bs == 7) q += 2;
    if (sr == 12) q += 1;
    else if (sr == 13 || sr == 14) q += 2;
    if (q + 1 > d.size()) return false;
    if (crc8(&d[p], q - p) != d[q]) return false;
    if (first) *first = variable ? num : num * fixed_block;
    return true;
}

Check check_flac(const std::vector<u8>& d) {
    Check c;
    c.flac = true;
    size_t p = 0;
    if (d.size() >= 10 && !std::memcmp(d.data(), "ID3", 3)) p = 10 + syncsafe(&d[6]);  // an ID3 tag before it
    if (p + 4 > d.size() || std::memcmp(&d[p], "fLaC", 4)) {
        c.why = "not a FLAC file";
        return c;
    }
    p += 4;
    bool last = false, have_info = false;
    u32 rate = 0, channels = 0, bits = 0, max_block = 4096, max_frame = 0;
    u64 total = 0;
    while (!last) {
        if (p + 4 > d.size()) {
            c.why = "cut short in its header";
            return c;
        }
        last = d[p] & 0x80;
        const int type = d[p] & 0x7F;
        const u32 len = (u32)d[p + 1] << 16 | (u32)d[p + 2] << 8 | d[p + 3];
        p += 4;
        if (p + len > d.size()) {
            c.why = "cut short in its header";
            return c;
        }
        const u8* b = &d[p];
        if (type == 0 && len >= 34) {
            rate = (u32)b[10] << 12 | (u32)b[11] << 4 | b[12] >> 4;
            channels = ((b[12] >> 1) & 7) + 1;
            bits = (((u32)(b[12] & 1) << 4) | (b[13] >> 4)) + 1;
            total = (u64)(b[13] & 15) << 32 | be32(b + 14);
            max_block = std::max<u32>(16, (u32)b[2] << 8 | b[3]);
            max_frame = (u32)b[7] << 16 | (u32)b[8] << 8 | b[9];
            if (!max_frame) max_frame = 1 << 20;
            have_info = true;
        } else if (type == 4 && len >= 8) {  // Vorbis comments, little-endian
            size_t q = 4 + le32(b);
            if (q + 4 <= len) {
                u32 n = le32(b + q);
                q += 4;
                for (u32 i = 0; i < n && q + 4 <= len; i++) {
                    const u32 l = le32(b + q);
                    q += 4;
                    if (q + l > len) break;
                    std::string kv((const char*)b + q, l);
                    q += l;
                    const size_t eq = kv.find('=');
                    if (eq == std::string::npos) continue;
                    const std::string k = lower(kv.substr(0, eq));
                    if (k == "artist" && c.artist.empty()) c.artist = to_utf8(kv.substr(eq + 1));
                    if (k == "title" && c.title.empty()) c.title = to_utf8(kv.substr(eq + 1));
                }
            }
        } else if (type == 127) {
            c.why = "its header is damaged";
            return c;
        }
        p += len;
    }
    if (!have_info || rate == 0 || rate > 655350) {
        c.why = "its header is damaged";
        return c;
    }
    if (bits != 8 && bits != 16 && bits != 24) {
        c.why = std::to_string(bits) + "-bit FLAC (8, 16 and 24 bits play)";
        return c;
    }
    if (channels > 2) {
        c.why = std::to_string(channels) + " channels (mono and stereo play)";
        return c;
    }
    if (!flac_frame(d, p)) {
        c.why = "no audio after its header";
        return c;
    }
    c.seconds = total ? (double)total / rate : 0;
    // Cut short: the last frame in the file should start near the end of the
    // stream (its sample number within the largest block of the total).
    if (total) {
        u64 last = 0;
        bool found = false;
        const size_t from = d.size() > max_frame + 65536 ? d.size() - max_frame - 65536 : p;
        for (size_t q = from; q + 6 <= d.size(); q++) {
            u64 s0 = 0;
            if (flac_frame(d, q, &s0, max_block)) last = std::max(last, s0), found = true;
        }
        if (!found || last + 2 * (u64)max_block < total) {
            c.why = "cut short after " + mmss((double)last / rate);
            return c;
        }
    }
    if (c.seconds > 0 && c.seconds < 1) {
        c.why = "too short (less than a second of audio)";
        return c;
    }
    c.ok = true;
    return c;
}

// ---- the folder ---------------------------------------------------------------------
void find_files(const std::string& dir, int depth, std::vector<std::string>& out, int& others) {
    DIR* dp = opendir(dir.c_str());
    if (!dp) return;
    while (dirent* e = readdir(dp)) {
        const std::string name = e->d_name;
        if (name.empty() || name[0] == '.') continue;
        const std::string path = dir + "/" + name;
        struct stat st {};
        if (stat(path.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 4) find_files(path, depth + 1, out, others);
            continue;
        }
        const std::string ext = extension(name);
        if (ext == "mp3" || ext == "flac") out.push_back(path);
        else if (ext != "txt" && ext != "jpg" && ext != "png" && ext != "m3u" && ext != "ini") {
            others++;
            LOGI("custom music: %s left out: only MP3 and FLAC play", paths::display(path).c_str());
        }
    }
    closedir(dp);
}

// "Artist - Title" from the file's name.
void from_name(const std::string& path, std::string& artist, std::string& title) {
    std::string name = path.substr(path.rfind('/') + 1);
    name = name.substr(0, name.rfind('.'));
    for (char& ch : name)
        if (ch == '_') ch = ' ';
    // A leading track number: "01 ", "01. ", "01 - ".
    size_t i = 0;
    while (i < name.size() && i < 3 && name[i] >= '0' && name[i] <= '9') i++;
    if (i > 0 && i < name.size() && (name[i] == ' ' || name[i] == '.' || name[i] == '-')) {
        size_t j = i;
        while (j < name.size() && (name[j] == ' ' || name[j] == '.' || name[j] == '-')) j++;
        if (j < name.size()) name = name.substr(j);
    }
    const size_t dash = name.find(" - ");
    if (dash != std::string::npos) {
        artist = to_utf8(name.substr(0, dash));
        title = to_utf8(name.substr(dash + 3));
    } else {
        title = to_utf8(name);
    }
}

// cache/custom_music.txt: what an earlier start found for each file, by path,
// size and time (tab-separated; tabs are never in the texts).
struct Known {
    u64 size = 0;
    s64 mtime = 0;
    Check check;
    u32 crc = 0;
};
std::string cache_path() { return paths::cache_dir() + "/custom_music.txt"; }

std::map<std::string, Known> load_cache() {
    std::map<std::string, Known> m;
    FILE* f = std::fopen(cache_path().c_str(), "rb");
    if (!f) return m;
    char line[4096];
    while (std::fgets(line, sizeof line, f)) {
        std::vector<std::string> v;
        std::string cur;
        for (char* p = line; *p && *p != '\n' && *p != '\r'; p++) {
            if (*p == '\t') v.push_back(cur), cur.clear();
            else cur += *p;
        }
        v.push_back(cur);
        if (v.size() != 10 || v[0] != "2") continue;  // written by this version
        Known k;
        k.size = std::strtoull(v[1].c_str(), nullptr, 10);
        k.mtime = std::strtoll(v[2].c_str(), nullptr, 10);
        k.check.ok = v[3] == "ok";
        k.check.why = k.check.ok ? "" : v[3];
        k.check.flac = v[4] == "flac";
        k.check.seconds = std::atof(v[5].c_str());
        k.crc = (u32)std::strtoul(v[6].c_str(), nullptr, 16);
        k.check.artist = v[7];
        k.check.title = v[8];
        m[v[9]] = k;
    }
    std::fclose(f);
    return m;
}

void save_cache(const std::map<std::string, Known>& m) {
    const std::string tmp = cache_path() + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return;
    auto tabless = [](std::string s) {
        for (char& c : s)
            if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        return s;
    };
    for (const auto& [path, k] : m)
        std::fprintf(f, "2\t%llu\t%lld\t%s\t%s\t%.3f\t%08X\t%s\t%s\t%s\n", (unsigned long long)k.size,
                     (long long)k.mtime, k.check.ok ? "ok" : tabless(k.check.why).c_str(), k.check.flac ? "flac" : "mp3",
                     k.check.seconds, k.crc, tabless(k.check.artist).c_str(), tabless(k.check.title).c_str(),
                     tabless(path).c_str());
    std::fclose(f);
    std::remove(cache_path().c_str());
    std::rename(tmp.c_str(), cache_path().c_str());
}

}  // namespace

std::string folder() { return paths::root() + "/music"; }

Check check_file(const std::string& path, uint32_t* crc_out) {
    Check c;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        c.why = "cannot be read";
        return c;
    }
    std::vector<u8> d;
    fseeko(f, 0, SEEK_END);
    const s64 size = (s64)ftello(f);
    fseeko(f, 0, SEEK_SET);
    if (size <= 0) {
        std::fclose(f);
        c.why = "empty";
        return c;
    }
    if (size > (s64)1024 * 1024 * 1024) {
        std::fclose(f);
        c.why = "larger than 1 GB";
        return c;
    }
    try {
        d.resize((size_t)size);
    } catch (...) {
        std::fclose(f);
        c.why = "too large to check";
        return c;
    }
    const size_t got = std::fread(d.data(), 1, d.size(), f);
    std::fclose(f);
    if (got != d.size()) {
        c.why = "cannot be read to the end";
        return c;
    }
    if (crc_out) *crc_out = checksum::crc32(0, d.data(), d.size());
    // By content, whatever the extension says.
    size_t p = 0;
    if (d.size() >= 10 && !std::memcmp(d.data(), "ID3", 3)) p = std::min(d.size(), (size_t)(10 + syncsafe(&d[6])));
    const bool flac = (p + 4 <= d.size() && !std::memcmp(&d[p], "fLaC", 4)) ||
                      (d.size() >= 4 && !std::memcmp(d.data(), "fLaC", 4));
    if (d.size() >= 12 && (!std::memcmp(d.data(), "RIFF", 4) || !std::memcmp(d.data(), "OggS", 4) ||
                           !std::memcmp(d.data() + 4, "ftyp", 4))) {
        c.why = "not MP3 or FLAC (WAV, Ogg or M4A renamed?)";
        return c;
    }
    c = flac ? check_flac(d) : check_mp3(d);
    return c;
}

std::vector<Track> scan() {
    const auto t0 = std::chrono::steady_clock::now();
    g_tracks.clear();
    const std::string dir = folder();
    if (!is_dir(dir)) {
        ::mkdir(dir.c_str(), 0755);  // so that players find where to put their songs
        LOGI("custom music: no songs (put MP3 or FLAC files in %s)", paths::display(dir).c_str());
        return {};
    }
    std::vector<std::string> files;
    int others = 0;
    find_files(dir, 0, files, others);
    std::sort(files.begin(), files.end());
    std::map<std::string, Known> cache = load_cache(), seen;
    int checked = 0, bad = 0;
    for (const std::string& path : files) {
        struct stat st {};
        if (stat(path.c_str(), &st) != 0) continue;
        Known k;
        auto it = cache.find(path);
        if (it != cache.end() && it->second.size == (u64)st.st_size && it->second.mtime == (s64)st.st_mtime) {
            k = it->second;
        } else {
            k.size = (u64)st.st_size;
            k.mtime = (s64)st.st_mtime;
            k.check = check_file(path, &k.crc);
            checked++;
        }
        seen[path] = k;
        if (!k.check.ok) {
            bad++;
            LOGW("custom music: %s left out: %s", paths::display(path).c_str(), k.check.why.c_str());
            continue;
        }
        if (g_tracks.size() >= kMaxTracks) {
            LOGW("custom music: more than %zu songs; %s and the ones after it left out", kMaxTracks,
                 paths::display(path).c_str());
            break;
        }
        Track t;
        t.path = path;
        t.size = k.size;
        t.crc = k.crc;
        t.flac = k.check.flac;
        t.seconds = k.check.seconds;
        std::string artist = clean(k.check.artist), title = clean(k.check.title);
        if (title.empty()) {
            std::string a2, t2;
            from_name(path, a2, t2);
            title = clean(t2);
            if (artist.empty()) artist = clean(a2);
        }
        t.artist = artist;
        t.title = title.empty() ? "Track " + std::to_string(g_tracks.size() + 1) : title;
        // Every song is named .mp3 in the OBB: the game's file system only
        // finds the music folder's files under the names it knows (a .flac
        // name is "not found" to FMOD), and FMOD recognises FLAC by its
        // content whatever the name.
        char name[96];
        std::snprintf(name, sizeof name, "published/sounds/music/custom/%03zu.mp3", g_tracks.size() + 1);
        t.zip_name = name;
        LOGI("custom music: %s: %s - %s (%s, %s)", paths::display(path).c_str(), t.artist.c_str(), t.title.c_str(),
             t.flac ? "FLAC" : "MP3", mmss(t.seconds).c_str());
        g_tracks.push_back(t);
    }
    if (checked) save_cache(seen);
    LOGI("custom music: %zu songs in %s (%d checked now, %d left out, %d other files), %.0f ms", g_tracks.size(),
         paths::display(dir).c_str(), checked, bad, others,
         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    return g_tracks;
}

const std::vector<Track>& tracks() { return g_tracks; }

namespace {
std::atomic<int> g_added{0};
}
void set_added(int n) { g_added = n; }
int added() { return g_added; }

// The game's music player starts a song with (sound system, track, 0, 1)
// (libapp.so 0x518128, called by MusicManager's PlayTrack and PlayNextTrack):
// the track starts with its file path, an eastl::string (begin, end, capacity).
void install_hook() {
    elf::Module* m = elf::find("libapp.so");
    if (!m) return;
    constexpr u32 kPlayStream = 0x518128;
    const u32 f = m->base + kPlayStream;
    // push {r4-r11, lr} ; add fp, sp, #0x1c
    if (mem::r32(f) != 0xE92D4FF0 || mem::r32(f + 4) != 0xE28DB01C) {
        LOGW("custom music: the game's music player is not where expected");
        return;
    }
    const u32 stub = thunks::add("music_play_track", [](cpu::GuestThread& t) {
        const u32 track = t.regs()[1];
        auto ok = [](u32 a, u32 n) { return a >= mem::NULL_GUARD_END && (u64)a + n <= mem::g_size; };
        std::string path;
        if (ok(track, 8)) {
            const u32 b = mem::r32(track), e = mem::r32(track + 4);
            if (ok(b, 1) && e >= b && e - b < 512 && ok(e, 0))
                for (u32 a = b; a < e; a++) path += (char)mem::r8(a);
        }
        const bool custom = path.find("/music/custom/") != std::string::npos;
        g_playing_custom = custom;
        if (custom) g_custom_played++;
        LOGI("music: %s%s", path.c_str(), custom ? " (one of the player's songs)" : "");
    });
    if (!hook::inline_pre(f, stub)) LOGW("custom music: could not hook the music player");

    // FMOD's answer when the music player opens a song (the game does not
    // look at it): after System::createSound(name, CREATESTREAM, 0, &sound)
    // at 0x517f9c, r0 is the result and [sp + 0xC] the name. Two instructions
    // there become a jump to code that tells the port, then runs them.
    constexpr u32 kAfterCreate = 0x517fa0;
    const u32 at = m->base + kAfterCreate;
    if (mem::r32(at) != 0xE5940054 /* ldr r0, [r4, #0x54] */ || mem::r32(at + 4) != 0xE3A015FE /* mov r1, #1.0f */) {
        LOGW("custom music: the game's music player code differs; FMOD's errors are not logged");
        return;
    }
    const u32 report = thunks::add("music_created", [](cpu::GuestThread& t) {
        const u32 result = t.regs()[0], name = t.regs()[1];
        if (result == 0) return;
        std::string n;
        for (u32 a = name; a >= mem::NULL_GUARD_END && a < mem::g_size && mem::r8(a) && n.size() < 300; a++)
            n += (char)mem::r8(a);
        LOGW("music: FMOD could not open %s (error %u)", n.c_str(), result);
    });
    const u32 tramp = mem::static_alloc(10 * 4, 8);
    const u32 code[10] = {
        0xE92D500F,           // push {r0-r3, ip, lr}
        0xE59D1024,           // ldr r1, [sp, #0x24]   (the name: [sp + 0xC] before the push)
        0xE59FC014,           // ldr ip, [pc, #20]     (report)
        0xE12FFF3C,           // blx ip
        0xE8BD500F,           // pop {r0-r3, ip, lr}
        mem::r32(at),         // the two instructions replaced
        mem::r32(at + 4),
        0xE51FF004,           // ldr pc, [pc, #-4]
        at + 8,
        report,
    };
    for (int i = 0; i < 10; i++) mem::w32(tramp + i * 4, code[i]);
    mem::w32(at, 0xE51FF004);  // ldr pc, [pc, #-4]
    mem::w32(at + 4, tramp);
}

bool playing_custom() { return g_playing_custom; }
int custom_songs_played() { return g_custom_played; }

}  // namespace game::custom_music
