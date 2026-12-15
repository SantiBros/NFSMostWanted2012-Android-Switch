# Changelog

All notable changes to the port. The release zip's `README.txt` carries the newest ones.

## [0.4.0]

Thank you: the port has passed **2,000 downloads** on GitHub.

### Added
- **Achievements.** 37 achievements of the port's own (names, conditions and pixel-art icons
  made for it), from the opening race to ten hours behind the wheel: gold medals, the Most
  Wanted list, drift and jump distances, police takedowns, billboards, cars owned, paint and
  mods, crashes, nitrous, tilt steering, save states and your own songs. They live in the game's own menu: in
  **Options, MORE GAMES is now ACHIEVEMENTS** (EA's More Games page is gone anyway). The page
  shows how many are unlocked, each one with its icon (grey while locked), what it asks for,
  a progress bar or the date it was unlocked, and filters for all, unlocked and locked
  (L/R or a tap). A notice with the icon drops in at the top of the screen when one unlocks
  (`achievement_notices=on|off`, GAME SETTINGS, CONTROLS & SOUND). Progress already made in your
  save counts at the first start. Kept in `save/achievements.txt`.
- **Save states.** Save a race at any moment and load it again, without checkpoints: in the
  **pause menu, HELP is now SAVE STATES** (the help pages are still in Options). Six slots, each
  with a picture of the moment, the event's name, the race clock and the date. A loads, X saves,
  Y deletes (press it twice), B goes back; touch works too. A state belongs to its event: one
  saved in another event is marked and can't be loaded there. Loading puts back every racer's
  car (position, speed, spin, wheels, loose parts), your nitro and the race clock; police and
  traffic carry on from where they are.
  Kept in `save/states/slot1.state` ... `slot6.state` and kept between sessions. The game's own save
  (career, cars, money) is never touched: a state only rewinds the race in progress.
- **Your own songs (MP3 and FLAC).** Put them in the `music` folder beside the `.nro` (subfolders
  too). At the start the port finds them, reads their artist and title (ID3 or FLAC tags, else
  "Artist - Title" from the file name) and adds them to the game's race playlist: they play in
  races and show in the pause menu's song box like the game's own tracks. `custom_music=mix`
  (with the game's songs, the default), `only` or `off` (GAME SETTINGS, CONTROLS & SOUND, next start).
  Files that aren't really MP3 or FLAC, are cut short or damaged, or use what the console's
  decoder can't play are skipped, each with the reason in the log, and never stop the game.
  No conversion, no tools: the files are read from the card as they are.

- **deko3d.** The game is drawn with deko3d, the Switch's own graphics API, instead of Mesa's
  OpenGL ES driver: `src/gfx/dk_gles.cpp` answers the game's OpenGL ES 2.0 calls (and the port's
  own: the overlay, anti-aliasing, save-state pictures) on deko3d, adapted from the Spider-Man 2
  port's GL layer. The game's GLSL ES is rewritten for deko3d (`src/gfx/dk_glsl.cpp`) and compiled
  on the console by libuam, deko3d's shader compiler; the compiled programs are kept in
  `cache/deko3d.cache`. All 27 of the game's shader programs seen in the menus, the map, events,
  races and the garage, and the overlay's 3, compile for deko3d on a computer
  (`tools/dkshaders`).
- **OpenGL as the automatic backup.** If deko3d does not start, that start uses OpenGL. If a start
  on deko3d stops before the game has drawn for half a minute, or deko3d reports a GPU error, the
  next starts use OpenGL until deko3d is chosen again (debug menu, SYSTEM, **Graphics API**;
  `settings.ini`: `graphics_api`, `deko3d_failed`). **ZL** held at start chooses OpenGL for that
  start. The INFORMATION page shows which one runs and why.
- **Updates inside the game:** GAME SETTINGS' **UPDATES** page asks GitHub for the newest
  release, shows its version, size and what is new, downloads its `.nro` (through the release's
  download link, so GitHub counts it) with the progress, checks it (the size and SHA-256 GitHub
  gives, and that it is this port's `.nro` of that version) and only then puts it in place of the
  running one, keeping that as `NFSMostWanted2012.nro.old`; then restarts with it. A failed or
  stopped download changes nothing. Saves, settings and the other folders are never touched.
  Tests: `tools/tests/update_test.sh`.
- **CPU clock Auto**, the new default: the console's own 1020 MHz while that holds 30 FPS, one
  step higher only while the game's code (or the GL thread) needs it, then back down after a few
  calm seconds (`src/game/clock_governor.h`; tests: `tools/tests/clock_governor_test.cpp`). The log
  has a line for each change. A `settings.ini` with the CPU on `stock` (the old default) moves to
  Auto; a fixed clock stays as chosen.
- **GAME SETTINGS**, the port's settings in the game's own menus, drawn in its style like the
  port's other pages: in **Options, USAGE SHARING is now GAME SETTINGS** (EA's usage statistics,
  sent online: the port is offline), and the game's own **SETTINGS page has a GAME SETTINGS
  sign** at its top right (**X** or a tap), so it is also there in a race: pause, SETTINGS, X.
  Four categories, switched with L / R or a tap: **GRAPHICS** (detail level, phone effects, 3D
  resolution, anti-aliasing, anisotropic filtering), **PERFORMANCE** (frame-rate limit, VSync, the
  CPU, GPU and memory clocks, the CPU boost while loading, the frame-rate counter), **CONTROLS &
  SOUND** (tilt steering, tilt for full lock, invert tilt, vibration, sound volume, your songs,
  achievement notices) and **UPDATES** (the in-game updater). Each setting has its help, the
  recommended value and what the chosen one costs; changes are saved in `settings.ini` at once
  and most apply while you play (NEXT START marks the others). In English, or Spanish when the
  game is in Spanish (the updater's messages too). Touch works too.

### Fixed
- **Docked, the map stopped loading its pictures after a few events, then entering an event
  crashed** ([issue #1](../../issues/1)): this time the actual cause. On the Switch the GPU's
  memory comes from the port's own heap (Mesa's driver takes every texture with `memalign`),
  and that heap (newlib's malloc) has no `mmap`: big blocks share it with small ones. Docked,
  the map's two pictures are 58 and 64 MiB, made on every visit to the map and freed when an
  event starts; while the event loads, small long-lived blocks (cached game data, the JIT's
  and the driver's data) settle in the space they left. Back on the map a 64 MiB texture no
  longer fits there and takes new memory, every round, until no gap is big enough: the texture
  can't be made and the map is drawn black with only the names on it. Handheld the same
  pictures are 16 MiB and the whole game needs less, so it keeps going far longer. Rebuilt on the
  PC by replaying a 1080p session's every allocation through newlib's own malloc on a heap of
  the Switch's size: the free space shrank with every round (939 → 382 MiB in six) and,
  depending on the heap's size, the first texture failed after two to six rounds. Now blocks of
  1 MiB and more (textures, upload buffers, the guest space, the JIT's code) have their own
  region at the top of the heap, as Android and PCs give them their own memory mappings, and the
  cache of game data keeps its blocks in one allocation. The same replay: the free space stays
  at 643 MiB round after round, and the session runs on a heap 200 MiB smaller than 0.3.2 needed.
  0.3.2's change (big blocks of the game's own heap) is kept, but was not the cause.

### Changed
- **The debug menu** (ZL + ZR + Minus) keeps the technical side: a SYSTEM page (graphics API, GL
  on its own core, direct memory access, and a row that opens GAME SETTINGS) and the INFORMATION
  page. The settings and the updater it had moved to GAME SETTINGS, so nothing is in two places.
- The log: the `perf:` lines show the port's own heap (`host heap ...: small blocks ...,
  big blocks ... in ..., largest gap ..., free between ...`) and end with `OUT OF MEMORY` if it
  ever runs out; a big texture that can't be made logs `GL: out of memory making a WxH texture`.
- `settings.ini`: `custom_music` and `achievement_notices` (an older file gets them at the next
  start, keeping your values).
- **The port's folder**, like the Spider-Man 2 and Pepperland ports': the `.nro` has one name for
  every version (`NFSMostWanted2012.nro`: forwarders keep working after updates); save states and
  achievements go into `save/` with the saves; the log goes into `logs/`, where the two starts
  before it are kept too (`previous-log.txt`, `older-log.txt`). The release zip no longer has a
  copy of the source code (`source/`) or `prepare_sd.py`, and `game/` comes with a short note on
  what goes in it. The first start of 0.4.0 tidies an existing folder by itself: it moves the
  files, and removes the old versioned `.nro`, `source/` and the `prepare_sd.py` the old zip put at
  the root of the SD card (each only when it is the port's own).
- The release has the `.nro` on its own as well (`NFSMostWanted2012-<version>.nro`): the file the
  in-game updater downloads.

## [0.3.2]

### Added
- **Vibration** (debug menu CONTROLS & SOUND, `vibration=off|low|normal|strong`, normal by
  default). The Android game never vibrates; the port now rumbles the controller in use
  (handheld, Pro Controller, Joy-Con) with two things the game already does. Each crash of
  your car gives a thump: the game picks a light, medium or hard camera shake for it, and the
  port matches that against the game's own three levels, so a scrape is a tap and a head-on
  hit is a jolt. While you use nitro there is a steady buzz (from the HUD's nitro gauge
  going down). It stops in the HOME menu and while the debug menu is open; changing the
  setting gives a short test pulse.
- **The game's icon and title on your copy of the port** ([issue #3](../../issues/3)). The
  released `.nro` keeps the port's own plain icon (no EA artwork is shipped). At the first
  start the port takes the icon out of your APK, keeps it as `game/icon.jpg`, and writes it
  into the `.nro` together with the title "NFS Most Wanted 2012". The Homebrew Menu shows it
  from then on, and a **forwarder made from the `.nro` after that first start** shows the
  game's icon and full title. A forwarder made before keeps the old icon until you make it
  again. `tools/prepare_sd.py --nro` does the same on a computer.

### Fixed
- **Docked, the map stopped loading after a few events, then entering an event crashed**
  ([issue #1](../../issues/1), docked, started from a forwarder). Docked, the game picks its
  biggest menu and map pictures and loads each texture pack whole: blocks of 58 to 67 MiB, two or
  three alive at once (up to about 250 MiB) and freed a moment later. The port's heap for the game
  (1 GiB on the console) gave them whatever gap fitted best, between the game's long-lived data,
  so the free memory broke up a little more on every visit to the map. Big blocks (1 MiB and up)
  now come from the top of the heap and everything else from the bottom, as Android's own malloc
  keeps such blocks in separate mappings, so the space they leave joins up again. Without the
  report's `log.txt` this is the most likely cause found on the PC test build at 1080p, not yet
  confirmed on a console; the next `log.txt` will show it either way (see Changed).
- **Java objects the game no longer used were never freed.** There is no Java VM in the port,
  and its stand-in kept every object the game made (and the game draws every text into a new
  bitmap). They are now freed as JNI defines it (local and global references, a mark-and-sweep
  pass between frames). A slow leak (about 4 MiB in ten minutes at 1080p), but a real one.
- **Russian, Japanese, Korean and Chinese were blank** ([issue #2](../../issues/2)). The
  game draws its text with its own font, which only has Latin letters; on a phone, Android
  fills in the missing letters from the system's fonts, and the port had nothing to fill
  them with. It now uses the Switch's own system fonts (the ones the HOME menu uses) for any
  letter the game's font lacks: the language list shows Русский, 日本語, 한국어 and 简体中文,
  and the game's text shows up in those languages.

### Changed
- **Texture filtering is now called Anisotropic filtering** (debug menu GRAPHICS,
  `anisotropic_filtering=`), its usual name. Same options (off, 2x to 16x) and the same
  default (4x); a `settings.ini` from 0.3.1 keeps its choice.
- `log.txt`: the `perf:` lines also show the game's own memory (`game heap 47 MiB in use, 88 of
  1024 MiB taken, largest free 886 MiB`), the Java objects the port keeps for the game and the
  game's textures (`GL textures 15 (146 MiB)`); every block of 16 MiB or more the game asks for
  gets a line with the largest free block left, and an allocation that fails says how much was
  in use and free. A report then shows whether, and how, the game ran short of memory.

## [0.3.1]

### Added
- **Phone effects** (debug menu GRAPHICS, `phone_effects=high`, on by default). The game picks
  a detail level from the phone's speed, and the fast phones' levels turn on effects that the
  port's recommended level, Medium, leaves out: haze in the distance, wet, shiny roads, sky
  reflections on the cars, smoke, the engine's echo in tunnels. They come from a word of
  feature flags the game fills once from its detail level; the port now adds High's effect
  flags to Medium before the game reads them. What makes High slow is something else: High
  also leaves out two of Medium's "fewer objects" flags. On the PC test build, in the same
  automated race, Medium with the effects took 12.1 ms of game code per frame (Medium alone
  12.0 ms, High 16.2 ms). "Top phones" also adds Highest's live car reflections and brake
  lights, but costs about as much as High. Takes effect at the next start.
- **Anti-aliasing** (debug menu GRAPHICS, `anti_aliasing=off|2x|4x`, off by default): smoother
  edges. The game has multisampling code, but EA left the GL calls it needs empty in the
  Android version, so no phone ever had it; the port does it below the game. It costs GPU
  time (more when docked), so it is off unless you turn it on. It does nothing at detail level
  Highest, which draws the race into a texture of its own first.
- **Texture filtering** (debug menu GRAPHICS, `texture_filtering`, 4x by default): the road
  ahead and building walls stay sharp instead of blurring with distance (anisotropic filtering,
  which the game never asks for). Cheap for the GPU; off, 2x, 4x, 8x or 16x.
- **CPU boost while loading** (debug menu PERFORMANCE, `loading_boost=on`). While the game
  loads (a loading screen, a car in the garage) the CPU runs at 1785 MHz, as official Switch
  games do, then goes back to the normal clock. Loading on the console is almost all CPU work
  (in the report's log, a race: 33 s of CPU time in 39 s), so loading screens should get up to
  about a third shorter (1785 instead of 1020 MHz); not yet measured on a console. Loading
  also needs less CPU time: the C library functions the game calls millions of times per load
  on a few bytes each (`strcmp`, `strlen`, `tolower`, `toupper`, clearing small blocks) now run
  as guest code instead of a trip out of the JIT for each call: on the PC test build, a race's
  loading thread went from 2.9 to 2.5 s of CPU time.
- **A bigger debug menu**, in four pages switched with L / R: PERFORMANCE, GRAPHICS, CONTROLS &
  SOUND (tilt steering on/off, how far to tilt for full lock, invert; until now only in
  `settings.ini` and the game's options) and INFORMATION (live: frame rate, clocks, SoC and
  board temperature, battery, memory, threads, the latest loading times, session time).

### Fixed
- **After a long session, cars stopped appearing in the garage, and then the next race stayed on
  a black screen.** Reported with a `log.txt` from about an hour of play. The game starts a new
  thread for every car the garage shows and for every loading screen. The Switch gives a game 96
  threads, and a thread gives its place back only when it is released. The Switch's homebrew
  library can't release a thread by itself (`pthread_detach` does nothing there), and the port
  relied on it, so every finished thread kept its place, and its 1 MiB of memory, until the game
  was closed. In the report, after 88 of the game's threads and the port's own 8, no new thread
  could start: the car being loaded never showed, and the next race never loaded. The port now
  releases each thread as soon as it has finished, so the count stays the same however long you
  play. Every version up to 0.3.0 had this; browsing many cars in the garage brought it on sooner.

### Changed
- **Updates no longer throw away the JIT cache.** Up to 0.3.0 the cache was tied to the port's
  version, so the first session after each update was slower (the code was translated again).
  From 0.3.1 on it is kept across updates (it only lists where the game's own code starts, which
  an update doesn't change). Updating to 0.3.1 itself still starts a new one, once.
- `log.txt`: the `perf:` lines end with the number of threads running (`threads 10`); each
  loading screen gets a line with its length (`loading screen: 24.1 s (CPU boost)`); and each
  long load says where its time went outside the game's own code (`host calls 4.10 s: fread
  1.92 s ...`), to show what to speed up next.

## [0.3.0]

### Added
- **Dock and undock while you play.** Up to 0.2.8 the resolution was chosen when the game
  started: after docking or undocking, the console scaled the picture, and only a restart gave
  the native resolution. The game itself can't change its screen size once it has started, so
  the port now changes the real screen around it: when the console is docked or undocked, it
  re-creates the window at the new size (1280×720 handheld, 1920×1080 docked) and draws
  everything the game renders at that size, the 3D scene included. A game started handheld and
  then docked renders a true 1080p; one started docked and then undocked renders 720p again.
  The switch takes a moment and is logged in `log.txt`. When you don't dock or undock, nothing
  changes.
- **The game's texts name the Switch's buttons.** The game was written for a MOGA gamepad, so
  its controls page and tutorials said "MOGA", "Start" and "Select". In all 11 languages they now
  say "Switch", + and − ("SWITCH GAME CONTROLS", "Tap the + button to PAUSE"). The port changes
  the game's text tables in memory as the game reads them, one text at a time (the game shares
  words such as "START" between texts; only the controller ones change); the OBB on your SD card
  is not touched. On the map, the EasyDrive button shows a + in its middle.
- **New controller pictures on the controls pages.** The drawing of the MOGA gamepad is replaced
  by two drawings of the port's own, in the game's style: a handheld console in handheld mode and
  a gamepad when docked; the picture changes by itself when you dock or undock. The buttons are
  where they are on the Switch: X on top, Y left, A right, B bottom, − and + at the top, L and R
  on the shoulders. The pages' callout lines follow: on the game controls page the drift line
  points at A and "Tap the + button to PAUSE" sits above the picture, pointing at +; on the menu
  controls page everything moves down to make room for EASYDRIVE above the picture, the face
  buttons' callouts show what each button does, and the callout for Origin (EA's online account,
  not available offline) is gone.

### Fixed
- **A rare crash of the game while loading into a race.** Found while testing 0.3.0 (it is in
  0.2.8 too): a function of the game that stores per-frame values could be called before the slot
  it writes to existed, and the game crashed reading address 0x3C. It is a sibling of the timing
  function fixed in the first release, with the same symptom. The function now stores nothing
  until its slots exist.

### Changed
- **An honest description of how the port works.** The README called the port "not a phone
  emulator" right before saying that the game's code is translated on the fly. Both were true,
  but together they were misleading: the CPU part is emulation (the game is 32-bit ARM code,
  Switch homebrew can only run 64-bit code, so Dynarmic recompiles it), and nothing else is
  (no phone, no Android system, no emulated GPU). The README, the player's guide and
  [How it works](docs/TECHNICAL.md#how-it-works) now say so plainly, and explain why the game's
  code can't run on the Switch without translation.
- **Performance: unchanged.** Nothing from earlier versions was taken out. On the PC test build,
  in the same automated race with the JIT cache, the race's loading thread took 3.2–3.6 s
  (0.2.8: 3.3–3.4 s) and the game's code 10.1–11.0 ms per frame (0.2.8: 10.4–10.7 ms, medians of
  each run): the same, within the runs' own spread. Docking support costs a comparison per frame
  until the console's mode changes; the texts are changed once, on a background thread at
  start-up, and the picture once per texture pack as the game loads it.
- As after every update, the first start rebuilds the JIT cache.

## [0.2.8]

### Fixed
- **The port crashed at start-up on some consoles**, right after loading the game's libraries
  (every version up to 0.2.7). The game expects its memory to start out as zeros, as on a phone.
  On the Switch, the memory the port takes still held what the program that ran before it left
  there (the Homebrew Menu, a forwarder), and the port did not clear it. Where those leftovers
  reached the game libraries' data, the game's C++ library started up with garbage and crashed.
  How much is left over depends on what ran before, so it happened on some consoles and not on
  others. The port now clears its memory before the game starts (a fraction of a second).
- **A cut-off or damaged game library made the port close right after it started, without a
  message.** The loader trusted the library's headers and read past the end of the file. It now
  checks each library as it loads it. One that is cut off or malformed is deleted, and the port
  says so: put your APK back into `game/` and start again, and the port takes a fresh copy out
  of it.
- The game libraries are read in one go instead of through a stream, a few hundred bytes at a
  time. In the Switch-like test build (the console's memory and JIT model, emulated on a PC,
  which exaggerates the difference), loading the 11 MB game library went from 1.3 s to 0.06 s.

### Added
- **Crash reports in `log.txt`.** When the port crashes, `log.txt` now ends with a `CRASH`
  section: what went wrong, where (an offset in the port's code that can be looked up in that
  release's `nfsmw.elf`), which game thread it was and what it was doing. Before, the log could
  stop up to a second before the crash, with nothing about it. An error the port did not expect
  (such as running out of memory) now ends with a message instead of closing silently.
- `log.txt` shows each library's size and CRC-32, and says when one is not the 1.3.128 build the
  port was tested with, or when one changed after the setup took it out of the APK (an SD card
  error, most likely). The setup keeps those checksums in `game/lib/checksums.txt`.
- `log.txt` starts with the console's firmware version, how the port was started (as an
  application with R + a game or a forwarder, or as an applet) and by which loader, and the
  memory it may use; after the start-up reservations it logs the memory left.

### Changed
- `log.txt` is written straight through the SD card's file system and closed whenever the port
  ends.
- As after every update, the first start rebuilds the JIT cache.

## [0.2.7]

### Faster loading
- **Translated code is reused.** The game's ARM code is translated for the Switch's CPU the
  first time it runs, and the game starts a new thread for every loading screen, which used to
  start with nothing translated. A new thread now takes over a finished thread's translations.
- **New: the JIT cache.** The port remembers which parts of the game's code were translated
  (in the new `cache/` folder) and, from the second start on, translates them ahead of time:
  for the loading screens while the game starts up, and for the races while the game waits
  for the graphics at the end of each frame. On the PC test build, with the cache from an
  earlier session, the garage's loading thread needs 0.6 s instead of 2.8 s and the race's
  3.6 s instead of 7.9 s (the console is slower, but gains in the same way). Turn it off
  with `jit_cache=off` in `settings.ini`; `cache/` can be deleted at any time.
- Decompressing the game data (zlib's `inflate_fast`) and hashing it now run as native code,
  bit-identical to the game's own code.

### Fewer stutters
- **0.2.6 read the game data one byte at a time through the C library** (the data cache had
  no buffer in front of it), and on the Switch every one of those bytes made the library
  check every open file. The data streams have a buffer again. This affected both the loading
  screens and the races.
- With the JIT cache, code a race needs for the first time (a police chase starting, the crash
  camera) is usually translated before it runs, instead of stopping the game for a moment.

### Added
- `log.txt` now shows how long each loading screen took (`thread ... finished after ...`),
  how much new code the main thread had to translate (`JIT:`), the JIT cache, the memory in
  use, the texture formats the game uses and any shader the graphics driver rejects.

## [0.2.6]

### Fixed
- **Short stutters while the counter shows 30 FPS.** Three causes, all on the game's main thread:
  - The game reads its data file (the OBB) in thousands of small pieces, and each one was a
    separate request to the SD card. The OBB is now read through a 128 MiB memory cache in
    128 KiB blocks, with a background thread reading ahead of the game when it loads something
    large. In a desktop test run (start-up and a race), the game's threads went from over 12,000
    small reads from the card to about 150 block reads; the rest was read ahead in the background.
  - Every line written to `log.txt` went to the SD card at once, from the thread that wrote it.
    The log is now written in the background, at least once a second.
  - The `perf:` line in `log.txt` now counts these stutters ("hitches": frames that take 1.5x
    longer than they should) and shows the OBB cache and the sound.
- **Sound breaking up.** The sound is mixed by the game's own code (FMOD), and that mixing shared
  a CPU core with the graphics thread, which had priority: when graphics were busy the sound
  had to wait and broke up. It now runs on another core, before the game's other threads.
- **Crackling at loud moments.** The game mixes so loud that engines, crashes and music go past
  the loudest sample the sound output can play (up to 1.8 times in a test race) and are cut off.
  The new **sound volume** setting (debug menu, default **70%**) lowers the mix before that
  happens. Turn the console's volume up instead.

### Changed
- Cleaner sound: converted from the game's 24 kHz to the Switch's 48 kHz with a proper filter
  instead of straight-line interpolation, and about half the delay (171 ms instead of 341 ms).
  If the sound ever drops out, the port keeps a little more sound queued from then on.

## [0.2.5]

### Added
- **Easy install, no PC needed.** Copy your APK and OBB (or one `.xapk` file) into the game folder
  and start the port. At the first start it takes the libraries and assets out of the APK by
  itself, with a progress screen, then starts the game.
- Usual copying mistakes are fixed automatically: libraries left in `lib/armeabi-v7a/` or loose in
  `game/`, the assets folder in the wrong place, the OBB in a subfolder or renamed.
- A check for APKs that only have the 64-bit build, with a clear message.

### Changed
- Clearer messages when a game file is missing: they say to put the APK into the game folder.
- A new icon in the Homebrew Menu.

## 0.2.0

### Changed
- **New name: NFS Most Wanted 2012**, in `switch/NFSMostWanted2012/`, so it isn't confused with the
  port of Most Wanted (2005). Game files and progress are moved from the old
  `switch/NFSMostWanted/` folder automatically, and the old version is removed.
- `save/` is split in two: `save/progress/` holds your career (the game's one save file) and
  `save/settings/` the game's own settings. Saves of 0.1.0 are moved there automatically.
- The CPU and memory information the game reads is built into the `.nro` (no more
  `save/system/` folder).
- Fewer text files: `README.txt` (with the changelog) and `LICENSES.txt`. Old text files are
  removed from the folder at the first start.
- The source code ships in `source/`, inside the port's folder.
- The `.nro` file name carries its version, and `log.txt` starts with it. Older `.nro` files of
  the port in the same folder are removed at start-up (never newer ones).

## 0.1.0

First release.

- The Android game 1.3.128 (armeabi-v7a) runs on the Switch, fully offline, at 720p handheld and
  1080p docked, with fixes for two crashes in the game's own code.
- Controller support everywhere, in the game's own style, plus optional gyro steering; the touch
  screen keeps working.
- Debug menu (ZL + ZR + Minus) with performance settings and a frame-rate counter.
- Performance work: graphics calls on their own CPU core with redundant ones dropped, faster memory
  access and atomic operations, native reading of the game data, Medium detail and stock clocks by
  default.
- One tidy folder (`game/` and `save/`), set up by `prepare_sd.py`, which can also give the port
  the game's own icon.

[0.3.0]: ../../releases/tag/v0.3.0
[0.2.8]: ../../releases/tag/v0.2.8
[0.2.7]: ../../releases/tag/v0.2.7
[0.2.6]: ../../releases/tag/v0.2.6
[0.2.5]: ../../releases/tag/v0.2.5
