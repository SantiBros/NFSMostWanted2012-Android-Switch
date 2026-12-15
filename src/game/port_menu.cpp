#include "game/port_menu.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "core/common.h"
#include "core/cpu.h"
#include "core/elf.h"
#include "core/hook.h"
#include "core/memory.h"
#include "core/thunks.h"
#include "game/achievements.h"
#include "game/lang.h"
#include "game/overlay.h"
#include "game/port_draw.h"
#include "game/settings_page.h"
#include "game/states.h"
#include "game/ui_nav.h"

namespace game::port_menu {

namespace {
using platform::InputState;
using namespace overlay;
using namespace port_draw;

s64 now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// ---- the game's buttons ----------------------------------------------------------------
// -1 none, else the Page the game's buttons asked for (set on the game's thread).
std::atomic<int> g_request{-1};
u32 g_fake_controller = 0;  // a flow controller that ignores outputs (byte +0x100 set)

bool guest(u32 a, u32 n) { return a >= mem::NULL_GUARD_END && (u64)a + n <= mem::g_size; }
std::string cstring(u32 a, size_t max = 80) {
    std::string s;
    for (; guest(a, 1) && mem::r8(a) && s.size() < max; a++) s += (char)mem::r8(a);
    return s;
}
// A name as the flow keeps it: characters at a pointer, or an eastl::string
// (begin, end).
bool printable(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7E) return false;
    return true;
}
std::string flow_name(u32 a) {
    if (!guest(a, 8)) return {};
    std::string s = cstring(mem::r32(a));
    if (printable(s)) return s;
    const u32 b = mem::r32(a), e = mem::r32(a + 4);
    if (guest(b, 1) && e > b && e - b < 120 && guest(e, 0)) {
        s.clear();
        for (u32 p = b; p < e; p++) s += (char)mem::r8(p);
        if (printable(s)) return s;
    }
    return {};
}

// FlowController::Fire(this, output, context) (libapp.so 0x1581a0): a screen
// of the game's menu flow sends one of its outputs (a button's), and the
// controller goes to the node it leads to. The output is an interned name
// ([r1] points at its characters); this+0x1C is the current node, its name at
// +8. Two outputs are answered here: the pause menu's HELP (SAVE STATES) and
// the Options screen's USAGE (GAME SETTINGS; the game's USAGE SHARING page
// is about EA's usage statistics, and the port is offline): the port's page
// opens and the controller is given one that ignores the output.
void on_flow(cpu::GuestThread& t) {
    static const bool log = std::getenv("NFSMW_FLOW_LOG") != nullptr;
    const u32 self = t.regs()[0], out = t.regs()[1];
    const std::string name = guest(out, 4) ? cstring(mem::r32(out)) : std::string();
    const u32 node = guest(self + 0x1C, 4) ? mem::r32(self + 0x1C) : 0;
    const std::string node_name = guest(node + 8, 8) ? flow_name(node + 8) : std::string();
    if (log) LOGI("flow: %s -> %s", node_name.c_str(), name.c_str());
    int page = -1;
    if (name == "HELP" && node_name.find("pause") != std::string::npos) page = (int)Page::States;
    if (name == "USAGE" && node_name.find("options") != std::string::npos) page = (int)Page::Settings;
    if (page >= 0 && g_fake_controller) {
        const u32 sp = t.regs()[13];
        // hook::pre saved r0-r3 above a word of padding: r0 is at sp + 4.
        if (guest(sp + 4, 4) && mem::r32(sp + 4) == self) {
            mem::w32(sp + 4, g_fake_controller);
            g_request = page;
        }
    }
}

// ---- the page ---------------------------------------------------------------------------
bool g_open = false;
Page g_page = Page::Achievements;
int g_sel = 0, g_filter = 0;  // achievements: 0 all, 1 unlocked, 2 locked
float g_scroll = 0;           // achievements: first row shown (smoothly)
std::string g_flash;
s64 g_flash_until = 0;
int g_delete_armed = -1;  // states: the slot Y was pressed on once
s64 g_delete_until = 0;
s64 g_opened_at = 0;
bool g_touching = false, g_touch_ignored = false;  // ignored: the touch that opened the page
float g_touch_x = 0, g_touch_y = 0;

struct Repeat {
    bool held = false;
    s64 next = 0;
    bool fire(bool down, s64 now) {
        if (!down) return held = false;
        if (!held) return held = true, next = now + 350, true;
        if (now >= next) return next = now + 110, true;
        return false;
    }
} g_rep[4];

std::vector<Rect> g_items;   // last drawn, for the touch screen
std::vector<int> g_item_ids;  // achievement index / slot of each
Rect g_tabs[3], g_buttons[4];
Rect g_panel;
Rect g_sign;  // the GAME SETTINGS sign on the game's SETTINGS page (draw_settings_sign)
bool g_sign_shown = false;
bool g_sign_pressed = false;  // a touch on it, held

std::vector<int> shown_achievements() {
    std::vector<int> v;
    for (size_t i = 0; i < achievements::count(); i++) {
        const bool u = achievements::entry(i).unlocked;
        if (g_filter == 0 || (g_filter == 1 && u) || (g_filter == 2 && !u)) v.push_back((int)i);
    }
    // Unlocked first (newest first), then the others in their order.
    if (g_filter == 0)
        std::stable_sort(v.begin(), v.end(), [](int a, int b) {
            const auto ea = achievements::entry(a), eb = achievements::entry(b);
            if (ea.unlocked != eb.unlocked) return ea.unlocked;
            if (ea.unlocked) return ea.when > eb.when;
            return false;
        });
    return v;
}

void flash(const std::string& s) {
    g_flash = s;
    g_flash_until = now_ms() + 2500;
}

void act_states(int button) {  // 0 load, 1 save, 2 delete
    const int slot = std::clamp(g_sel, 0, states::kSlots - 1);
    if (button == 2) {
        const auto s = states::slot(slot);
        if (!s.used) return flash(states::result_text(states::Result::Empty));
        if (g_delete_armed != slot || now_ms() > g_delete_until) {
            g_delete_armed = slot;
            g_delete_until = now_ms() + 2500;
            return flash(lang::tr("Press Y again to delete this state.", "Pulsa Y otra vez para borrar este estado."));
        }
        g_delete_armed = -1;
        return flash(states::result_text(states::remove(slot)));
    }
    g_delete_armed = -1;
    const states::Result r = button == 0 ? states::load(slot) : states::save(slot);
    flash(states::result_text(r));
    if (r == states::Result::Loaded) close();  // back to the pause menu: RESUME goes on from there
}

std::string date_text(int64_t when) {
    if (!when) return {};
    const time_t t = (time_t)when;
    struct tm tmv {};
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    static const char* const en[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    static const char* const es[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                     "jul", "ago", "sep", "oct", "nov", "dic"};
    char b[48];
    if (lang::spanish())
        std::snprintf(b, sizeof b, "%d %s %d, %02d:%02d", tmv.tm_mday, es[tmv.tm_mon % 12], tmv.tm_year + 1900,
                      tmv.tm_hour, tmv.tm_min);
    else
        std::snprintf(b, sizeof b, "%s %d, %d, %02d:%02d", en[tmv.tm_mon % 12], tmv.tm_mday, tmv.tm_year + 1900,
                      tmv.tm_hour, tmv.tm_min);
    return b;
}

std::string clock_text(float s) {
    if (!(s >= 0)) s = 0;
    const int cs = (int)std::lround(s * 100);
    char b[32];
    std::snprintf(b, sizeof b, "%d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
    return b;
}

// ---- achievements -----------------------------------------------------------------------
void draw_achievements(int W, int H, float u, float x0, float y0, float x1, float y1) {
    const bool es = lang::spanish();
    const size_t total = achievements::count(), done = achievements::unlocked();
    // Title, as the game's screens have it: red capitals, a grey line under.
    text(x0 + 40 * u, y0 + 62 * u, 44 * u, es ? "LOGROS" : "ACHIEVEMENTS", kRed);
    char count[64];
    std::snprintf(count, sizeof count, es ? "%zu DE %zu DESBLOQUEADOS" : "%zu OF %zu UNLOCKED", done, total);
    text(x0 + 42 * u, y0 + 92 * u, 18 * u, count, kGrey);
    // The bar of all of them.
    const float bx0 = x1 - 380 * u, bx1 = x1 - 40 * u, by = y0 + 56 * u;
    rect(bx0, by, bx1, by + 10 * u, {1, 1, 1, 0.08f});
    rect(bx0, by, bx0 + (bx1 - bx0) * (total ? (float)done / total : 0), by + 10 * u, kRed);
    char pct[16];
    std::snprintf(pct, sizeof pct, "%d%%", total ? (int)std::lround(100.0 * done / total) : 0);
    text(bx1, by - 10 * u, 22 * u, pct, kWhite, Align::Right);
    // Filter tabs.
    const char* tabs_en[] = {"ALL", "UNLOCKED", "LOCKED"};
    const char* tabs_es[] = {"TODOS", "DESBLOQUEADOS", "BLOQUEADOS"};
    float tx = bx0;
    for (int i = 0; i < 3; i++) {
        const std::string t = es ? tabs_es[i] : tabs_en[i];
        const float w = text_width(t, 15 * u) + 30 * u, ty0 = y0 + 78 * u, ty1 = ty0 + 28 * u;
        const bool on = i == g_filter;
        plate(tx, ty0, tx + w, ty1, 8 * u, on ? kRed : Color{1, 1, 1, 0.07f}, on ? Color{0.6f, 0.04f, 0.06f, 1} : Color{1, 1, 1, 0.04f});
        text(tx + w / 2, ty0 + 20 * u, 15 * u, t, on ? kWhite : kGrey, Align::Center);
        g_tabs[i] = {tx, ty0, tx + w, ty1};
        tx += w + 6 * u;
    }
    rect(x0 + 40 * u, y0 + 116 * u, x1 - 40 * u, y0 + 117 * u + std::max(0.f, u - 1), {1, 1, 1, 0.12f});

    // The list: two columns of cards.
    const std::vector<int> list = shown_achievements();
    g_sel = list.empty() ? 0 : std::clamp(g_sel, 0, (int)list.size() - 1);
    const float lx0 = x0 + 40 * u, lx1 = x1 - 40 * u, ly0 = y0 + 130 * u, ly1 = y1 - 64 * u;
    const float gap = 14 * u, cw = (lx1 - lx0 - gap) / 2, ch = 100 * u, rowh = ch + 12 * u;
    const int rows_visible = std::max(1, (int)((ly1 - ly0 + 12 * u) / rowh));
    const int sel_row = g_sel / 2, rows = ((int)list.size() + 1) / 2;
    float want = g_scroll;
    if (sel_row < want) want = (float)sel_row;
    if (sel_row >= want + rows_visible) want = (float)(sel_row - rows_visible + 1);
    want = std::clamp(want, 0.f, (float)std::max(0, rows - rows_visible));
    g_scroll += (want - g_scroll) * 0.35f;
    if (std::fabs(want - g_scroll) < 0.01f) g_scroll = want;
    clip(lx0 - 20 * u, ly0 - 6 * u, lx1 + 20 * u, ly1 + 6 * u);
    g_items.clear();
    g_item_ids.clear();
    Rect sel_rect;
    bool have_sel = false;
    for (size_t k = 0; k < list.size(); k++) {
        const int row = (int)k / 2, col = (int)k % 2;
        const float cy0 = ly0 + (row - g_scroll) * rowh, cy1 = cy0 + ch;
        if (cy1 < ly0 - 8 * u || cy0 > ly1 + 8 * u) continue;
        const float cx0 = lx0 + col * (cw + gap), cx1 = cx0 + cw;
        const int i = list[k];
        const auto& in = achievements::info(i);
        const auto e = achievements::entry(i);
        const bool on = (int)k == g_sel;
        plate(cx0, cy0, cx1, cy1, 10 * u, on ? Color{0.20f, 0.21f, 0.23f, 0.98f} : Color{0.15f, 0.16f, 0.18f, 0.96f},
              on ? Color{0.12f, 0.12f, 0.14f, 0.98f} : Color{0.09f, 0.10f, 0.11f, 0.96f});
        if (e.unlocked) rect(cx0 + 10 * u, cy0, cx0 + 14 * u, cy1, kRed);  // the unlocked ones' red edge
        // Icon tile.
        const float ts = 76 * u, tx0 = cx0 + 22 * u, ty0 = cy0 + (ch - ts) / 2;
        rect(tx0, ty0, tx0 + ts, ty0 + ts, e.unlocked ? Color{0.28f, 0.30f, 0.34f, 1} : Color{0.17f, 0.18f, 0.20f, 1});
        frame(tx0, ty0, tx0 + ts, ty0 + ts, std::max(1.f, std::round(u)), {1, 1, 1, e.unlocked ? 0.22f : 0.08f});
        image(tx0 + 6 * u, ty0 + 6 * u, tx0 + ts - 6 * u, ty0 + ts - 6 * u, achievements::icon_image(in.id),
              e.unlocked ? 1.f : 0.75f, e.unlocked ? 0.f : 1.f);
        const float nx = tx0 + ts + 16 * u, nw = cx1 - nx - 18 * u;
        text(nx, cy0 + 34 * u, 21 * u, in.name[es ? 1 : 0], e.unlocked ? kWhite : kGrey);
        std::string d = in.desc[es ? 1 : 0];
        while (d.size() > 4 && text_width(d, 16 * u) > nw) d = d.substr(0, d.size() - 4) + "...";
        text(nx, cy0 + 58 * u, 16 * u, d, e.unlocked ? Color{0.80f, 0.81f, 0.83f, 1} : kDim);
        if (e.unlocked) {
            text(nx, cy0 + 86 * u, 15 * u, (es ? "DESBLOQUEADO  " : "UNLOCKED  ") + date_text(e.when), kGold);
        } else {
            const float px0 = nx, px1 = cx1 - 120 * u, py = cy0 + 78 * u;
            const float f = in.goal ? std::min(1.f, (float)e.progress / in.goal) : 0;
            rect(px0, py, px1, py + 8 * u, {1, 1, 1, 0.08f});
            rect(px0, py, px0 + (px1 - px0) * f, py + 8 * u, {0.75f, 0.76f, 0.78f, 1});
            text(cx1 - 22 * u, py + 9 * u, 15 * u, achievements::progress_text(i), kGrey, Align::Right);
        }
        g_items.push_back({cx0, std::max(cy0, ly0), cx1, std::min(cy1, ly1)});
        g_item_ids.push_back((int)k);
        if (on) sel_rect = {cx0, cy0, cx1, cy1}, have_sel = true;
    }
    clip_off();
    if (list.empty())
        text((lx0 + lx1) / 2, (ly0 + ly1) / 2, 20 * u,
             g_filter == 1 ? (es ? "Todav\xC3\xAD""a ninguno. \xC2\xA1""A correr!" : "None yet. Get racing!")
                           : (es ? "\xC2\xA1Todos desbloqueados!" : "All of them unlocked!"),
             kGrey, Align::Center);
    if (have_sel && sel_rect.y1 > ly0 && sel_rect.y0 < ly1) {
        SelectionLook look;
        look.pulse = 0.5f + 0.5f * std::sin(now_ms() / 400.0f);
        selection(sel_rect.x0, std::max(sel_rect.y0, ly0), sel_rect.x1, std::min(sel_rect.y1, ly1), u, look);
    }
    // Scroll bar.
    if (rows > rows_visible) {
        const float sx = x1 - 26 * u, h = ly1 - ly0, th = h * rows_visible / rows;
        rect(sx, ly0, sx + 4 * u, ly1, {1, 1, 1, 0.07f});
        const float ty = ly0 + (h - th) * (g_scroll / std::max(1, rows - rows_visible));
        rect(sx, ty, sx + 4 * u, ty + th, kRed);
    }
    float hx = x0 + 40 * u;
    const float hy = y1 - 22 * u;
    hx = hint(hx, hy, u, "B", es ? "VOLVER" : "BACK", true, &g_buttons[3]);
    hint(hx, hy, u, "L", es ? "L / R: FILTRO" : "L / R: FILTER", true, nullptr);
    (void)W, (void)H;
}

// ---- save states ------------------------------------------------------------------------
void draw_states(int W, int H, float u, float x0, float y0, float x1, float y1) {
    const bool es = lang::spanish();
    const bool racing = states::in_race();
    const std::string event = states::current_event();
    text(x0 + 40 * u, y0 + 62 * u, 44 * u, es ? "ESTADOS GUARDADOS" : "SAVE STATES", kRed);
    std::string sub = racing ? event : (es ? "Gu\xC3\xA1rdalos y c\xC3\xA1rgalos durante una carrera (pausa > ESTADOS)."
                                           : "Save and load them during a race (pause > SAVE STATES).");
    text(x0 + 42 * u, y0 + 92 * u, 18 * u, sub, kGrey);
    rect(x0 + 40 * u, y0 + 116 * u, x1 - 40 * u, y0 + 117 * u + std::max(0.f, u - 1), {1, 1, 1, 0.12f});
    // Six slots, three by two.
    const float lx0 = x0 + 40 * u, lx1 = x1 - 40 * u, ly0 = y0 + 132 * u, ly1 = y1 - 66 * u;
    const float gap = 16 * u, cw = (lx1 - lx0 - 2 * gap) / 3, ch = (ly1 - ly0 - gap) / 2;
    g_items.clear();
    g_item_ids.clear();
    g_sel = std::clamp(g_sel, 0, states::kSlots - 1);
    Rect sel_rect;
    for (int i = 0; i < states::kSlots; i++) {
        const int row = i / 3, col = i % 3;
        const float cx0 = lx0 + col * (cw + gap), cy0 = ly0 + row * (ch + gap), cx1 = cx0 + cw, cy1 = cy0 + ch;
        const auto s = states::slot(i);
        const bool on = i == g_sel;
        plate(cx0, cy0, cx1, cy1, 0, on ? Color{0.20f, 0.21f, 0.23f, 0.98f} : Color{0.15f, 0.16f, 0.18f, 0.96f},
              on ? Color{0.12f, 0.12f, 0.14f, 0.98f} : Color{0.09f, 0.10f, 0.11f, 0.96f});
        // The picture, 16:9.
        const float px0 = cx0 + 10 * u, px1 = cx1 - 10 * u, py0 = cy0 + 10 * u;
        const float py1 = std::min(py0 + (px1 - px0) * 9 / 16, cy1 - 64 * u);
        const float pw = (py1 - py0) * 16 / 9, pcx = (px0 + px1) / 2;
        const float qx0 = pcx - pw / 2, qx1 = pcx + pw / 2;
        rect(qx0, py0, qx1, py1, {0.05f, 0.05f, 0.06f, 1});
        if (s.used && !s.picture.empty()) image(qx0, py0, qx1, py1, s.picture, 1, s.same_event || !racing ? 0.f : 0.7f, true);
        else if (s.used) text(pcx, (py0 + py1) / 2 + 8 * u, 18 * u, es ? "SIN IMAGEN" : "NO PICTURE", kDim, Align::Center);
        else text(pcx, (py0 + py1) / 2 + 9 * u, 24 * u, es ? "VAC\xC3\x8DO" : "EMPTY", kDim, Align::Center);
        frame(qx0, py0, qx1, py1, std::max(1.f, std::round(u)), {1, 1, 1, 0.10f});
        // Slot number tag.
        plate(qx0, py0, qx0 + 44 * u, py0 + 30 * u, 0, on ? kRed : Color{0, 0, 0, 0.7f}, on ? Color{0.6f, 0.04f, 0.06f, 1} : Color{0, 0, 0, 0.7f});
        text(qx0 + 22 * u, py0 + 22 * u, 18 * u, std::to_string(i + 1), kWhite, Align::Center);
        if (s.used) {
            std::string name = es ? s.event_es : s.event_en;
            while (name.size() > 4 && text_width(name, 17 * u) > cw - 20 * u) name = name.substr(0, name.size() - 4) + "...";
            text(cx0 + 12 * u, py1 + 24 * u, 17 * u, name, s.same_event || !racing ? kWhite : kGrey);
            text(cx0 + 12 * u, py1 + 48 * u, 15 * u, clock_text(s.race_time), kGold);
            text(cx1 - 12 * u, py1 + 48 * u, 14 * u, date_text(s.when), kGrey, Align::Right);
            if (racing && !s.same_event)
                text(qx1 - 8 * u, py0 + 22 * u, 13 * u, es ? "OTRA PRUEBA" : "OTHER EVENT", kGrey, Align::Right);
        }
        g_items.push_back({cx0, cy0, cx1, cy1});
        g_item_ids.push_back(i);
        if (on) sel_rect = {cx0, cy0, cx1, cy1};
    }
    SelectionLook look;
    look.pulse = 0.5f + 0.5f * std::sin(now_ms() / 400.0f);
    selection(sel_rect.x0, sel_rect.y0, sel_rect.x1, sel_rect.y1, u, look);
    // Buttons (also for the touch screen).
    const auto cur = states::slot(g_sel);
    float hx = x0 + 40 * u;
    const float hy = y1 - 22 * u;
    hx = hint(hx, hy, u, "A", es ? "CARGAR" : "LOAD", racing && cur.used && cur.same_event, &g_buttons[0]);
    hx = hint(hx, hy, u, "X", es ? "GUARDAR" : "SAVE", racing, &g_buttons[1]);
    hx = hint(hx, hy, u, "Y", es ? "BORRAR" : "DELETE", cur.used, &g_buttons[2]);
    hint(hx, hy, u, "B", es ? "VOLVER" : "BACK", true, &g_buttons[3]);
    (void)W, (void)H;
}

}  // namespace

void install() {
    elf::Module* m = elf::find("libapp.so");
    if (!m) return;
    g_fake_controller = mem::static_alloc(0x110, 8);
    for (u32 i = 0; i < 0x110; i += 4) mem::w32(g_fake_controller + i, 0);
    mem::w32(g_fake_controller + 0x100, 1);  // "busy": Fire() returns at once
    int ok = 0;
    // NimbleWrapper::ShowMoreGames: the Options screen's MORE GAMES button.
    const u32 more = m->base + 0x7be83c;
    if (mem::r32(more) == 0xE92D4830 && mem::r32(more + 4) == 0xE28DB008 &&
        hook::inline_pre(more, thunks::add("port_menu_more_games", [](cpu::GuestThread&) {
            g_request = (int)Page::Achievements;
        })))
        ok++;
    const u32 fire = m->base + 0x1581a0;
    if (mem::r32(fire) == 0xE92D4C70 && mem::r32(fire + 4) == 0xE28DB010 &&
        hook::inline_pre(fire, thunks::add("port_menu_flow", on_flow)))
        ok++;
    if (ok != 2) LOGW("port menu: the game's buttons are not where expected (%d of 2 found)", ok);
}

bool is_open() { return g_open; }
bool sign_shown() { return g_sign_shown; }
bool sign_hit(float x, float y) { return g_sign_shown && g_sign.in(x, y); }
void sign_pressed(bool on) { g_sign_pressed = on; }
bool pending() { return g_request.load() >= 0; }

void open(Page p) {
    g_open = true;
    g_page = p;
    g_sel = 0;
    g_scroll = 0;
    g_delete_armed = -1;
    g_flash.clear();
    g_opened_at = now_ms();
    g_touching = false;
    g_touch_ignored = true;
    for (auto& r : g_rep) r = Repeat{};
    if (p == Page::Settings) settings_page::opened();
    LOGI("port menu: %s opened", p == Page::Achievements ? "achievements" : p == Page::States ? "save states" : "game settings");
}

void close() {
    if (!g_open) return;
    g_open = false;
    LOGI("port menu closed");
}

void update(const InputState& s, const InputState& prev) {
    const int req = g_request.exchange(-1);
    if (req >= 0) open((Page)req);
    if (!g_open) return;
    const s64 now = now_ms();
    auto pressed = [&](unsigned b) { return (s.buttons & b) && !(prev.buttons & b); };
    // The press that opened the page (A, or a tap) is not taken as the first action.
    if (now - g_opened_at < 250) return;
    if (g_page == Page::Settings) {
        if (!settings_page::update(s, prev, now)) return close();
    } else if (pressed(platform::BTN_B) || pressed(platform::BTN_PLUS)) {
        close();
        return;
    }
    const float t = 0.6f;
    const bool dir[4] = {(s.buttons & platform::BTN_UP) || s.ly < -t, (s.buttons & platform::BTN_DOWN) || s.ly > t,
                         (s.buttons & platform::BTN_LEFT) || s.lx < -t, (s.buttons & platform::BTN_RIGHT) || s.lx > t};
    if (g_page == Page::Settings) {
        // settings_page::update above
    } else if (g_page == Page::Achievements) {
        const int n = (int)shown_achievements().size();
        if (g_rep[0].fire(dir[0], now)) g_sel -= 2;
        if (g_rep[1].fire(dir[1], now)) g_sel += 2;
        if (g_rep[2].fire(dir[2], now)) g_sel -= 1;
        if (g_rep[3].fire(dir[3], now)) g_sel += 1;
        g_sel = std::clamp(g_sel, 0, std::max(0, n - 1));
        if (pressed(platform::BTN_L)) g_filter = (g_filter + 2) % 3, g_sel = 0, g_scroll = 0;
        if (pressed(platform::BTN_R)) g_filter = (g_filter + 1) % 3, g_sel = 0, g_scroll = 0;
    } else {
        if (g_rep[0].fire(dir[0], now) && g_sel >= 3) g_sel -= 3;
        if (g_rep[1].fire(dir[1], now) && g_sel < 3) g_sel += 3;
        if (g_rep[2].fire(dir[2], now) && g_sel % 3) g_sel -= 1;
        if (g_rep[3].fire(dir[3], now) && g_sel % 3 < 2) g_sel += 1;
        if (pressed(platform::BTN_A)) act_states(0);
        else if (pressed(platform::BTN_X)) act_states(1);
        else if (pressed(platform::BTN_Y)) act_states(2);
    }
    if (!g_open) return;
    // Touch: a tab, a card (selects it), the buttons along the bottom.
    if (g_touch_ignored) {
        if (!s.touch) g_touch_ignored = false;
        return;
    }
    if (s.touch && !g_touching) {
        g_touching = true;
        g_touch_x = s.touch_x, g_touch_y = s.touch_y;
    } else if (!s.touch && g_touching) {
        g_touching = false;
        const float x = g_touch_x, y = g_touch_y;
        if (g_page == Page::Settings) {
            if (!settings_page::tap(x, y)) close();
            return;
        }
        if (g_buttons[3].in(x, y)) return close();
        if (g_page == Page::Achievements) {
            for (int i = 0; i < 3; i++)
                if (g_tabs[i].in(x, y)) g_filter = i, g_sel = 0, g_scroll = 0;
        } else {
            for (int b = 0; b < 3; b++)
                if (g_buttons[b].in(x, y)) return act_states(b);
        }
        for (size_t k = 0; k < g_items.size(); k++)
            if (g_items[k].in(x, y)) g_sel = g_item_ids[k];
    }
}

// The game's own SETTINGS page (Options > SETTINGS, and SETTINGS in the pause
// menu) gets a GAME SETTINGS sign at its top right, beside the page's title:
// a plate as the page's own buttons, with X on it; X or a tap opens the
// port's page (game/input.cpp). It moves with the page as it scrolls.
void draw_settings_sign(int W, int H) {
    g_sign_shown = false;
    if (g_open || !ui::active() || ui::is_racing()) return;
    const char* id = ui::front_screen_id();
    if (!id || std::strcmp(id, "OptionsSettingsScreen") != 0 || ui::in_transition()) return;
    const ui::Button* chase = nullptr;
    const ui::Button* bumper = nullptr;
    for (const ui::Button& b : ui::visible()) {
        const std::string n = ui::button_name(b.node);
        if (n == "_chase") chase = &b;
        if (n == "_bumper") bumper = &b;
    }
    if (!chase || !bumper) return;
    const float u = H / 720.f, row_h = chase->y1 - chase->y0;
    if (row_h < 40 * u) return;
    const float a0 = std::clamp(std::min(chase->alpha, bumper->alpha) / 255.f, 0.f, 1.f);
    if (a0 < 0.05f) return;
    const std::string label = lang::tr("GAME SETTINGS", "AJUSTES DEL JUEGO");
    const float px = 21 * u, w = text_width(label, px) + 92 * u;
    const float x1 = bumper->x1, x0 = x1 - w, y1 = chase->y0 - 0.30f * row_h, y0 = y1 - 0.36f * row_h;
    if (y1 < 0 || x0 < W * 0.4f) return;
    // Scrolled up under the page's header (the player's name at the top
    // right): fades out on the way.
    const float a = a0 * std::clamp((y0 - 104 * u) / (50 * u), 0.f, 1.f);
    if (a < 0.02f) return;
    if (!begin(W, H)) return;
    if (chase->clip_y1 > chase->clip_y0) clip(0, std::max(0.f, chase->clip_y0), (float)W, chase->clip_y1);
    const Color edge{1, 1, 1, 0.16f * a};
    plate(x0, y0, x1, y1, 10 * u, g_sign_pressed ? Color{0.96f, 0.96f, 0.97f, a} : Color{0.21f, 0.22f, 0.24f, 0.97f * a},
          g_sign_pressed ? Color{0.80f, 0.81f, 0.83f, a} : Color{0.13f, 0.14f, 0.15f, 0.97f * a});
    rect(x0 + 10 * u, y0, x1, y0 + std::max(1.f, std::round(u)), edge);
    rect(x1 - 8 * u - 6 * u, y0, x1 - 8 * u, y1, {kRed.r, kRed.g, kRed.b, a});  // the game's red edge
    const float cy = (y0 + y1) / 2;
    badge(x0 + 38 * u, cy, u, "X", {1, 1, 1, a});
    text(x0 + 62 * u, cy + 7 * u, px, label, g_sign_pressed ? Color{0.08f, 0.08f, 0.1f, a} : Color{1, 1, 1, a});
    clip_off();
    end();
    g_sign = {x0, y0, x1, y1};
    g_sign_shown = true;
}

void draw_signs(int W, int H) {
    draw_settings_sign(W, H);
    // The pause menu's SAVE STATES button (the game's HELP) keeps the game's
    // white tile but gets its own sign instead of the "?": the tile's colours
    // over the "?", then the sign, where the button is drawn this frame.
    if (!ui::active()) return;
    const char* id = ui::front_screen_id();
    if (!id || std::strcmp(id, "Pause") != 0) return;
    for (const ui::Button& b : ui::visible()) {
        if (ui::button_name(b.node) != "BTN_HELP") continue;
        const float w = b.x1 - b.x0, h = b.y1 - b.y0;
        if (w < 20 || h < 8) return;
        const float a = std::clamp(b.alpha / 255.f, 0.f, 1.f);
        if (!begin(W, H)) return;
        clip(b.cx0, b.cy0, b.cx1, b.cy1);
        const float cx0 = b.x0 + 0.742f * w, cx1 = b.x0 + 0.828f * w;
        const float ym = b.y0 + 0.5f * h;
        quad(cx0, b.y0 + 0.17f * h, cx1, ym, {0.89f, 0.89f, 0.90f, a}, {0.89f, 0.89f, 0.90f, a},
             {0.955f, 0.96f, 0.965f, a}, {0.955f, 0.96f, 0.965f, a});
        quad(cx0, ym, cx1, b.y0 + 0.86f * h, {0.84f, 0.86f, 0.87f, a}, {0.84f, 0.86f, 0.87f, a},
             {0.55f, 0.57f, 0.59f, a}, {0.55f, 0.57f, 0.59f, a});
        const float sz = std::round(0.46f * h), icx = b.x0 + 0.782f * w, icy = b.y0 + 0.49f * h;
        image(std::round(icx - sz / 2), std::round(icy - sz / 2), std::round(icx - sz / 2) + sz,
              std::round(icy - sz / 2) + sz, achievements::icon_image("pause_states"), a);
        clip_off();
        end();
        return;
    }
}

void draw(int W, int H) {
    draw_signs(W, H);
    if (!g_open) return;
    if (!begin(W, H)) return;
    const float u = H / 720.f;
    rect(0, 0, (float)W, (float)H, {0, 0, 0, 0.62f});
    // The panel, as the game's Options screen: a dark slate plate with a light
    // frame and a lighter top edge.
    const float x0 = std::max(10 * u, (W - 1200 * u) / 2), x1 = W - x0, y0 = 18 * u, y1 = H - 18 * u;
    g_panel = {x0, y0, x1, y1};
    quad(x0, y0, x1, y1, {0.13f, 0.14f, 0.16f, 0.97f}, {0.11f, 0.12f, 0.14f, 0.97f}, {0.06f, 0.06f, 0.07f, 0.97f},
         {0.07f, 0.07f, 0.08f, 0.97f});
    frame(x0, y0, x1, y1, std::max(1.f, std::round(u)), {1, 1, 1, 0.12f});
    rect(x0, y0, x1, y0 + 4 * u, {1, 1, 1, 0.10f});
    if (g_page == Page::Achievements) draw_achievements(W, H, u, x0, y0, x1, y1);
    else if (g_page == Page::States) draw_states(W, H, u, x0, y0, x1, y1);
    else settings_page::draw(u, x0, y0, x1, y1);
    if (now_ms() < g_flash_until)
        text(x1 - 40 * u, y1 - 22 * u, 17 * u, g_flash, kWhite, Align::Right);
    end();
}

}  // namespace game::port_menu
