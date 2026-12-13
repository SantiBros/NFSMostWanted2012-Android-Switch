// The port's pages in the game's own menus (0.4.0), drawn over the game in
// its style (dark plates, red titles, the game's font):
//  - ACHIEVEMENTS, from the Options screen's ACHIEVEMENTS button (the game's
//    MORE GAMES, which opened EA's other games online): every achievement
//    with its icon, unlocked ones in colour with the day, the others in grey
//    with their progress (game/achievements.h);
//  - SAVE STATES, from the pause menu's SAVE STATES button (the game's HELP;
//    the help pages stay in the Options screen): six slots with the race's
//    picture, the event, the race clock and the day; A loads, X saves, Y
//    deletes (game/states.h).
// The buttons are the game's own: their texts are changed in its string
// tables (game/obb_patch.cpp) and the game's answer to them is caught here
// (its call to EA's "more games" and the pause menu's HELP output).
//
// While a page is open the game gets no input; B closes it.
#pragma once

#include "platform/platform.h"

namespace game::port_menu {

enum class Page { Achievements, States };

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

}  // namespace game::port_menu
