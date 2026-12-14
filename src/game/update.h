// The in-game updater (0.4.0): the debug menu's UPDATES page (ZL + ZR + Minus).
//
//  1. "Check for updates" asks GitHub for the port's releases
//     (api.github.com/repos/SantiBros/NFSMostWanted2012-Android-Switch/releases)
//     and finds the newest one with the port's .nro (NFSMostWanted2012-<version>.nro),
//     not a draft or a pre-release, whose tag names the same version.
//  2. A newer one shows its version, size and what is new (its description).
//     "Download and install" downloads the .nro through its release download
//     link (as a browser does: GitHub counts the download) into <this .nro>.new,
//     with the progress; then checks it: the size GitHub gives, the SHA-256
//     GitHub gives (or the release description lists), and that it is a
//     complete .nro of this port (title, author) of that version.
//  3. Only then this .nro becomes <name>.nro.old and the new one takes its name
//     (put back if a rename fails); a failed or stopped download changes
//     nothing and leaves no file behind. "Restart" starts the new version.
//
// Only the .nro is replaced: game/, save/, music/, cache/, logs/ and
// settings.ini are never touched, so progress and settings stay. The port uses
// the network only for this, and only when asked (the game's own online
// services stay blocked). Switch only; on a computer the page works against a
// local test server (NFSMW_UPDATE_SERVER, tools/tests/update_test.sh).
#pragma once

#include <string>
#include <vector>

namespace game::update {

enum class State { Off, Idle, Checking, UpToDate, Available, Downloading, Installed, Failed };

struct View {
    State state = State::Off;
    std::string action;              // the action row's text ("" when there is none)
    std::string status;              // what it is doing or found (the menu's help lines)
    std::string newest;              // the newest version found ("" before a check)
    std::string newest_title;        // its release's title
    std::vector<std::string> notes;  // what is new in it, as plain lines
    int percent = -1;                // download progress
};

// After paths::init: the running .nro (paths::self_nro()).
void init();
View view();
// A on the action row: check, install what was found, or restart with it.
void act();
// The main loop quits when this is set, then start_next() makes the homebrew
// loader start the installed .nro.
bool restart_requested();
void start_next();
// Once per frame on the main thread: joins a finished check or download.
void frame();

}  // namespace game::update
