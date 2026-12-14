// Where the port keeps its files: everything lives in one folder, the one the
// .nro was started from on the Switch (sd:/switch/NFSMostWanted2012/ by default;
// the folder and the .nro can be renamed), NFSMW_ROOT (or ./gamedata) on the
// desktop. Since 0.4.0 it is laid out like the Spider-Man 2 and Pepperland
// ports' folders:
//
//   NFSMostWanted2012.nro   the port (any name works; one name for every version
//                       since 0.4.0, so a forwarder keeps working after updates)
//   README.txt, LICENSES.txt   the guide and the open-source licenses
//   game/               files from the player's own copy of the game
//     main.1003128.com.ea.games.nfs13_row.obb   the game data, unchanged
//     lib/              the 5 armeabi-v7a libraries from the APK
//     assets/           the APK's assets/ folder
//   save/               everything to back up
//     progress/         the career save (nfstr_save.sb): money, reputation,
//                       cars and upgrades, events, Most Wanted progress
//     settings/         the game's own settings and small state files
//                       (language, version, agreement accepted, ...)
//     states/           the save states (slot1.state ...)
//     achievements.txt  the achievements and the port's counters
//   music/              the player's own songs (made by the player)
//   cache/              the port's own caches, rebuilt when missing (safe to delete)
//   logs/               log.txt (this start), previous-log.txt, older-log.txt
//   settings.ini        the port's own settings (also changed in the debug menu)
//
// The game sees Android paths; from_android() maps them into this layout:
//   /data/data/<pkg>/files/var/nfstr_save*      -> save/progress/
//   /data/data/<pkg>/{files,files/var,files/var1}/x, other app files,
//   /sdcard/Android/data/<pkg>/files/x          -> save/settings/x
//   /sdcard/Android/obb/<pkg>/                  -> game/
//   /proc, /sys (CPU and memory information)    -> built into the .nro (romfs)
//
// Folders of earlier versions (lib/, apk/assets/, fs/, the OBB next to the
// .nro, save/internal, save/external, save/system; the states/ and
// achievements.txt that test builds of 0.4.0 kept beside the .nro) are moved into this layout at start-up, so
// existing progress is kept. So are the files of the port's folder under its
// earlier names (sd:/switch/NFSMostWanted/, sd:/switch/nfsmw/), when it holds
// this port's files; the old version's .nro is then removed. What earlier
// releases put in the folder and no longer needs (the source/ copy of the
// source code, log.txt beside the .nro, the versioned .nro files) is removed.
#pragma once

#include <string>

namespace game::paths {

// Find the port's folder (Switch: from argv[0], the path of the .nro).
void init(int argc, char** argv);
const std::string& root();
// The .nro that is running (full path), empty when not known.
std::string self_nro();

std::string game_dir();      // <root>/game
std::string lib_dir();       // <root>/game/lib
std::string assets_dir();    // <root>/game/assets
std::string obb();           // the OBB file (in game/, or where an older layout had it)
std::string save_dir();      // <root>/save
std::string progress_dir();  // <root>/save/progress
std::string settings_dir();  // <root>/save/settings
std::string settings_file(); // <root>/settings.ini (the port's settings)
std::string states_dir();    // <root>/save/states (0.4.0: <root>/states)
std::string achievements_file();  // <root>/save/achievements.txt (0.4.0: beside the .nro)
std::string log_dir();       // <root>/logs
std::string log_file();      // <root>/logs/log.txt
// Before the log is opened: logs/ made, the last two starts' logs kept as
// previous-log.txt and older-log.txt (a start that crashed is not lost when the
// port is started again). Once per run.
void rotate_logs();
std::string cache_dir();     // <root>/cache: the port's own caches (safe to delete)
// The same, as shown to the player ("switch/NFSMostWanted2012/logs/log.txt").
std::string display(const std::string& host_path);

// Host path for an absolute, normalized Android path the game uses.
std::string from_android(const std::string& path);

// Move the files of earlier layouts into this one and create the folders.
// Call once at start-up, after init().
void prepare();

}  // namespace game::paths
