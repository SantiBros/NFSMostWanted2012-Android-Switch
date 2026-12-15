<div align="center">

[![English](https://img.shields.io/badge/lang-English-e11d2e?style=for-the-badge)](README.md)
[![Español](https://img.shields.io/badge/idioma-Espa%C3%B1ol-2b2f38?style=for-the-badge)](README.es.md)

<img src="docs/images/banner.jpg" alt="NFS Most Wanted 2012 (Android version) for Nintendo Switch, an unofficial homebrew port" width="100%">

# NFS Most Wanted 2012 (Android) for Nintendo Switch

**An unofficial homebrew port of the Android version of *Need for Speed™ Most Wanted* (2012, version 1.3.128) to the Nintendo Switch.**<br>
The original Android game, loaded by a native Switch program. Bring your own copy, drop it into one
folder, and race through Fairhaven, handheld or docked.

[![Latest release](https://img.shields.io/github/v/release/SantiBros/NFSMostWanted2012-Android-Switch?include_prereleases&style=for-the-badge&label=download&color=e11d2e&logo=github&logoColor=white)](../../releases)
[![Downloads](https://img.shields.io/github/downloads/SantiBros/NFSMostWanted2012-Android-Switch/total?style=for-the-badge&color=2b2f38)](../../releases)
![Nintendo Switch homebrew](https://img.shields.io/badge/Nintendo%20Switch-homebrew-2b2f38?style=for-the-badge)
![Android version 1.3.128](https://img.shields.io/badge/Android%20version-1.3.128-2b2f38?style=for-the-badge)
![Atmosphère](https://img.shields.io/badge/CFW-Atmosph%C3%A8re-2b2f38?style=for-the-badge)
[![License: MIT](https://img.shields.io/badge/license-MIT-2b2f38?style=for-the-badge)](LICENSE)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-support%20the%20port-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/S4I32A0WMU)

[Install](#how-to-install) · [Controls](#controls) · [FAQ](#faq) · [Troubleshooting](docs/INSTALL.md#troubleshooting) · [Changelog](CHANGELOG.md) · [How it works](docs/TECHNICAL.md)

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/S4I32A0WMU)

<img src="docs/images/thanks-2000.jpg" width="100%" alt="Community milestone: 2,000+ downloads and counting. Thank you! To everyone who played the port, tested it on their console, reported a bug with their log.txt or shared it: this milestone is yours.">

**Thank you, racers! 🏁**<br>
The port has now been downloaded **more than 2,000 times**, twice the 1,000 we celebrated only a few
releases ago. Every log, every test on another console, every photo of a bug and every share made
the next version better, and 0.4.0 is built on them.

If you're enjoying the port, a ⭐ on this repository helps more players find it. And if something
breaks, open an [issue](../../issues) with your logs (`logs/log.txt`): that's where the next fix begins.<br>
**See you on the streets of Fairhaven!**

</div>

> [!IMPORTANT]
> **No game files are included, not in this repository and not in the releases.** You need your
> own copy of the Android game: the APK and the OBB of version 1.3.128 (or one `.xapk` file with
> both). Please don't ask for them in issues, and never upload them anywhere.
>
> This port runs the **Android** version only. Files from the PC, PlayStation 3, Xbox 360, PS Vita,
> Wii U or iOS versions of Most Wanted (2012) don't work.

> [!TIP]
> **New in 0.4.0**
> - **Achievements**: 37 of the port's own, each with its own icon, in **Options → ACHIEVEMENTS**,
>   with progress bars and a notice when one unlocks.
> - **Save states**: in a race, **pause → SAVE STATES**. Six slots with a picture: save the race at
>   any moment and load it again. Your career save is never touched.
> - **Your own songs**: MP3 or FLAC files in a `music` folder play in the races with the game's
>   songs (or instead of them), and show in the pause menu's song box.
> - **Docked map fix, for real**: the actual cause of the map that stopped loading after a few
>   events docked ([#1](../../issues/1)) was found and fixed.
> - **deko3d**: the game is drawn with the Switch's own graphics API instead of Mesa's OpenGL driver,
>   for less CPU work on every frame. OpenGL stays as the automatic backup (and **ZL** held at start
>   chooses it for one start).
> - **CPU clock Auto**: the console's own 1020 MHz while that holds 30 FPS, a step higher only while
>   the game needs it, so no more fixed overclock just in case.
> - **GAME SETTINGS**, a settings menu in the game's own style: **Options → GAME SETTINGS**, or **X**
>   on the game's SETTINGS page (also from the pause menu, in a race). Four categories, switched with
>   **L / R**: GRAPHICS, PERFORMANCE, CONTROLS & SOUND and UPDATES. No more debug menu for them.
> - **Updates inside the game**: GAME SETTINGS → **UPDATES**. It finds the newest release here on
>   GitHub, shows what's new, downloads it with its progress, checks it and installs it. Your saves
>   and settings stay; if anything goes wrong, nothing is changed.
> - **A tidier folder**, like the Spider-Man 2 and Pepperland ports: one `NFSMostWanted2012.nro` for
>   every version (forwarders keep working after updates), everything to back up in `save/`, the
>   logs in `logs/`. The first start tidies your folder by itself.
>
> 0.3.2 brought vibration, all 11 languages and your game's icon. All the details are in the
> [changelog](CHANGELOG.md).

## Screenshots

<p align="center">
  <img src="docs/images/race.gif" alt="A few seconds of a race: overtaking on the way to first place" width="720">
</p>
<p align="center"><sub>A few seconds of a race, recorded frame by frame on the port's PC test build at the
Switch's handheld resolution. It shows how the game looks, not the console's frame rate.</sub></p>

<table>
  <tr>
    <td width="50%"><img src="docs/images/screenshots/race-intro.jpg" alt="Race intro cinematic"></td>
    <td width="50%"><img src="docs/images/screenshots/race-city.jpg" alt="Racing through the city, with the game's steering tutorial naming the Switch"></td>
  </tr>
  <tr>
    <td align="center"><sub>The race intro, rendered in real time</sub></td>
    <td align="center"><sub>Racing through Fairhaven with the controller</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/race-docked-1080p.jpg" alt="A race at 1920x1080, docked"></td>
    <td><img src="docs/images/screenshots/map.jpg" alt="The map with the controller highlight on an event and + for EasyDrive"></td>
  </tr>
  <tr>
    <td align="center"><sub>Docked: the race at 1920×1080</sub></td>
    <td align="center"><sub>The map: every menu works with the D-pad, and + starts the next event</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/garage.jpg" alt="The garage"></td>
    <td><img src="docs/images/screenshots/showroom.jpg" alt="A car in the 3D showroom"></td>
  </tr>
  <tr>
    <td align="center"><sub>The garage, with on-screen button hints</sub></td>
    <td align="center"><sub>The 3D car showroom</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/pause-menu.jpg" alt="The pause menu during a race"></td>
    <td><img src="docs/images/screenshots/phone-effects.jpg" alt="A race at detail level Medium with the phone effects: haze over the city, a wet, shiny road"></td>
  </tr>
  <tr>
    <td align="center"><sub>The pause menu, mid-race (SAVE STATES is new in 0.4.0)</sub></td>
    <td align="center"><sub>New in 0.3.1: the effects of high-end phones (haze, wet road) at the recommended detail level</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/achievements.jpg" alt="The Achievements page: unlocked and locked achievements with their icons and progress"></td>
    <td><img src="docs/images/screenshots/save-states.jpg" alt="The Save States page: six slots, one with a picture of the race"></td>
  </tr>
  <tr>
    <td align="center"><sub>New in 0.4.0: achievements (Options → ACHIEVEMENTS)</sub></td>
    <td align="center"><sub>New in 0.4.0: save states (pause → SAVE STATES)</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/game-settings.jpg" alt="GAME SETTINGS, GRAPHICS page: detail level, phone effects, 3D resolution, anti-aliasing, anisotropic filtering"></td>
    <td><img src="docs/images/screenshots/debug-menu-info.jpg" alt="The port's debug menu, INFORMATION page"></td>
  </tr>
  <tr>
    <td align="center"><sub>New in 0.4.0: GAME SETTINGS (Options → GAME SETTINGS), GRAPHICS page</sub></td>
    <td align="center"><sub>The debug menu (ZL + ZR + Minus), INFORMATION page: frame rate, clocks, temperatures, battery, loading times (some only on the console)</sub></td>
  </tr>
</table>

<sub>Captured with the port's PC test build, which runs the same game code at the Switch's
resolutions (1280×720 handheld, 1920×1080 docked). The panel in the race shots is the game's own
tutorial for controller steering. More pictures: the [controls pages](#controls).</sub>

## Features

- **The real Android game, with no phone or Android system underneath.** The port loads the game's
  own libraries, and everything the game asks Android for (files, graphics, sound, controls) is
  answered by the port's own Switch code. One part does work like an emulator: the game's 32-bit
  ARM code goes through a CPU recompiler ([Dynarmic](https://github.com/azahar-emu/dynarmic)), because
  Switch homebrew can only run 64-bit code ([why](#faq)).
- **720p in handheld mode, 1080p docked, and you can dock or undock while you play.**
- **Drawn with deko3d**, the Switch's own graphics API: the game's OpenGL ES calls go to the GPU
  without Mesa's driver in between, for less CPU work per frame. Its shaders are compiled on the
  console once and kept. OpenGL is the automatic backup if deko3d ever fails on a console.
- **CPU clock Auto.** The port finds the lowest CPU clock that holds 30 FPS while you play: the
  console's own 1020 MHz when that is enough, one step higher only while the game needs it.
- **Updates from inside the game**, from this repository's releases, with the new version's notes,
  a progress bar and checks of the downloaded file; your progress and settings are never touched.
- **The effects of high-end phones, at the cost of a mid-range one.** The game gives fast phones
  haze in the distance, wet and shiny roads, reflections on the cars, smoke and the engine's echo in
  tunnels; the port turns them on at its recommended detail level, without the extra objects that
  make the game's High level slow. Plus optional **anti-aliasing** and **anisotropic filtering**, which no
  phone had in this game.
- **Switch buttons in the game.** The controls pages and tutorials name the Switch's buttons instead
  of the MOGA gamepad the game was made for, in all 11 languages. The controls pages show the
  port's own drawings with the Switch's button layout: a handheld console in handheld mode, a
  gamepad when docked.
- **Full controller support.** Drive with the sticks and buttons, and play every menu with a
  highlight you move with the D-pad, drawn in the game's own style. The touch screen still works.
- **Optional gyro steering.** Tilt the console or the controller like a steering wheel.
- **Vibration.** A thump for every crash, stronger for a hard one, and a buzz while you use nitro.
- **Achievements.** 37 achievements made for the port, with their own pixel-art icons, in the
  game's own Options menu: gold medals, the Most Wanted list, drifts and jumps, takedowns, cars,
  and more. Progress already in your save counts.
- **Save states.** Pause a race, save it in one of six slots (with a picture), and load it again
  whenever you like, even after closing the game. They never touch your career save.
- **Your own songs.** Drop MP3 or FLAC files into the `music` folder: they join the race playlist
  with their artist and title. Broken or unsupported files are skipped, never a crash.
- **Every language readable.** Russian, Japanese, Korean and Chinese use the Switch's own fonts
  for the letters the game's font lacks.
- **Your game's icon on your copy.** At the first start the port takes the icon from your APK and
  puts it, with the title "NFS Most Wanted 2012", on the `.nro` (and on a forwarder made after that).
  The released `.nro` has the port's own icon: no EA artwork is shipped.
- **Easy install, no PC needed.** Copy your APK and OBB (or a single `.xapk`) into one folder: the
  port sets itself up at the first start, with a progress screen.
- **Forgiving.** Libraries left in `lib/armeabi-v7a/`, an assets folder in the wrong place or a
  renamed OBB are moved where they belong automatically.
- **Faster with every start.** The port remembers which parts of the game's code it has translated
  (the JIT cache, kept across updates) and translates them ahead of time from then on: shorter
  loading screens and fewer stutters. While the game loads, the CPU runs at 1785 MHz, as official
  Switch games do.
- **Fully offline.** Every online service of the game is blocked; career, races, cars and saves work
  offline. The port itself goes online only when you ask it to check for an update.
- **Your career in one file** (`save/progress/nfstr_save.sb`), and everything worth backing up in
  `save/`: kept across updates.
- **GAME SETTINGS**, in the game's own menus (Options → GAME SETTINGS, or X on the game's SETTINGS
  page, also in the pause menu), four categories switched with L / R: graphics (detail level, phone
  effects, 3D resolution, anti-aliasing, anisotropic filtering), performance (frame-rate limit,
  VSync, CPU / GPU / memory clocks, the loading boost, a frame-rate counter), controls & sound (tilt
  steering, vibration, volume, your songs, achievement notices) and updates. Changes are saved at
  once and most apply while you play.
- **Debug menu** (ZL + ZR + Minus) for the technical side: the graphics API, GL on its own core,
  direct memory access, and live information (clocks, temperatures, battery, loading times).
- **Three crashes of the original game fixed** in the loader.

## What you need

| | What |
|---|---|
| **Console** | A Nintendo Switch, Switch OLED or Switch Lite running [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) with the Homebrew Menu. Use emuMMC and keep a backup of your SD card. |
| **Game** | Your own *Need for Speed Most Wanted* for Android, version **1.3.128**: the APK with the 32-bit build (`lib/armeabi-v7a`) and the OBB `main.1003128.com.ea.games.nfs13_row.obb` (about 650 MB). One `.xapk` file with both works too. |
| **SD card** | About 1 GB free. |
| **PC** | Not needed. |

## How to install

> [!TIP]
> **New to Switch homebrew?** First set up your console with custom firmware (Atmosphère) and the
> Homebrew Menu: the community guide [switch.hacks.guide](https://switch.hacks.guide/) explains it
> step by step. Unsure what APK, OBB or emuMMC mean? See the [glossary](docs/INSTALL.md#glossary).

<img src="docs/images/install-steps.png" alt="Install in 4 steps: download the zip, copy the switch folder to the SD card, add your APK and OBB to the game folder, start with R + any game" width="100%">

1. **Download.** On the [Releases](../../releases) page, under **Assets**, download
   `NFSMostWanted2012-0.4.0.zip` (not the `.nro` or `-symbols.elf` files, and not "Source code",
   which is only for developers) and unzip it on your computer.
2. **Copy to the SD card.** Copy the `switch` folder from the zip to the root of your SD card.
3. **Add your game.** Copy your APK and your OBB into `switch/NFSMostWanted2012/game/`. Don't unzip or
   rename them. If your copy is a single `.xapk` file, copy just that. Don't have them as files yet?
   Here's [how to get them from your own phone](docs/INSTALL.md#getting-the-files-from-your-own-phone).
4. **Play.** Hold **R** while you launch any game to open the Homebrew Menu, then choose
   **NFS Most Wanted 2012 Loader**. The first start sets the game up from your APK (a few seconds, or
   about a minute for an `.xapk`). Press **A** and you're racing.

> [!WARNING]
> Always open the Homebrew Menu with **R + a game** (title takeover). From the Album, homebrew only
> gets about 440 MB of memory, which is not enough for the game.

<details>
<summary><b>What the folder looks like after the first start</b></summary>

```
sd:/switch/NFSMostWanted2012/
├── NFSMostWanted2012.nro         the port (the same name for every version)
├── README.txt                    the player's guide
├── LICENSES.txt                  open-source components and their licenses
├── game/                         YOUR game files (never share them)
│   ├── main.1003128.com.ea.games.nfs13_row.obb   the OBB, unchanged
│   ├── <your APK>.apk            can be deleted after the first start
│   ├── lib/                      the game's 5 libraries, taken out of the APK
│   └── assets/                   the APK's assets, taken out of the APK
├── save/                         YOUR progress: back this folder up
│   ├── progress/                 your career: money, reputation, cars, events
│   ├── settings/                 the game's own settings (language, ...)
│   ├── states/                   your save states
│   └── achievements.txt          your achievements
├── music/                        YOUR songs for the races (MP3, FLAC), if you add any
├── cache/                        translated code and compiled shaders: faster starts (safe to delete)
├── logs/                         log.txt and the two starts before it: attach them to bug reports
└── settings.ini                  the port's settings (also changed in GAME SETTINGS)
```

</details>

The [full install guide](docs/INSTALL.md) covers updating, backups, the optional PC script, and
[troubleshooting](docs/INSTALL.md#troubleshooting).

### Updating

**From 0.4.0 on, inside the game:** open **Options → GAME SETTINGS**, go to **UPDATES** with
**L / R**, and press **A** on *Check for updates*. When a newer version is out it shows what's new;
**A** downloads and installs it (with a progress bar, and checks that the file is the release's own),
and **A** again restarts the port with it. Only the `.nro` is replaced, the old one is kept as
`NFSMostWanted2012.nro.old`, and your saves and settings stay. The console needs to be online.

**By hand** (and to get 0.4.0 itself, as 0.3.2 and earlier have no updater): copy the `switch` folder
of the new release over the old one. `game/`, `save/` and your settings are kept. The first start of
0.4.0 tidies an older folder by itself (it moves the log into `logs/`, and removes the old versioned
`.nro` and the `source/` copy). A forwarder made for 0.3.2 or earlier has to be made once more; from
0.4.0 on the `.nro` keeps its name, so forwarders keep working after updates.

## Controls

**Driving**: the port hands the game a MOGA Pro gamepad, which it supports natively. Since 0.3.0 the
game's controls pages and tutorials show the Switch's buttons (+ and − instead of Start and Select).

In the game, the pause menu's **CONTROLS** shows them, with a picture that matches how you play: a
handheld console in handheld mode, a controller when docked (it changes when you dock or undock).

<table>
  <tr>
    <td width="50%"><img src="docs/images/screenshots/controls-handheld-game.jpg" alt="Game controls page in handheld mode, with a drawing of a handheld console"></td>
    <td width="50%"><img src="docs/images/screenshots/controls-docked-game.jpg" alt="Game controls page when docked, with a drawing of a controller"></td>
  </tr>
  <tr>
    <td align="center"><sub>Game controls, handheld mode</sub></td>
    <td align="center"><sub>Game controls, docked</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screenshots/controls-handheld-menu.jpg" alt="Menu controls page in handheld mode"></td>
    <td><img src="docs/images/screenshots/controls-docked-menu.jpg" alt="Menu controls page when docked"></td>
  </tr>
  <tr>
    <td align="center"><sub>Menu controls, handheld mode</sub></td>
    <td align="center"><sub>Menu controls, docked</sub></td>
  </tr>
</table>

<sub>The pictures are the port's own drawings, with the Switch's button layout: similar to a Switch,
but not the same, on purpose ([why](#faq)).</sub>

| Switch | Game |
|---|---|
| Left stick | Steer |
| A | Drift |
| L, or right stick down | Brake / reverse |
| R, or right stick up | Nitro |
| + | Pause |

**Menus**

| Switch | Game |
|---|---|
| D-pad / left stick | Move the highlight (at the edge of a list: scroll) |
| A | Press the highlighted button |
| B | Back |
| L / R, then A | Pick a page in the bottom menu bar |
| Right stick | Drag like a finger: scroll lists, pan the map |
| + | EasyDrive (start the next event) on the map |
| Touch screen | Works as on a phone |

**Gyro steering**: in the game, *Options > Controls > TILT TO STEER*. Hold the console level to drive
straight; about 30° of tilt is full lock. All buttons keep working.<br>
**GAME SETTINGS**: *Options > GAME SETTINGS*, or **X** on the game's SETTINGS page (in a race: pause >
SETTINGS > **X**); **L / R** switch its categories. Changes are saved at once in `settings.ini`.<br>
**Debug menu** (technical settings and live information): hold **ZL + ZR** and press **Minus**.

## Status

> [!NOTE]
> **Experimental.** The whole game runs on the Switch, but this is an early release. Back up your
> SD card and use emuMMC.

| Part | State |
|---|---|
| Career, races, garage and cars | ✅ Works |
| Every menu with the controller, touch screen | ✅ Works |
| Music and sound effects | ✅ Works |
| Saves (kept across updates) | ✅ Works |
| 720p handheld / 1080p docked | ✅ Works |
| Docking and undocking while you play | 🧪 New in 0.3.0: the resolution follows at once. Feedback welcome |
| Frame rate | ⚠️ Still being tuned on real hardware: the game targets 30 fps, and busy races can drop below that at stock clocks. 0.4.0's deko3d takes the graphics driver's work off the CPU, and the CPU clock Auto raises the clock only while the game needs it. 0.2.6 and 0.2.7 remove the main causes of short stutters found so far. |
| Loading | ✅ Faster since 0.2.7, most of all from the second start on (the JIT cache). 🧪 0.3.1 adds the CPU boost while loading: not yet measured on a console |
| Phone effects, anti-aliasing, anisotropic filtering | 🧪 New in 0.3.1: working on the PC test build, not yet tried on a console |
| Vibration | 🧪 New in 0.3.2: crashes checked on the PC test build; how it feels on each controller still to be confirmed |
| All 11 languages (Russian, Japanese, Korean, Chinese included) | ✅ Readable since 0.3.2, confirmed on a Switch Lite |
| The game's icon and title on your copy | ✅ New in 0.3.2, confirmed on a Switch Lite |
| Docked play over many events | 🧪 0.4.0 fixes the actual cause of the map that stopped loading after a few events ([#1](../../issues/1)), measured on the PC by replaying a docked session through the Switch's own memory allocator: to be confirmed on a docked console |
| Achievements | 🧪 New in 0.4.0: working on the PC test build |
| Save states | 🧪 New in 0.4.0: working on the PC test build, also after closing and reopening the game |
| Your own songs (MP3, FLAC) | 🧪 New in 0.4.0: working on the PC test build |
| deko3d graphics | 🧪 New in 0.4.0: every game shader the PC test build met compiles for deko3d, but deko3d itself only runs on a console and is not yet confirmed on one. If it fails, the port goes back to OpenGL by itself (or hold **ZL** at start) |
| Updates inside the game | 🧪 New in 0.4.0: tested end to end on the PC against a local server (check, download, SHA-256, install, restart; a wrong file changes nothing). The Switch's network part is the Spider-Man 2 port's |
| CPU clock Auto | 🧪 New in 0.4.0: checked with simulated scenes on the PC; the clocks it settles on are to be confirmed on a console (each change is in the log) |
| GAME SETTINGS menu | 🧪 New in 0.4.0: every setting checked on the PC test build (from Options, and from the pause menu in a race); the Switch's clocks only change on a console |
| Gyro steering, custom clocks | 🧪 New, not yet confirmed on many consoles: feedback welcome |
| Online features (Autolog, leaderboards, EA account, store) | ❌ Not available: the port is offline by design |

**Known issues**
- The very first test build froze a console once (the cause is not known; later builds have not
  done it in testing so far).

See the [changelog](CHANGELOG.md) for what changed in each version.

## Help wanted: testers

The port is tested on a PC build that runs the same game code, and on a few consoles. Reports from
more consoles help the most, in English or Spanish, with the logs from the port's `logs/` folder:

| What | How to help |
|---|---|
| 🔌 **Docking while playing** (new in 0.3.0) | On a Switch or Switch OLED, put the console in the dock and take it out during a race and in the menus. Does the picture stay right? |
| ⏱️ **Loading times** (new in 0.3.1) | The CPU now runs at 1785 MHz while the game loads. `logs/log.txt` has a `loading screen: ... s` line for each loading screen: how long are yours? |
| ✨ **Anti-aliasing and phone effects** (new in 0.3.1) | Turn on anti-aliasing (GAME SETTINGS → GRAPHICS) and race a little, handheld and docked if you can: does the frame rate stay at 30? |
| 🗺️ **Docked, several events** (fixed in 0.4.0) | Docked, play four or five events in a row and go back to the map between them: does the map still load? Each `perf:` line in `logs/log.txt` now shows the port's own memory (`host heap ...`). |
| 💾 **Save states** (new in 0.4.0) | In a race, save in a slot, drive on, then load it: is everything where it was? Does it still load after closing and reopening the game? |
| 🎵 **Your own songs** (new in 0.4.0) | Put a few MP3 or FLAC files in the `music` folder: do they play in races, with the right artist and title? |
| 🏆 **Achievements** (new in 0.4.0) | Play a few events and open Options → ACHIEVEMENTS: do the ones you earned unlock? |
| 📳 **Vibration** (new in 0.3.2) | Crash into a wall, then use nitro: does the controller rumble, and does it feel right (handheld, Joy-Con, Pro Controller)? |
| 🎨 **deko3d** (new in 0.4.0) | Does the game look right and run on deko3d (debug menu → INFORMATION → Graphics)? If a start fails, the next uses OpenGL by itself: please send `logs/previous-log.txt` from the start that failed. |
| ⬆️ **Updates** (new in 0.4.0) | When a newer version is out: does GAME SETTINGS → UPDATES find it, download it and restart with it? |
| ⚙️ **GAME SETTINGS** (new in 0.4.0) | Open it from Options and from the pause menu (SETTINGS, then X): does every setting change what it says, and stay after a restart? |
| 🏎️ **Frame rate** | Turn on the frame-rate counter (GAME SETTINGS → PERFORMANCE) and play a few races with the CPU clock on Auto. The `perf:` lines in `logs/log.txt` say what holds the frame rate back, and the `CPU clock auto` lines which clock it needed. |
| 🪟 **Reflections** | If the building windows look wrong on your console, a photo helps. |
| 🌍 **Languages** | If a text still says MOGA, or + / − look wrong in your language, a screenshot helps. |

Open an [issue](../../issues/new/choose): the form asks for everything needed.

## FAQ

<details>
<summary><b>Is this an emulator?</b></summary>

**For the CPU, yes; for everything else, no.**

The game is a 32-bit ARM program (`armeabi-v7a`). The Switch's processor can run 32-bit ARM code,
but only in a program that is 32-bit from start to end, and Switch homebrew is 64-bit only: the
Homebrew Menu, libnx and the Mesa graphics driver the port is built on don't exist in 32-bit. So
the port runs the game's code through [Dynarmic](https://github.com/azahar-emu/dynarmic), the CPU
recompiler from 3DS emulators. Each piece of the game's code is translated into the Switch's
64-bit ARM code once, the first time it runs, and the Switch then runs that translation directly.
That is the same technique an emulator uses for its CPU, and it is the one part of the port that
works like one. The JIT cache remembers what was translated, so later starts do it ahead of time.

Nothing else is emulated. There is no phone and no Android system underneath, and no emulated GPU:
the port loads the game's libraries itself, and what the game asks Android for (files, OpenGL ES,
sound, input, its Java side) is answered by the port's own Switch code. The game's graphics calls
go straight to the Switch's GPU driver. See [How it works](docs/TECHNICAL.md).
</details>

<details>
<summary><b>Is this the Need for Speed: Most Wanted (2005) port?</b></summary>

No. That's a different game and a different project:
[nfsmw-nx](https://github.com/StevensND/nfsmw-nx). This one is the 2012 game (its Android version).
Both can be installed side by side.
</details>

<details>
<summary><b>Does it work with the PC, PS3, Xbox 360 or Wii U version of Most Wanted (2012)?</b></summary>

No. Those are different programs: Criterion's version for PC, PlayStation 3, Xbox 360 and PS Vita,
and *Most Wanted U* for the Wii U. This port runs the **Android** version, the mobile game made by
Firemonkeys, and only works with its APK and OBB (version 1.3.128).
</details>

<details>
<summary><b>Where do I get the game files?</b></summary>

From your own copy of the game. This project can't help with that, and issues asking for game
files will be closed.
</details>

<details>
<summary><b>Which version of the game works?</b></summary>

Version **1.3.128** (package `com.ea.games.nfs13_row`), with the 32-bit libraries
(`lib/armeabi-v7a`) in the APK. APKs that only have the 64-bit build (`arm64-v8a`) don't work: the
port tells you so at the first start.
</details>

<details>
<summary><b>Does the port go online? Can I get banned?</b></summary>

The port never connects to the internet: every online function of the game is blocked, and it
doesn't even start the console's network service. Running any homebrew needs custom firmware,
which is against Nintendo's terms and can get a console banned from Nintendo's online services.
Running homebrew on an emuMMC and keeping your SD card backed up is the usual advice.
</details>

<details>
<summary><b>Where is my save, and how do I back it up?</b></summary>

Your whole career (money, reputation and Most Wanted rank, cars, events) is one file:
`switch/NFSMostWanted2012/save/progress/nfstr_save.sb`. Copy it somewhere safe from time to time.
</details>

<details>
<summary><b>Why do the controller pictures look similar to a Switch, but not the same?</b></summary>

Because the shape and look of the Switch and its controllers are Nintendo's own design, and this
project doesn't copy Nintendo's (or EA's) artwork. The port only ships what it made itself, and
drawings that copied the console would put the project at risk.

So the pictures on the controls pages are original drawings in the game's style. What matters
for playing is the same as on your Switch: every button is where it is on the console (X on top,
Y left, A right, B bottom, − and + at the top, L and R on the shoulders), and the game's lines
point at the right one. The picture also follows how you play: a handheld console in handheld
mode, a controller when docked.
</details>

<details>
<summary><b>Can the Homebrew Menu show the game's real icon?</b></summary>

Yes, on your own copy, automatically since 0.3.2: at the first start the port takes the icon out of
your APK and puts it, with the title "NFS Most Wanted 2012", on the `.nro`. If you use a forwarder,
make it after that first start, and again after each update (each version has its own `.nro`). The
released `.nro` never contains EA's artwork. The optional `prepare_sd.py` script does the same on a
PC with `--nro` (see the [install guide](docs/INSTALL.md#optional-the-pc-script)).
</details>

<details>
<summary><b>Can I add my own music?</b></summary>

Yes, since 0.4.0. Make a folder named `music` in the port's folder (`switch/NFSMostWanted2012/music/`)
and copy MP3 or FLAC files into it; subfolders are fine. At the next start they join the races'
playlist and show in the pause menu's song box with their artist and title, taken from the file's
tags or from a name like `Artist - Title.mp3`. In GAME SETTINGS (Options → GAME SETTINGS), CONTROLS &
SOUND, *Your songs* chooses whether they play **with the game's** songs (the default), **instead of
them**, or not at all. Files that aren't really MP3 or FLAC, or that are damaged or cut short, are
skipped, and the log says why. Only use music you have the right to use.
</details>

<details>
<summary><b>How do save states work? Do they replace my save?</b></summary>

No: they never touch your career save. In a race, pause and choose **SAVE STATES**: **X** saves the
race as it is in the selected slot (with a picture), **A** loads it, **Y** deletes it (press twice).
A state brings back the racers' cars, your nitro and the race clock, and loads only in the event it
was saved in. The six slots are files in `states/`, kept when you close the game or update the port.
</details>

<details>
<summary><b>The game runs slowly. What can I do?</b></summary>

Open GAME SETTINGS (Options → GAME SETTINGS), PERFORMANCE, and turn on the frame-rate counter.
Raising the CPU clock helps the most; the log also says every 10 seconds what is holding the frame rate back. Sharing
those `perf:` lines in an issue helps tune the port.
</details>

<details>
<summary><b>The sound crackles. What can I do?</b></summary>

The game mixes its sound so loud that loud moments are cut off, which sounds like crackling. Since
0.2.6 the port lowers the mix to 70% by default; you can change it under *Sound volume* in GAME
SETTINGS, CONTROLS & SOUND. Turn the console's volume up instead. If the sound breaks up or stops for
a moment, please report it with the logs (`logs/log.txt`): it counts those "dropouts".
</details>

<details>
<summary><b>The game closes right after it starts. What can I do?</b></summary>

First update to 0.2.8 or later: it fixes a crash at start-up that happened on some consoles. If
it still closes, look at the end of `logs/log.txt` in the port's folder. Since 0.2.8 it says what happened: a `CRASH`
section when the port crashed, or a line marked `E/` when something is wrong with your files. If
the port says *"A game file is damaged"*, it has already deleted that file: put your APK back into
`game/` and start again, and it takes a fresh copy out of it. Also make sure you start the
Homebrew Menu with **R + a game**. If it still closes, please open an issue with the logs (`logs/log.txt`) (and,
if there is one, the newest file in `sd:/atmosphere/crash_reports/`).
</details>

<details>
<summary><b>How do I report a bug?</b></summary>

Open an [issue](../../issues/new/choose) and attach `logs/log.txt` from the port's folder. It says what
happened at the last start, and it never contains game files.
</details>

## How it works

The Android game is a 32-bit ARM program, and Switch homebrew runs as 64-bit programs only. The
loader:

1. **Recompiles the game's code** with [Dynarmic](https://github.com/azahar-emu/dynarmic), the
   CPU recompiler used by 3DS emulators (the one emulated part of the port), patched to run under
   Horizon's memory rules.
2. **Loads the game's five `.so` libraries itself** and links them to native replacements of
   everything they import: about 330 libc, math and pthread functions, OpenGL ES 2.0 and Android APIs.
3. **Plays the Java side**: a fake JNI with the game's Java classes (activity, run loop, assets,
   MOGA controller, FMOD audio, text rendering) rewritten in C++.
4. **Drives the Android lifecycle** like the real app does, one frame at a time, with the game's GL
   calls on their own CPU core.

More in [docs/TECHNICAL.md](docs/TECHNICAL.md): performance work, the controller menus, the debug
menu and the source layout.

## Building from source

You need [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev`, `switch-mesa`,
`switch-libdrm_nouveau` and `deko3d`, CMake 3.16+ and the Boost headers, and libuam, deko3d's shader
compiler, built once with `tools/build_libuam.sh` (it needs meson, ninja, bison, flex and Python's
mako). Then:

```sh
bash tools/build_libuam.sh
cmake -B build-switch -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-switch -j
```

The result is `build-switch/NFSMostWanted2012.nro`. [docs/BUILDING.md](docs/BUILDING.md) has
the details, the Linux test build used for development, and how a release is made.

## More from SantiBros

Other free homebrew projects for Nintendo Switch by the same author:

- 🕷️ **[Spider-Man 2 (Xbox, 2004)](https://github.com/SantiBros/SpiderMan2-2004-NX)**: swinging through New York, in Original or Remaster mode, with photo mode and achievements
- 🎸 **[Pepperland NX: The Beatles: Rock Band (Xbox 360)](https://github.com/SantiBros/Pepperland-NX)**: guitar and bass on a controller, my first port at 1.0
- 🃏 **[Compendium](https://github.com/SantiBros/Compendium-NX)**: a Persona 5 Royal mod manager that builds the game's CPK on the console, no PC

All of them on [my GitHub profile](https://github.com/SantiBros).

## Support

If you enjoy this port, you can support my work on Ko-fi. It helps me keep updating my ports and make new ones!

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/S4I32A0WMU)

## Credits

Standing on the shoulders of others:

- **Electronic Arts** and **Firemonkeys Studios**, who made the game. Please support the original.
- [**Dynarmic**](https://github.com/azahar-emu/dynarmic) by merryhime and contributors, with
  oaknut, mcl, fmt, robin-map and Boost.
- [**libnx**](https://github.com/switchbrew/libnx) and the switchbrew community,
  [**devkitPro**](https://devkitpro.org) (devkitA64, switch-tools, switch-mesa) and
  [**Atmosphère**](https://github.com/Atmosphere-NX/Atmosphere).
- [**deko3d**](https://github.com/devkitPro/deko3d) by fincs and devkitPro, the Switch's graphics
  API the port draws with since 0.4.0, and **UAM**, fincs's shader compiler for it, as the library
  [**libuam**](https://github.com/averne/libuam) by averne, which compiles the game's shaders on
  the console.
- [**Mesa**](https://mesa3d.org) and **libdrm_nouveau** for OpenGL ES on the Switch's GPU, the
  backup graphics API (UAM is built on Mesa's GLSL compiler and nouveau's code generator too).
- [**zlib**](https://zlib.net) (its `inffast.c`, adapted) for reading the game data natively.
- [**stb**](https://github.com/nothings/stb) by Sean Barrett (font rendering, unpacking the APK, the icon from your APK).
- **Barlow Condensed** by Jeremy Tribby (SIL Open Font License), used in the banner, the icon and
  the milestone banners.
- The deko3d GL layer and the in-game updater are adapted from SantiBros's own
  [Spider-Man 2 (Xbox) port](https://github.com/SantiBros/SpiderMan2-2004-NX), and the updater also
  follows his [Pepperland port](https://github.com/SantiBros/Pepperland-NX) (both MIT, like this
  one).

Full list with licenses: [THIRD_PARTY.md](THIRD_PARTY.md).

## License

The port's own code (`src/`, `tools/`, `res/`, `patches/`) is under the [MIT License](LICENSE).
The bundled third-party code keeps its own licenses ([THIRD_PARTY.md](THIRD_PARTY.md)). The game is
not included and is not covered by this license in any way.

## Disclaimer

This is an unofficial fan project. It is not affiliated with, endorsed or sponsored by Electronic
Arts Inc., Firemonkeys Studios or Nintendo. *Need for Speed* and *Most Wanted* are trademarks of
Electronic Arts Inc.; Nintendo Switch is a trademark of Nintendo. No game code or data is
distributed here: you need your own copy of the game.

Running homebrew requires custom firmware, which is against Nintendo's terms of service and can
get a console banned from online services; that decision is yours. The software is provided as is,
without warranty (see [LICENSE](LICENSE)).

---

<div align="center">

A project by **SantiBros** · If you enjoy it, star the repo ⭐ and share it

</div>
