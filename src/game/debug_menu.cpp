#include "game/debug_menu.h"

#include <algorithm>
#include <cstdarg>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "core/memory.h"
#include "game/config.h"
#include "game/overlay.h"
#include "game/perf.h"
#include "game/port_menu.h"
#include "game/prefs.h"
#include "game/setting_item.h"
#include "hle/hle.h"
#include "platform/thread.h"

#ifndef NFSMW_VERSION
#define NFSMW_VERSION "0.0.0"
#endif

namespace game::debug_menu {

namespace {
using platform::InputState;
using prefs::Values;

s64 now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

using setting::Choice;
using setting::fmt;
using setting::Item;
using setting::Kind;
using setting::mhz_text;
constexpr const char* kMenu = "debug menu";  // for the log

// The menu's pages; L / R (or a tap on a tab) switch between them. The
// settings a player changes (graphics, performance, controls and sound) and
// the updater are in GAME SETTINGS (0.4.0, game/settings_page.h); this menu
// keeps the technical ones and the live figures.
enum Page { kSystem, kInfo, kPages };
const char* const kPageNames[kPages] = {"SYSTEM", "INFORMATION"};

bool g_open = false;
int g_page = kSystem;
int g_sel = 0;
std::vector<Item> g_items;
std::string g_flash;  // short confirmation under the help text
s64 g_flash_until = 0;
s64 g_info_next = 0;  // information page: next refresh of the system figures
platform::SystemStatus g_sys;
bool g_have_sys = false;
const auto g_session_start = std::chrono::steady_clock::now();

struct Repeat {
    bool held = false;
    s64 next = 0;
    bool fire(bool down, s64 now) {
        if (!down) return held = false;
        if (!held) {
            held = true;
            next = now + 350;
            return true;
        }
        if (now >= next) {
            next = now + 110;
            return true;
        }
        return false;
    }
} g_rep[4];

// Layout of the last drawn frame (for the touch screen).
struct Rect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool in(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};
Rect g_panel;
Rect g_tabs[kPages];
std::vector<Rect> g_rows;
float g_value_x0 = 0, g_value_mid = 0;
bool g_touching = false;
float g_touch_x = 0, g_touch_y = 0;

// ---- pages ------------------------------------------------------------------------
void system_items(std::vector<Item>& out) {
    Item link{Kind::Link, "Game settings"};
    link.help = "Graphics, performance (frame rate, Switch clocks), controls, sound and updates are in the game's "
                "menus: Options > GAME SETTINGS, or the game's SETTINGS page (also in the pause menu) and X. A opens "
                "them.";
    out.push_back(link);

    Item api{Kind::Setting, "Graphics API"};
    api.field_int = &Values::graphics_api;
    api.restart = true;
    api.switch_only = true;
    const bool dk_off = prefs::get().graphics_api == prefs::kApiDeko3d && prefs::get().deko3d_failed;
    api.choices = {{prefs::kApiDeko3d, dk_off ? "deko3d  (OpenGL now)" : "deko3d",
                    dk_off ? "A start on deko3d stopped early, or the GPU reported an error: OpenGL is used. Choose "
                             "OpenGL, then deko3d again, to try deko3d at the next start."
                           : ""},
                   {prefs::kApiOpenGL, "OpenGL", "Mesa's driver, the port's API up to 0.3.2: more CPU work per frame."}};
    api.help = "deko3d is the Switch's own graphics API: the game's drawing goes to the GPU without Mesa's driver in "
               "between, which saves CPU time. If a start on it fails, the next uses OpenGL by itself. Hold ZL while "
               "the port starts for OpenGL that time only. Running now: " +
               platform::gl_info() + ".";
    out.push_back(api);

    Item gt{Kind::Setting, "GL on its own core"};
    gt.field_bool = &Values::gl_thread;
    gt.restart = true;
    gt.choices = {{1, "On", ""},
                  {0, "Off", "The game thread then also does the graphics driver's work: a lower frame rate."}};
    gt.help = "Runs the game's graphics calls on a separate CPU core, so the game code does not wait for the "
              "driver or for the screen refresh.";
    out.push_back(gt);

    Item dm{Kind::Setting, "Direct memory access"};
    dm.field_bool = &Values::direct_memory;
    dm.restart = true;
    dm.switch_only = true;
    dm.choices = {{1, "On", ""},
                  {0, "Off", "Every memory access of the game code goes through a lookup table: slower."}};
    dm.help = "The translated game code reads and writes its memory directly instead of through a lookup "
              "table. Turn it off only if the game crashes.";
    out.push_back(dm);
}

std::string clock_line() {
    u32 c = 0, g = 0, m = 0;
    if (!perf::clocks_now(c, g, m)) return "not available on this system";
    auto mhz = [](u32 hz) { return hz % 1000000 ? fmt("%.1f", hz / 1e6) : fmt("%u", hz / 1000000); };
    return "CPU " + mhz(c) + "   GPU " + mhz(g) + "   memory " + mhz(m) + " MHz" +
           (perf::boosting_now() ? "   (loading boost)" : "");
}

void info_items(std::vector<Item>& out) {
    auto row = [&](const std::string& label, const std::string& value) {
        Item it{Kind::Info, label};
        it.value = value;
        out.push_back(it);
    };
    const s64 now = now_ms();
    if (now >= g_info_next) {  // the system services once a second
        g_have_sys = platform::system_status(g_sys);
        g_info_next = now + 1000;
    }
    int ow, oh;
    perf::output_size(ow, oh);
    const float sc = hle::gl_scene_scale();
    row("Version", std::string("port ") + NFSMW_VERSION + ", game 1.3.128 (Android), detail " +
                       perf::tier_name(perf::startup_tier()));
    const int aa = hle::gl_msaa_samples(), af = hle::gl_anisotropy();
    row("Screen", fmt("%s %dx%d   3D %dx%d   AA %s   filtering %s", platform::is_docked() ? "docked" : "handheld", ow,
                      oh, (int)std::lround(ow * sc), (int)std::lround(oh * sc),
                      aa ? fmt("%dx", aa).c_str() : "off", af > 1 ? fmt("%dx", af).c_str() : "standard"));
    const auto& st = perf::stats();
    row("Frame rate", fmt("%.1f FPS   frame %.1f ms   game %.1f ms   %.0f GL calls", st.fps, st.frame_ms, st.tick_ms,
                          st.gl_calls));
    row("Graphics", platform::gl_info());
    row("Clocks", clock_line());
    if (g_have_sys && g_sys.temps)
        row("Temperature", fmt("SoC %.0f C   board %.0f C", g_sys.soc_c, g_sys.pcb_c));
    else
        row("Temperature", "not available on this system");
    if (g_have_sys && g_sys.battery)
        row("Battery", fmt("%d%%%s", g_sys.battery_pct, g_sys.charging ? "   charging" : ""));
    else
        row("Battery", "not available on this system");
    row("Memory", fmt("game %.0f MiB in use", mem::heap_bytes_in_use() / 1048576.0));
    row("Threads", fmt("%d running (the Switch allows a game 96)", platform::live_threads()));
    std::string loads;
    for (const perf::Load& l : perf::recent_loads()) {
        if (!loads.empty()) loads += "   ";
        loads += fmt("%s %.1f s%s", l.screen ? "screen" : "car", l.secs, l.boosted ? "*" : "");
    }
    row("Last loads", loads.empty() ? std::string("none yet") : loads + (loads.find('*') != std::string::npos
                                                                          ? "   (* boosted)"
                                                                          : ""));
    const long secs = (long)std::chrono::duration<double>(std::chrono::steady_clock::now() - g_session_start).count();
    row("Session", fmt("%ld h %02ld min, %ld frames", secs / 3600, secs / 60 % 60, perf::frames_shown()));
}

void build_items() {
    g_items.clear();
    switch (g_page) {
    case kSystem: system_items(g_items); break;
    case kInfo: info_items(g_items); break;
    }
    if (g_page == kSystem) {
        Item rs{Kind::Restore, "Restore recommended settings"};
        rs.help = "The settings on this page back to the recommended values (GAME SETTINGS has its own).";
        g_items.push_back(rs);
    }
    Item cl{Kind::Close, "Close"};
    cl.help = g_page == kInfo ? "Live figures; the system's are read once a second."
                              : "Settings are saved as you change them (settings.ini, next to the .nro).";
    g_items.push_back(cl);
}

void step(Item& it, int dir, bool wrap) { setting::step(it, dir, wrap, kMenu); }

void flash(const std::string& s) {
    g_flash = s;
    g_flash_until = now_ms() + 2500;
}

void go_page(int page) {
    page = (page % kPages + kPages) % kPages;
    if (page == g_page) return;
    g_page = page;
    g_sel = 0;
    g_info_next = 0;
    build_items();
}

void activate(Item& it) {
    switch (it.kind) {
    case Kind::Setting: step(it, +1, true); break;
    case Kind::Info: break;
    case Kind::Restore: {
        auto& v = prefs::get();
        Values d = prefs::defaults();
        // This page's settings (GAME SETTINGS restores its own).
        v.gl_thread = d.gl_thread;
        v.direct_memory = d.direct_memory;
        v.graphics_api = d.graphics_api;  // deko3d_failed stays: a console where deko3d failed keeps OpenGL
        prefs::save();
        LOGI("debug menu: recommended settings restored");
        flash("Recommended settings restored.");
        break;
    }
    case Kind::Close: close(); break;
    case Kind::Link:  // GAME SETTINGS, over the game
        close();
        port_menu::open(port_menu::Page::Settings);
        break;
    case Kind::Action: break;
    }
}

std::vector<std::string> wrap(const std::string& s, float px, float width) { return setting::wrap(s, px, width); }

bool restart_pending() {
    return prefs::get().gl_thread != prefs::at_startup().gl_thread ||
           prefs::get().graphics_api != prefs::at_startup().graphics_api ||
           prefs::get().deko3d_failed != prefs::at_startup().deko3d_failed ||
           prefs::get().direct_memory != prefs::at_startup().direct_memory;
}

// The most rows any page has (the panel keeps one size on every page).
int max_rows() {
    static int n = 0;
    if (n) return n;
    std::vector<Item> v;
    system_items(v);
    n = std::max<int>(n, (int)v.size() + 2);  // and Restore, Close
    n = std::max(n, 11 + 1);                  // information: 11 rows and Close
    return n;
}
}  // namespace

bool combo_pressed(const InputState& now, const InputState& before) {
    const unsigned c = platform::BTN_ZL | platform::BTN_ZR | platform::BTN_MINUS;
    return (now.buttons & c) == c && (before.buttons & c) != c;
}

bool is_open() { return g_open; }

void open() {
    if (g_open) return;
    g_info_next = 0;
    build_items();
    g_open = true;
    g_sel = std::clamp(g_sel, 0, (int)g_items.size() - 1);
    for (auto& r : g_rep) r = Repeat{};
    g_touching = false;
    LOGI("debug menu opened");
}

void close() {
    if (!g_open) return;
    g_open = false;
    LOGI("debug menu closed");
}

void update(const InputState& s, const InputState& prev) {
    if (!g_open) return;
    s64 now = now_ms();
    auto pressed = [&](unsigned b) { return (s.buttons & b) && !(prev.buttons & b); };
    if (pressed(platform::BTN_B) || pressed(platform::BTN_MINUS) || pressed(platform::BTN_PLUS)) {
        close();
        return;
    }
    if (pressed(platform::BTN_L)) go_page(g_page - 1);
    if (pressed(platform::BTN_R)) go_page(g_page + 1);
    if (g_page == kInfo) build_items();  // live figures
    const float t = 0.6f;
    bool dir[4] = {
        (s.buttons & platform::BTN_UP) || s.ly < -t,
        (s.buttons & platform::BTN_DOWN) || s.ly > t,
        (s.buttons & platform::BTN_LEFT) || s.lx < -t,
        (s.buttons & platform::BTN_RIGHT) || s.lx > t,
    };
    int n = (int)g_items.size();
    auto selectable = [&](int i) { return g_items[i].kind != Kind::Info; };
    auto move = [&](int d) {
        for (int k = 0; k < n; k++) {
            g_sel = (g_sel + d + n) % n;
            if (selectable(g_sel)) break;
        }
    };
    if (!selectable(std::clamp(g_sel, 0, n - 1))) {
        g_sel = std::clamp(g_sel, 0, n - 1);
        move(+1);
    }
    if (g_rep[0].fire(dir[0], now)) move(-1);
    if (g_rep[1].fire(dir[1], now)) move(+1);
    if (g_rep[2].fire(dir[2], now)) step(g_items[g_sel], -1, false);
    if (g_rep[3].fire(dir[3], now)) step(g_items[g_sel], +1, false);
    if (pressed(platform::BTN_A)) activate(g_items[g_sel]);
    if (!g_open) return;

    // Touch: tap a tab to switch pages, a row to pick it; on a setting, the
    // left/right half of the value changes it down/up; a tap outside the panel
    // closes the menu.
    if (s.touch && !g_touching) {
        g_touching = true;
        g_touch_x = s.touch_x;
        g_touch_y = s.touch_y;
    } else if (!s.touch && g_touching) {
        g_touching = false;
        float x = g_touch_x, y = g_touch_y;
        if (!g_panel.in(x, y)) {
            close();
            return;
        }
        for (int p = 0; p < kPages; p++)
            if (g_tabs[p].in(x, y)) {
                go_page(p);
                return;
            }
        for (int i = 0; i < (int)g_rows.size() && i < n; i++) {
            if (!g_rows[i].in(x, y) || !selectable(i)) continue;
            g_sel = i;
            Item& it = g_items[i];
            if (it.kind != Kind::Setting) activate(it);
            else if (x >= g_value_x0) step(it, x < g_value_mid ? -1 : +1, false);
            break;
        }
    }
}

void draw(int W, int H) {
    if (!g_open) return;
    using namespace overlay;
    if (!begin(W, H)) return;
    const float u = H / 720.f;
    // The game's own palette: dark slate panels, white text, its accent red.
    const Color red = kGameRed, bright_red{0.96f, 0.22f, 0.24f, 1.f}, white{1.f, 1.f, 1.f, 1.f},
                gray{0.62f, 0.62f, 0.64f, 1.f}, orange{1.f, 0.6f, 0.2f, 1.f}, dim_text{0.85f, 0.85f, 0.87f, 1.f};
    const bool clocks = platform::clocks_supported();

    rect(0, 0, (float)W, (float)H, {0.f, 0.f, 0.f, 0.5f});  // dim the game behind

    const float pw = std::min(940 * u, W - 20 * u), row_h = 32 * u, tab_h = 36 * u;
    const int n = (int)g_items.size();
    const float ph = std::min(H - 16 * u, 64 * u + tab_h + max_rows() * row_h + 12 * u + 120 * u);
    const float x0 = (W - pw) / 2, y0 = std::max(8 * u, (H - ph) / 2), x1 = x0 + pw, y1 = y0 + ph;
    g_panel = {x0, y0, x1, y1};
    rect(x0, y0, x1, y1, {0.09f, 0.10f, 0.11f, 0.96f});
    frame(x0, y0, x1, y1, std::max(1.f, std::round(u)), {1.f, 1.f, 1.f, 0.10f});
    rect(x0, y0, x1, y0 + 5 * u, red);
    text(x0 + 24 * u, y0 + 42 * u, 27 * u, "PORT SETTINGS", white);
    text(x0 + 24 * u + text_width("PORT SETTINGS", 27 * u) + 14 * u, y0 + 42 * u, 17 * u, "debug menu", gray);
    text(x1 - 24 * u, y0 + 40 * u, 15 * u, "Open/close: ZL + ZR + Minus", gray, Align::Right);

    // Tabs
    {
        const float ty0 = y0 + 56 * u, ty1 = ty0 + tab_h - 6 * u, tw = (pw - 40 * u) / (float)kPages;
        for (int p = 0; p < kPages; p++) {
            const float tx0 = x0 + 20 * u + p * tw, tx1 = tx0 + tw - 6 * u;
            g_tabs[p] = {tx0, ty0, tx1, ty1};
            const bool on = p == g_page;
            rect(tx0, ty0, tx1, ty1, on ? Color{red.r, red.g, red.b, 0.85f} : Color{1.f, 1.f, 1.f, 0.06f});
            text((tx0 + tx1) / 2, ty0 + 21 * u, 15 * u, kPageNames[p], on ? white : gray, Align::Center);
        }
    }

    const float label_x = x0 + 28 * u;
    const float value_mid = x0 + pw * 0.69f, value_half = pw * 0.2f;
    g_value_x0 = value_mid - value_half - 30 * u;
    g_value_mid = value_mid;
    g_rows.assign(n, Rect{});
    float y = y0 + 56 * u + tab_h + 4 * u;
    for (int i = 0; i < n; i++) {
        const Item& it = g_items[i];
        const bool action = it.kind == Kind::Restore || it.kind == Kind::Close;
        if (action && (i == 0 || !(g_items[i - 1].kind == Kind::Restore || g_items[i - 1].kind == Kind::Close))) {
            rect(x0 + 20 * u, y + 5 * u, x1 - 20 * u, y + 6 * u, {1.f, 1.f, 1.f, 0.12f});  // separator
            y += 10 * u;
        }
        float ry0 = y, ry1 = y + row_h - 3 * u;
        g_rows[i] = {x0 + 10 * u, ry0, x1 - 10 * u, ry1};
        bool sel = i == g_sel && it.kind != Kind::Info;
        if (sel) {
            // Selected row: red-tinted band with a solid red edge on the left.
            const float sx0 = x0 + 12 * u, sx1 = x1 - 12 * u;
            rect(sx0, ry0, sx1, ry1, {red.r, red.g, red.b, 0.22f});
            rect(sx0, ry0, sx1, ry0 + std::max(1.f, std::round(u)), {red.r, red.g, red.b, 0.7f});
            rect(sx0, ry1 - std::max(1.f, std::round(u)), sx1, ry1, {red.r, red.g, red.b, 0.7f});
            rect(sx0, ry0, sx0 + 5 * u, ry1, red);
        }
        float base = ry0 + 23 * u;
        if (it.kind == Kind::Info) {
            if (it.note) {
                text(label_x + 12 * u, base, 16 * u, it.value, dim_text);
            } else {
                text(label_x, base, 17 * u, it.label, gray);
                text(label_x + 150 * u, base, 17 * u, it.value, white);
            }
            y += row_h;
            continue;
        }
        if (it.kind == Kind::Action || it.kind == Kind::Link) {
            text(label_x, base, 19 * u, it.label, sel ? white : bright_red);
            if (it.percent >= 0) {  // the download's progress
                const float bx0 = value_mid - value_half, bx1 = value_mid + value_half, by0 = ry0 + 10 * u, by1 = ry1 - 9 * u;
                rect(bx0, by0, bx1, by1, {1.f, 1.f, 1.f, 0.12f});
                rect(bx0, by0, bx0 + (bx1 - bx0) * std::clamp(it.percent, 0, 100) / 100.f, by1, red);
            } else if (sel) {
                text(value_mid, base, 17 * u, "A", gray, Align::Center);
            }
            y += row_h;
            continue;
        }
        text(label_x, base, 19 * u, it.label, sel ? white : dim_text);
        if (it.restart) {
            text(label_x + text_width(it.label, 19 * u) + 10 * u, base, 13 * u, "NEXT START", gray);
        } else if (it.switch_only && !clocks) {
            text(label_x + text_width(it.label, 19 * u) + 10 * u, base, 13 * u, "SWITCH ONLY", gray);
        }
        if (it.kind == Kind::Setting) {
            int idx = setting::current_index(it);
            const std::string v = setting::value_text(it, "degrees");
            Color vc = (it.switch_only && !clocks) ? gray : white;
            text(value_mid, base, 19 * u, v, vc, Align::Center);
            if (sel) {
                bool can_left = idx != 0, can_right = idx != (int)it.choices.size() - 1;
                text(value_mid - value_half, base, 21 * u, "<", can_left ? bright_red : gray, Align::Center);
                text(value_mid + value_half, base, 21 * u, ">", can_right ? bright_red : gray, Align::Center);
            }
        }
        y += row_h;
    }

    // Help for the selected row, then side effects of the chosen value.
    const Item& cur = g_items[std::clamp(g_sel, 0, n - 1)];
    float hy = std::max(y + 20 * u, y1 - 112 * u);
    const float help_px = 16 * u, help_w = pw - 56 * u;
    std::vector<std::pair<std::string, Color>> help;
    std::string help_text = cur.help;
    if (cur.kind == Kind::Setting) {
        // "Recommended: ..." from the defaults
        Values d = prefs::defaults();
        int dv = cur.field_int ? d.*cur.field_int
                 : cur.field_bool ? (d.*cur.field_bool ? 1 : 0)
                                  : (int)std::lround(d.*cur.field_float);
        for (auto& c : cur.choices)
            if (c.value == dv) help_text += "  Recommended: " + c.text + ".";
    }
    for (auto& l : wrap(help_text, help_px, help_w)) help.push_back({l, dim_text});
    if (cur.kind == Kind::Setting) {
        int idx = setting::current_index(cur);
        if (idx >= 0 && !cur.choices[idx].note.empty())
            for (auto& l : wrap(cur.choices[idx].note, help_px, help_w)) help.push_back({l, orange});
        if (cur.switch_only && !clocks) help.push_back({"Only has an effect on the Switch.", gray});
    }
    if (now_ms() < g_flash_until) help.push_back({g_flash, white});
    else if (restart_pending())
        help.push_back({"Settings marked NEXT START apply when the game starts again (close it from HOME).", orange});
    for (size_t i = 0; i < help.size() && i < 4; i++) text(label_x, hy + i * 21 * u, help_px, help[i].first, help[i].second);

    // Live numbers, so the effect of a change can be seen right away.
    const auto& st = perf::stats();
    text(label_x, y1 - 14 * u, 15 * u,
         fmt("Now: %.1f FPS   frame %.1f ms   game %.1f ms   GL calls %.0f", st.fps, st.frame_ms, st.tick_ms,
             st.gl_calls),
         gray);
    text(x1 - 24 * u, y1 - 14 * u, 15 * u, "L/R: page   Left/Right: change   B: close", gray, Align::Right);
    end();
}

}  // namespace game::debug_menu
