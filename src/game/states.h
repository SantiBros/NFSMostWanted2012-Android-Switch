// Save states (0.4.0), as in the Spider-Man 2 port: a race saved as it is at
// any moment and put back as it was, as many times as wanted, in six slots
// that stay on the card (states/ beside the .nro). Never in or over the
// game's own career save, which the game keeps writing as always.
//
// A state is the race itself, not the whole console: every racer's car where
// it is (position, facing, speed and spin, from the car's Bullet rigid body
// and its transform), the race clock and distances, and the player's nitro.
// So a state loads only in the event it was saved in (the same race, after
// RESTART too, or after the game was closed and the event started again), and
// only during the race. The police and the traffic stay where they are.
//
// Each slot also keeps what shows in the list: the event's name in English
// and Spanish, the race clock, the day and time, and a small picture of the
// race taken when the game was paused (game/port_menu.h draws the page; the
// pause menu's SAVE STATES button opens it).
#pragma once

#include <cstdint>
#include <string>

namespace game::states {

constexpr int kSlots = 6;

// Hook the game's race (libapp.so, after relocation).
void install();

// Once per frame on the main thread before the game's tick. `paused`: the
// race's pause menu is up.
void frame();

// A race is running (or paused) now: saving and loading are possible.
bool in_race();

enum class Result { None, Saved, Loaded, Deleted, Empty, NotInRace, OtherEvent, Incompatible, Failed };
// On the main thread, outside the game's tick (from the port's page).
Result save(int slot);
Result load(int slot);
Result remove(int slot);
// A short line for the result, in the menus' language.
const char* result_text(Result r);
// Desktop tests: the player's car (its up axis, position, speed) to the log.
void debug_check(const char* tag);

struct Slot {
    bool used = false;
    std::string event_en, event_es;  // the event's name
    std::string event_key;           // what it must match
    float race_time = 0;             // seconds into the race
    int64_t when = 0;                // saved (seconds since 1970, local time)
    bool same_event = false;         // the race running now is that event
    std::string picture;             // overlay image name, "" if none
};
Slot slot(int i);
// The current race's event name (for the page's title), "" if none.
std::string current_event();

// Pictures of the race: taken from the finished frame, before it is shown,
// when asked (the race is about to be paused). Call request before the
// game's tick, capture after everything is drawn and before the swap.
void request_picture();
void capture_picture(int screen_w, int screen_h);

}  // namespace game::states
