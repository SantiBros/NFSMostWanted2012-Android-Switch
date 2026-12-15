===============================================================================
  NFS MOST WANTED 2012 FOR NINTENDO SWITCH               version @VERSION@
  A homebrew port by SantiBros
===============================================================================

WHAT THIS IS
------------
A port of the Android game Need for Speed: Most Wanted (version 1.3.128), the
mobile version of Most Wanted (2012), to the Nintendo Switch, as homebrew for
Atmosphere. The port loads the Android game's own libraries and answers
everything the game asks Android for (files, graphics, sound, input) with its
own Switch code; there is no phone or Android system underneath. The game's
OpenGL ES drawing goes to the Switch's graphics chip through deko3d, the
Switch's own graphics API (OpenGL through Mesa is the automatic backup). One part does work like an emulator: the game is 32-bit ARM code
and Switch homebrew runs 64-bit code only, so the Dynarmic recompiler
translates the game's code into the Switch's 64-bit code the first time it
runs, and the Switch then runs the translation.

The port contains NO game files. You need your own copy of the Android game
(its APK and OBB files); they stay on your SD card in the game folder.

This is not the Switch port of Need for Speed: Most Wanted (2005): that is a
different game and a different project. This one is called
"NFS Most Wanted 2012 Loader" in the Homebrew Menu and lives in
switch/NFSMostWanted2012/.

This project is not affiliated with or endorsed by Electronic Arts or Nintendo.


FEATURES
--------
  * 720p in handheld mode, 1080p when docked. You can dock or undock while
    you play: the resolution follows.
  * The game's controls page and tutorials name the Switch's buttons
    (+ and - instead of Start and Select, "Switch" instead of "MOGA").
  * The whole game is playable with the controller: driving, and every menu
    with a highlight you move with the D-pad. The touch screen still works.
  * Optional gyro steering: tilt the console or controller like a wheel.
  * Vibration: a thump for every crash (stronger for a hard one) and a
    buzz while you use nitro. Off, low, normal or strong.
  * All 11 of the game's languages, Russian, Japanese, Korean and Chinese
    included (the letters come from the Switch's own fonts).
  * The game's icon and title on your copy (taken from your APK at the
    first start), also on a forwarder made after that.
  * Achievements: 37 of the port's own, each with its icon, in Options ->
    ACHIEVEMENTS, with a notice when one unlocks.
  * Save states: in a race, pause -> SAVE STATES. Six slots with a picture;
    save and load the race at any moment. Your career save is not touched.
  * Your own songs: MP3 or FLAC files in the music folder play in the races
    with the game's songs (or instead of them).
  * Graphics through deko3d, the Switch's own graphics API: less work for the
    CPU on every frame than OpenGL. If deko3d ever fails on your console, the
    port uses OpenGL by itself (see GRAPHICS API below).
  * CPU clock "Auto": the console's own 1020 MHz while that holds 30 FPS,
    one step higher only while the game needs it, then back down.
  * GAME SETTINGS, in the game's own menus (Options -> GAME SETTINGS, or X on
    the game's SETTINGS page, also from the pause menu), four categories:
    graphics (detail level, phone effects, 3D resolution, anti-aliasing,
    anisotropic filtering), performance (frame-rate limit, VSync, clocks, CPU
    boost while loading, frame-rate counter), controls & sound (tilt
    steering, vibration, volume, your songs, achievement notices) and updates.
  * Updates from inside the game: GAME SETTINGS, UPDATES (see UPDATING).
  * Debug menu (ZL + ZR + Minus) for the technical side: the graphics API, GL
    on its own core, direct memory access, and live information (frame rate,
    clocks, temperatures, battery, loading times).
  * Online services are blocked: the game runs fully offline. The port goes
    online only when you ask it to check for an update.
  * Your progress is kept in save/ and survives updates of the port.


