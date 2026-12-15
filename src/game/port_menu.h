// The port's pages in the game's own menus (0.4.0), drawn over the game in
// its style (dark plates, red titles, the game's font):
//  - ACHIEVEMENTS, from the Options screen's ACHIEVEMENTS button (the game's
//    MORE GAMES, which opened EA's other games online): every achievement
//    with its icon, unlocked ones in colour with the day, the others in grey
//    with their progress (game/achievements.h);
//  - SAVE STATES, from the pause menu's SAVE STATES button (the game's HELP;
//    the help pages stay in the Options screen): six slots with the race's
//    picture, the event, the race clock and the day; A loads, X saves, Y
//    deletes (game/states.h);
//  - GAME SETTINGS, from the Options screen's GAME SETTINGS button (the
//    game's USAGE SHARING, about EA's usage statistics: the port is offline)
//    and from the GAME SETTINGS sign on the game's own SETTINGS page (Options
//    or the pause menu; X or a tap): the port's settings in categories
//    (game/settings_page.h).
// The buttons are the game's own: their texts are changed in its string
// tables (game/obb_patch.cpp) and the game's answer to them is caught here
// (its call to EA's "more games", the pause menu's HELP output and the
// Options screen's USAGE output).
//
// While a page is open the game gets no input; B closes it.
#pragma once

#include "platform/platform.h"

namespace game::port_menu {

enum class Page { Achievements, States, Settings };

// Hook the game's buttons (libapp.so, after relocation).
void install();
bool is_open();
void open(Page p);
void close();
// Once per frame (main thread, before the game's tick): opens a page the
// game asked for, and handles the input while one is open.
void update(const platform::InputState& now, const platform::InputState& before);
// A page was asked for by the game's buttons since the last update().
bool pending();
void draw(int screen_w, int screen_h);
// The GAME SETTINGS sign on the game's SETTINGS page was drawn this frame
// (game/input.cpp: X or a tap on it opens the page); a touch on it is held.
bool sign_shown();
bool sign_hit(float x, float y);
void sign_pressed(bool on);

}  // namespace game::port_menu
