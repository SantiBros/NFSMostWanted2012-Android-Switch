// GAME SETTINGS (0.4.0): the port's own settings in the game's menus, drawn in
// the game's style as the port's other pages (game/port_menu.h), in four
// categories switched with L / R (or a tap on a tab):
//  - GRAPHICS: detail level, phone effects, 3D resolution, anti-aliasing,
//    anisotropic filtering;
//  - PERFORMANCE: frame-rate limit, VSync, the Switch's CPU / GPU / memory
//    clocks, the CPU boost while loading, the frame-rate counter;
//  - CONTROLS & SOUND: tilt steering, vibration, sound volume, your songs,
//    achievement notices;
//  - UPDATES: the in-game updater (game/update.h).
// Opened from the Options screen's GAME SETTINGS button (the game's USAGE
// SHARING, EA's usage statistics: the port is offline) and from the game's
// own SETTINGS page (Options or the pause menu) with X or a tap on its GAME
// SETTINGS sign. The settings are the ones the debug menu had (settings.ini,
// saved as they change, applied live unless marked NEXT START); the debug
// menu keeps the technical ones (graphics API, GL thread, direct memory) and
// the live information. English, or Spanish when the game is in Spanish.
#pragma once

#include "core/common.h"
#include "platform/platform.h"

namespace game::settings_page {

// The page was opened (first category, first row).
void opened();
// Input while the page is open (after the press that opened it). False: close
// the page.
bool update(const platform::InputState& now, const platform::InputState& before, s64 now_ms);
// A tap let go at x, y (screen pixels). False: close the page.
bool tap(float x, float y);
// Inside the port's panel (x0, y0) - (x1, y1); u = screen height / 720.
void draw(float u, float x0, float y0, float x1, float y1);

}  // namespace game::settings_page
