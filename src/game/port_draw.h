// Drawing pieces of the port's pages in the game's style (0.4.0), shared by
// game/port_menu.cpp and game/settings_page.cpp. Between overlay::begin() and
// overlay::end(); `u` is the screen height / 720.
#pragma once

#include <cmath>
#include <string>

#include "game/overlay.h"

namespace game::port_draw {

using overlay::Color;

const Color kWhite{1, 1, 1, 1}, kGrey{0.62f, 0.64f, 0.67f, 1}, kDim{0.42f, 0.44f, 0.47f, 1},
    kGold{1.f, 0.80f, 0.25f, 1}, kRed = overlay::kGameRed, kBright{0.97f, 0.25f, 0.26f, 1},
    kOrange{1.f, 0.6f, 0.2f, 1}, kInk{0.08f, 0.08f, 0.1f, 1};

struct Rect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool in(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

inline void circle(float cx, float cy, float r, Color c) {
    const int n = 20;
    for (int i = 0; i < n; i += 2) {
        const float a0 = 6.2831853f * i / n, a1 = 6.2831853f * (i + 1) / n, a2 = 6.2831853f * (i + 2) / n;
        const float xy[8] = {cx, cy, cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1),
                             cy + r * std::sin(a1), cx + r * std::cos(a2), cy + r * std::sin(a2)};
        const Color cc[4] = {c, c, c, c};
        overlay::quad4(xy, cc);
    }
}

// A plate in the game's style: slanted ends, darker at the bottom.
inline void plate(float x0, float y0, float x1, float y1, float slant, Color top, Color bottom) {
    const float xy[8] = {x0 + slant, y0, x1, y0, x1 - slant, y1, x0, y1};
    const Color c[4] = {top, top, bottom, bottom};
    overlay::quad4(xy, c);
}

// A controller button's sign: its letter on a white disc.
inline void badge(float cx, float cy, float u, const char* button, Color disc = kWhite) {
    const float r = 13 * u;
    circle(cx, cy, r, disc);
    overlay::text(cx, cy + 6 * u, (button[1] ? 12 : 15) * u, button, kInk, overlay::Align::Center);
}

// "(A) LOAD" hints and touch buttons along the bottom of a page; returns where
// the next one goes.
inline float hint(float x, float y, float u, const char* button, const std::string& label, bool enabled, Rect* hit) {
    const float r = 13 * u;
    badge(x + r, y - 6 * u, u, button, enabled ? kWhite : kDim);
    const float lx = x + 2 * r + 8 * u;
    overlay::text(lx, y, 17 * u, label, enabled ? kWhite : kDim);
    const float x1 = lx + overlay::text_width(label, 17 * u);
    if (hit) *hit = {x - 6 * u, y - 26 * u, x1 + 6 * u, y + 12 * u};
    return x1 + 28 * u;
}

}  // namespace game::port_draw
