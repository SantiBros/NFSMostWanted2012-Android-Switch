// One of the port's settings (game/prefs.h) as the port's menus show it
// (0.4.0): the GAME SETTINGS page (game/settings_page.h) and the debug menu
// (game/debug_menu.h). A row has a label, the choices, a help text and, per
// choice, a note about its side effects; choosing saves settings.ini at once
// and applies the value (live, or at the next start).
#pragma once

#include <string>
#include <vector>

#include "game/prefs.h"

namespace game::setting {

struct Choice {
    int value;
    std::string text;
    std::string note;  // shown in orange while this value is chosen (side effects)
};

enum class Kind {
    Setting,  // a value chosen with left / right (A: the next one)
    Info,     // text only, not selectable
    Restore,  // "Restore recommended settings"
    Close,    // closes the menu
    Action,   // an action (the updater's): A does it
    Link,     // opens another menu (the debug menu's GAME SETTINGS row)
};

struct Item {
    Kind kind = Kind::Setting;
    std::string label;
    int prefs::Values::*field_int = nullptr;
    bool prefs::Values::*field_bool = nullptr;
    float prefs::Values::*field_float = nullptr;
    std::vector<Choice> choices;
    bool restart = false;      // takes effect at the next start
    bool switch_only = false;  // the console's clocks: no effect on a computer
    std::string help;
    std::string value;  // Info rows: the text on the right
    bool note = false;  // Info rows: one line of text across the row (an update's notes)
    int percent = -1;   // Action rows: a progress bar
};

// The value in use (prefs::get()).
int value(const Item& it);
// The choice in use, or -1 (a value typed into settings.ini by hand).
int current_index(const Item& it);
// The recommended value's choice (prefs::defaults()), or -1.
int recommended_index(const Item& it);
// The text for the value in use (the choice's, or the value itself).
std::string value_text(const Item& it, const std::string& degrees);
// Chooses a value: saved to settings.ini right away, applied live unless the
// setting takes effect at the next start. `menu` names the menu for the log.
void set_index(const Item& it, int index, const char* menu);
// One choice left (-1) or right (+1); wrap: after the last comes the first.
void step(const Item& it, int dir, bool wrap, const char* menu);

// "1785 MHz", "460.8 MHz".
std::string mhz_text(int khz);
std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
// Lines of at most `width` pixels in the game's font at `px`.
std::vector<std::string> wrap(const std::string& s, float px, float width);

}  // namespace game::setting