THE FOLDER
----------
  switch/NFSMostWanted2012/
  +-- NFSMostWanted2012.nro the port (the same name for every version)
  +-- README.txt            this guide
  +-- LICENSES.txt          the open-source parts of the port and their licenses
  +-- game/                 YOUR game files (never share or upload them).
  |                         You put in two files, the port does the rest:
  |     main.1003128.com.ea.games.nfs13_row.obb
  |                         the OBB file, exactly as it is (do NOT unzip it)
  |     <your APK>.apk      the game's APK (or one .xapk file instead of both)
  |                         At the first start the port takes these out of it:
  |     lib/                the game's 5 libraries (lib/armeabi-v7a/ in the APK)
  |     assets/             the APK's assets/ folder
  |     icon.jpg            the game's icon from your APK (put on the .nro)
  +-- save/                 everything to back up from time to time:
  |     progress/           your career: nfstr_save.sb holds your money (SP),
  |                         reputation and Most Wanted rank, cars and upgrades,
  |                         and the events you have done
  |     settings/           the game's own settings: language, game version,
  |                         the accepted user agreement
  |     states/             your save states (slot1.state ... slot6.state)
  |     achievements.txt    your achievements and the port's own counters
  +-- music/                YOUR songs for the races, if you want them: MP3 or
  |                         FLAC files (subfolders are fine). Make the folder
  |                         yourself. Artist and title come from the file's
  |                         tags, or from a name like "Artist - Title.mp3".
  +-- cache/                the port's own cache: translated game code and
  |                         compiled shaders, so later starts are faster (safe to
  |                         delete, it is rebuilt)
  +-- logs/                 log.txt (this start), previous-log.txt and
  |                         older-log.txt (the two starts before): attach them to
  |                         a bug report
  +-- settings.ini          the port's settings (created at the first start)

save/, cache/, logs/ and settings.ini are made by the port at its first start.
The folder and the .nro can be renamed or moved: the port always uses the
folder it was started from.

Coming from 0.3.2 or earlier: the first start of 0.4.0 tidies the folder by
itself. It moves log.txt into logs/, and removes what the port no longer
uses: the old versioned .nro (NFSMostWanted2012-0.3.2.nro and the like), the
source/ copy of the source code (it is on GitHub) and prepare_sd.py (which
the release zip put at the root of the SD card). Your game files, progress
and settings stay.


WHAT YOU NEED
-------------
  * A Nintendo Switch running Atmosphere, with the Homebrew Menu.
    Use emuMMC, and keep a backup of your SD card.
  * Your own copy of the Android game, version 1.3.128:
      - the APK, with the 32-bit build (lib/armeabi-v7a inside it)
      - the OBB file: main.1003128.com.ea.games.nfs13_row.obb (about 650 MB)
    or both together in one .xapk file.
  * About 1 GB free on the SD card.
  No computer program is needed: the console sets the game up by itself.


INSTALLING
----------
  1. Copy the "switch" folder from the release zip to the root of your SD card.
  2. Copy your APK and your OBB file into switch/NFSMostWanted2012/game/.
     Do not unzip or rename anything: the APK can have any name ending in
     .apk. If your copy of the game is one .xapk file, copy just that file.
  3. Start the port (see STARTING THE GAME). The first time, it sets the game
     up from your APK: a screen shows the progress (a few seconds, or about a
     minute for an .xapk), then press A and the game starts. After that, the
     APK (or .xapk) can be deleted from game/ to free space.

The port also fixes the usual copying mistakes by itself: the libraries left
in lib/armeabi-v7a/, an extracted assets folder in the wrong place, or the OBB
in a subfolder or with another name.

On a computer (optional, for those who prefer it): tools/prepare_sd.py in the
port's GitHub repository does the same before you put the card in the console.


STARTING THE GAME
-----------------
Hold R while you start any game on the console. The Homebrew Menu opens with
the full memory of a game (title-takeover mode). Choose
"NFS Most Wanted 2012 Loader" (by SantiBros, version @VERSION@). After its
first start it shows the game's icon and is called "NFS Most Wanted 2012".

A forwarder (an icon on the HOME menu that starts the .nro): make it after
the port has started once, so it gets the game's icon and title. From 0.4.0
on the .nro keeps one name (NFSMostWanted2012.nro), so a forwarder made for
it keeps working after updates. A forwarder made for an earlier version
(NFSMostWanted2012-0.3.2.nro and the like) has to be made again once.

