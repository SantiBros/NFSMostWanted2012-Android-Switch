// Achievements (0.4.0): the port's own, with names and goals of their own and
// a 16x16 pixel-art icon each (tools/art/achievement_icons.py).
//
// Most follow the game's own counters, the ones it keeps for its Milestones
// in the career save (its "achievement metrics": metres drifted and jumped,
// races won, cops taken down, cars owned...): the port reads them from the
// game's memory once a second, so they count the whole career, the races
// before 0.4.0 too, and unlock as soon as a counter reaches the goal. The
// others the port counts itself: crashes and nitro (the camera shakes that
// make the controller vibrate, game/rumble.h), play time, a race won with tilt
// steering, a save state loaded in a race, a race to one of the player's own
// songs.
//
// They are kept in achievements.txt in the port's folder (one line each with
// the day it unlocked, and the port's own counters), apart from the game's
// save: they stay when a career is started again. A notice with the icon
// shows each one as it unlocks; the Options screen's ACHIEVEMENTS button
// (the game's MORE GAMES, game/port_menu.h) lists them all.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace game::achievements {

struct Info {
    const char* id;      // also the icon's name
    const char* name[2];  // English, Spanish
    const char* desc[2];
    int goal;
    int unit;  // 0 a count, 1 metres shown in km, 2 metres, 3 seconds shown in hours
};
struct Entry {
    bool unlocked = false;
    int64_t when = 0;  // time it unlocked (seconds since 1970, local)
    int progress = 0;  // towards goal
};

// Hook the game's counters (libapp.so, after relocation). Loads the file.
void install();
// Once per frame on the main thread, outside the game's tick.
void tick(float seconds);

// The port's own counters.
enum Stat { kCrashes = 0, kNitro, kPlaySeconds, kStatesLoaded, kSongsHeard, kGyroWins, kStats };
void add(Stat s, int n = 1);

size_t count();
const Info& info(size_t i);
Entry entry(size_t i);
size_t unlocked();
// "12 / 25", "1.2 / 2 km"... for the list.
std::string progress_text(size_t i);

// The notices waiting to be shown (drawn by draw_notices).
void draw_notices(int screen_w, int screen_h);

// The icon of an achievement (or "save_states") as an overlay image name,
// registered with the overlay the first time.
std::string icon_image(const char* id);

}  // namespace game::achievements