Do not start it from the Homebrew Menu in the Album: there, homebrew only gets
about 440 MB of memory, which is not enough for the game.


CONTROLS
--------
Driving (the port hands the game a MOGA Pro gamepad, which it supports
natively; its controls page shows the Switch's buttons):

  Left stick ................ steer
  A ......................... drift
  L, or right stick down .... brake / reverse
  R, or right stick up ...... nitro
  + ......................... pause

Menus:

  D-pad / left stick ........ move the highlight (at the edge of a list: scroll)
  A ......................... press the highlighted button
  B ......................... back
  L / R, then A ............. pick a page in the bottom menu bar
  Right stick ............... drag like a finger (scroll lists, pan the map)
  + ......................... EasyDrive (start the next event) on the map
  Touch screen .............. works as on a phone

Gyro steering: in the game, Options > Controls > TILT TO STEER (also in the
pause menu under Controls). Hold the console level to drive straight; about
30 degrees of tilt is full lock. The buttons work as above.

GAME SETTINGS: in the game, Options > GAME SETTINGS, or X on the game's own
SETTINGS page (in a race: pause > SETTINGS > X). L / R (or a tap on a tab)
switch between its categories (GRAPHICS, PERFORMANCE, CONTROLS & SOUND,
UPDATES), Up/Down picks a setting, Left/Right or A changes it, B goes back.
Changes are saved at once in settings.ini; NEXT START marks the ones that
apply when the game starts again. In Spanish when the game is in Spanish.

Debug menu: hold ZL + ZR and press Minus. Two pages: SYSTEM (the graphics API,
GL on its own core, direct memory access) and INFORMATION (live figures).


GRAPHICS API
------------
The port draws with deko3d, the Switch's own graphics API: the game's drawing
goes to the GPU without Mesa's OpenGL driver in between, which saves CPU time
on every frame. OpenGL (Mesa, what the port used up to 0.3.2) is the backup:
  * If deko3d does not start, that start uses OpenGL.
  * If a start on deko3d stops before the game has drawn for half a minute (a
    crash, a freeze, or closed from HOME), the next start uses OpenGL, and
    keeps to it until you choose deko3d again in the debug menu (SYSTEM,
    Graphics API: choose OpenGL, then deko3d).
  * If deko3d reports a GPU error, the port says so and closes; the next
    start uses OpenGL.
  * Hold ZL while the port starts to use OpenGL for that start only.
  * debug menu, INFORMATION, "Graphics" shows which one is running and why.
The first start on deko3d compiles the game's shaders (a few seconds in the
first races); they are kept in cache/deko3d.cache for the next starts.


UPDATING
--------
From inside the game (0.4.0 and later; the console must be online):
  1. Open Options > GAME SETTINGS and go to UPDATES (L / R).
  2. "Check for updates" (A) asks GitHub for the newest release. A newer one
     shows its version, its size and what is new.
  3. "Download and install" (A) downloads the new .nro from the release, with
     its progress, and checks it: the size and SHA-256 the release gives, and
     that it is this port's .nro of that version. Only then does it take the
     place of the running one; the old one is kept as
     NFSMostWanted2012.nro.old. If anything fails, nothing is changed.
  4. "Restart with ..." (A) closes the game and starts the new version (what
     the game had not saved yet is lost, as when you quit).
Only the .nro is replaced: game/, save/, music/, cache/, logs/ and
settings.ini stay as they are.
Going back: delete NFSMostWanted2012.nro and rename NFSMostWanted2012.nro.old
to NFSMostWanted2012.nro.

By hand (or from 0.3.2 and earlier, which have no updater):
  1. Copy the "switch" folder of the new release zip onto the SD card, as when
     installing. game/, save/ and settings.ini are kept.
  2. If an older .nro is still there (NFSMostWanted2012-0.3.2.nro or the
     like), the new version removes it the first time it starts.
  3. If you use a forwarder made for an older version, make it again after the
     new version's first start (once: from 0.4.0 on the name stays the same).

Coming from the folder switch/NFSMostWanted/ (the port's folder before it was
renamed in 0.2.0, to tell it apart from the Most Wanted (2005) port), or from a
test version in switch/nfsmw/: just copy the new "switch" folder onto the SD
card and start "NFS Most Wanted 2012 Loader". The first time it starts, it
moves your game files, progress and settings from the old folder into
switch/NFSMostWanted2012/ and removes the old version.


TROUBLESHOOTING
---------------
  "Game files missing" or "Game data missing"
      The message names what is missing. Put your APK (or .xapk) and the OBB
      into switch/NFSMostWanted2012/game/ and start the port again.

  "Setting up the game did not work"
      The message says why: an APK with only the 64-bit build (the port
      needs the one with lib/armeabi-v7a), a damaged APK (copy it again), or
      not enough free space on the SD card.

  "... is not a valid OBB"
      The OBB must be the original file, unchanged. Do not unzip it.

  "A game file is damaged"
      One of the game's libraries in game/lib/ was cut off or damaged (an
      interrupted copy, or an SD card error). The port has already deleted
      it: put your APK back into game/ and start again, and it takes a fresh
      copy out of it. If this keeps happening, check your SD card on a PC.

  The game closes right after it starts
      0.2.8 fixes a crash at start-up that happened on some consoles. If it
      still closes, look at the end of logs/log.txt (or logs/previous-log.txt, the start
      before): a CRASH section, or a line marked E/, says what happened. Make
      sure you started with R + a game. Then please send the logs (and the
      newest file in sd:/atmosphere/crash_reports/, if there is one) with a
      report.

  The game crashes, the screen stays black, or the picture looks wrong
      Start the port while holding ZL: it then draws with OpenGL instead of
      deko3d. If that helps, choose OpenGL in the debug menu (SYSTEM,
      Graphics API) and please report it with the logs. Otherwise, in
      settings.ini, try  direct_memory=off  and then  gl_thread=off
      (one at a time; each takes effect at the next start).

  The update did not work
      The UPDATES page says why (the console offline, GitHub's limit of
      requests for an hour, the SD card full...). Nothing was changed: try
      again later, or copy the new release zip onto the SD card by hand.

  Low frame rate
      Turn on the counter in GAME SETTINGS, PERFORMANCE (Frame-rate
      counter: Full).
      logs/log.txt gets a "perf:" line every 10 seconds that ends by naming
      what holds the frame rate back (game code, graphics driver or GPU), and
      a "CPU clock auto" line whenever Auto changes the CPU clock. With the
      CPU clock on Auto the port raises it by itself when the game code needs
      it; when the GPU holds it back, a higher GPU clock helps.

  Short stutters although the counter shows 30
      The "perf:" lines in logs/log.txt count them ("hitches") and show how long
      the game waited for the SD card ("game waited"). Please send the logs
      with a report. A slow or nearly full SD card makes them worse. The
      first session after installing the port has more of them: the JIT
      cache (cache/ folder) is filled then, and used from the next start on.

  Slow loading
      The first start after installing (or after deleting cache/) is the
      slowest; later starts translate the game's code ahead of time. The log
      has a line "thread ... finished after ..." for each loading screen.

  The sound crackles
      Lower the Sound volume in GAME SETTINGS (70% is the default; 100% is
      the game's full mix, which crackles at loud moments). If the sound
      breaks up instead, the log counts the "dropouts": please send it.

  The console freezes
      Wait a moment and try to close the game from the HOME menu before you
      hold the power button: forcing the console off while it writes to the SD
      card can damage files.

When you report a problem, attach the files in logs/ from this folder.


WHAT'S NEW
----------
0.4.0
  * Thank you: the port has passed 2,000 downloads on GitHub.
  * Achievements: 37 of the port's own, with their own icons, from the
    opening race to ten hours of play. Options -> ACHIEVEMENTS (where MORE
    GAMES was): all, unlocked or locked (L/R), each with its progress or the
    day it was unlocked. A notice drops in when one unlocks (GAME
    SETTINGS, CONTROLS & SOUND, "Achievement notices"). Progress already in your save
    counts. Kept in save/achievements.txt.
  * Save states: in a race, pause -> SAVE STATES (where HELP was; the help
    pages are still in Options). Six slots with a picture, the event, the
    race clock and the date. X saves, A loads, Y deletes (press twice), B
    goes back. A state loads only in the event it was saved in. Kept in
    save/states/; your career save is never touched.
  * Your own songs: put MP3 or FLAC files in a folder named music beside the
    .nro. They play in the races and show in the pause menu's song box like
    the game's own. GAME SETTINGS, CONTROLS & SOUND, "Your songs": with the
    game's (default), only yours, or off. Files that aren't really MP3 or
    FLAC, or are damaged, are left out (the log says why).
  * Fixed for real this time: docked, the map stopped loading its pictures
    after a few events, then entering an event crashed. The cause: on the
    Switch the graphics driver takes the memory of every texture from the
    port's own memory, where big and small pieces are mixed. Docked, the
    map's pictures are 58 and 64 MB, made on every visit to the map; while
    an event loads, small long-lived data fills the space they leave, so
    after a few rounds a 64 MB piece no longer fits and the map stays black.
    Big pieces (1 MB and more) now have their own area, as on Android, and
    the game data cache keeps its memory in one piece. The log now shows the
    port's own memory every 10 seconds.
  * deko3d: the game is drawn with the Switch's own graphics API instead of
    Mesa's OpenGL driver, for less CPU work on every frame. The game's
    shaders are rewritten for deko3d and compiled on the console (kept in
    cache/deko3d.cache). OpenGL stays as the automatic backup, and ZL held at
    start chooses it for one start (see GRAPHICS API).
  * Updates inside the game: GAME SETTINGS, UPDATES. It finds the newest
    release on GitHub, shows what is new, downloads it with its progress,
    checks it (size, SHA-256, that it is this port's .nro of that version)
    and installs it; your saves and settings stay. If anything fails,
    nothing is changed.
  * CPU clock "Auto" (the new default): the console's own 1020 MHz while that
    holds 30 FPS, one step higher only while the game needs it, then back
    down. Fixed clocks can still be chosen. A settings.ini that had the CPU
    on "stock" (the old default) moves to Auto.
  * GAME SETTINGS: the port's settings in the game's own menus, in the
    game's style. Options -> GAME SETTINGS (where USAGE SHARING was: EA's
    usage statistics, and the port is offline), or X on the game's SETTINGS
    page, so also in a race: pause -> SETTINGS -> X. Four categories (L/R):
    GRAPHICS, PERFORMANCE, CONTROLS & SOUND, UPDATES. The debug menu keeps
    the technical settings (graphics API, GL thread, direct memory) and the
    live information.
  * A tidier folder, like the Spider-Man 2 and Pepperland ports': one .nro
    name for every version (forwarders keep working), saves, save states and
    achievements together in save/, the logs in logs/ with the two previous
    starts kept, and no source/ copy or prepare_sd.py in the release. The
    first start tidies an existing folder by itself.

Earlier versions: see CHANGELOG.md in the port's GitHub repository.


ABOUT THIS BUILD
----------------
  Version ........... @VERSION@
  Built ............. @DATE@
  NFSMostWanted2012.nro, SHA-256 (as released):
      @SHA256@
      The port puts your game's icon on the .nro at its first start, which
      changes the file, and so this value.


CREDITS
-------
Port by SantiBros.

Built with Dynarmic, libnx, deko3d, UAM (libuam), Mesa, libdrm_nouveau,
newlib, fmt, mcl, oaknut, robin-map, Boost, stb and zlib (see LICENSES.txt),
and the devkitPro toolchain. The deko3d graphics layer and the in-game updater
are adapted from the author's own Spider-Man 2 (Xbox) port, and the updater
also follows his Pepperland port.

Need for Speed and Most Wanted are trademarks of Electronic Arts Inc. Nintendo
Switch is a trademark of Nintendo. This project is not affiliated with or
endorsed by either company. Please support the original game.


SUPPORT
-------
The port is free. If you enjoy it, you can support its development at
https://ko-fi.com/santibros
