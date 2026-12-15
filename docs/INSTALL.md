# Installing NFS Most Wanted 2012 on the Switch

[![English](https://img.shields.io/badge/lang-English-e11d2e?style=for-the-badge)](INSTALL.md)
[![Español](https://img.shields.io/badge/idioma-Espa%C3%B1ol-2b2f38?style=for-the-badge)](INSTALL.es.md)

[← Back to the README](../README.md)

> [!TIP]
> **New to Switch homebrew?** You first need a console that runs custom firmware (Atmosphère) with
> the Homebrew Menu. The community guide [switch.hacks.guide](https://switch.hacks.guide/) explains
> how, step by step. The words used on this page are explained in the [glossary](#glossary).

- [What you need](#what-you-need)
- [Your game files](#your-game-files)
  - [Getting the files from your own phone](#getting-the-files-from-your-own-phone)
- [Install](#install)
- [The first start](#the-first-start)
- [Starting the game](#starting-the-game)
- [The port's folder](#the-ports-folder)
- [Updating](#updating)
- [Saves and backups](#saves-and-backups)
- [Optional: the PC script](#optional-the-pc-script)
- [Troubleshooting](#troubleshooting)
- [Reporting a bug](#reporting-a-bug)
- [Glossary](#glossary)

## What you need

- A Nintendo Switch running [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) with the
  Homebrew Menu. Use **emuMMC** and keep a backup of your SD card.
- Your own copy of the Android game, version **1.3.128**.
- About **1 GB** free on the SD card.
- A computer only to copy files to the SD card (or any other way you use to copy files to it).

## Your game files

This project contains **no game files**. You take them from your own copy of *Need for Speed Most
Wanted* for Android, version **1.3.128** (package `com.ea.games.nfs13_row`):

> [!NOTE]
> Only the **Android** version works. The PC, PlayStation 3, Xbox 360, PS Vita, Wii U and iOS
> versions of Most Wanted (2012) are different programs, and their files can't be used.

| File | What it is |
|---|---|
| **APK**, any name ending in `.apk` | The Android app: the game's program code (5 libraries in `lib/armeabi-v7a/`) and small assets. It must contain the **32-bit** build, `lib/armeabi-v7a`; 64-bit-only APKs (`arm64-v8a`) don't work. |
| **OBB**, `main.1003128.com.ea.games.nfs13_row.obb` (about 650 MB) | The game data: cars, tracks, textures, sounds. It's a zip archive the game opens itself, so it must stay **exactly as it is**: don't unzip it. |
| or one **`.xapk`** (or `.apks`) | A bundle with both inside. Copy it as it is: the port reads the APK and the OBB out of it. |

### Getting the files from your own phone

If the game is installed on your Android phone, both files are already there:

- **The OBB**: on the phone's storage, in `Android/obb/com.ea.games.nfs13_row/`, named
  `main.1003128.com.ea.games.nfs13_row.obb`. Connect the phone to a computer with a USB cable, choose
  **File transfer** on the phone, and copy the file from that folder. (Recent Android versions hide
  `Android/obb` from apps on the phone itself, but a computer can usually still see it.)
- **The APK**: Android doesn't show it as a file, but an "APK extractor" app from the Play Store can
  save the APK of an installed app. Pick *Need for Speed Most Wanted* and copy the saved `.apk` to
  your computer. If it saves several files or an `.apks` file instead, copy that: the port reads
  bundles too.
- **Check the version**: in the phone's *Settings → Apps → Need for Speed Most Wanted*, the version
  must be **1.3.128**.

Developers can also use `adb`: `adb shell pm path com.ea.games.nfs13_row` shows where the APK is,
and `adb pull` copies it (and the OBB from `/sdcard/Android/obb/com.ea.games.nfs13_row/`).

## Install

<img src="images/install-steps.png" alt="Install in 4 steps: download the zip, copy the switch folder to the SD card, add your APK and OBB to the game folder, start with R + any game" width="100%">

1. On the [Releases](../../../releases) page, under **Assets**, download
   `NFSMostWanted2012-<version>.zip`. (Not "Source code (zip)": that is only the source code, for
   developers.) Unzip it on your computer.
2. Copy the `switch` folder inside it to the **root** of your SD card. (If your SD card already has
   a `switch` folder, the two merge; nothing else in it is touched.)
3. Copy your APK and your OBB into `switch/NFSMostWanted2012/game/`. Don't unzip or rename them.
   If your copy is a single `.xapk`, copy just that file.
4. Put the SD card back into the Switch and [start the game](#starting-the-game).

## The first start

When the game's libraries, assets or OBB are not in place yet, the port sets them up by itself
before the game starts. A text screen shows what it is doing:

1. **It fixes the usual copying mistakes**: libraries left in `lib/armeabi-v7a/` or loose in
   `game/`, an `assets` folder one level too deep (or its contents loose in `game/`), the OBB in a
   subfolder (an unzipped bundle's `Android/obb/...`) or under another name. Those are just moved
   where they belong.
2. **It takes what is still missing out of your APK**: the 5 libraries and the `assets` folder. From
   an `.xapk` it also copies the OBB out. Every file is checked against the archive's checksum.
3. When it's done, press **A**: the port starts again, straight into the game.

This takes a few seconds for an APK, or about a minute for an `.xapk` (copying the 650 MB OBB). It
happens only once. Afterwards the APK (or `.xapk`) is not needed any more, and you can delete it from
`game/` to free space. Your APK is never changed.

If something can't work, the port says why instead of starting: an APK with only the 64-bit build,
a damaged file, or not enough free space.

## Starting the game

Hold **R** while you launch **any game** on the HOME menu. The Homebrew Menu opens with the full
memory of a game (*title takeover*). Choose **NFS Most Wanted 2012 Loader** (by SantiBros). From
0.3.2 on, after its first start it shows the game's icon and is called **NFS Most Wanted 2012**.

> [!WARNING]
> Don't start it from the Homebrew Menu in the **Album**: there, homebrew only gets about 440 MB of
> memory, which is not enough for the game. The port shows a message if you try.

### A forwarder on the HOME menu

A forwarder is an icon on the HOME menu that starts the `.nro` directly; you make it from the
`.nro` file with a forwarder tool. Make it **after the port has started once**: at its first
start the port puts the game's icon (taken from your APK, it is never shipped with the port) and
the title "NFS Most Wanted 2012" into the `.nro`, and the forwarder copies both from there. A
forwarder made earlier shows the port's plain icon until you make it again.

From 0.4.0 on the `.nro` has one name for every version (`NFSMostWanted2012.nro`), so **a forwarder
keeps working after updates**. A forwarder made for 0.3.2 or earlier (`NFSMostWanted2012-<version>.nro`)
has to be made once more, after 0.4.0 has started once.

The game runs at **1280×720** in handheld mode and **1920×1080** when docked. Since 0.3.0 you can
dock or undock while playing: the port switches to the new resolution right away (with a short
pause). Earlier versions kept the resolution the game started with.

## The port's folder

```
sd:/switch/NFSMostWanted2012/
├── NFSMostWanted2012.nro             the port (one name for every version)
├── README.txt                        the player's guide
├── LICENSES.txt                      open-source components and their licenses
├── game/                             YOUR game files (never share or upload them)
│   ├── main.1003128.com.ea.games.nfs13_row.obb   the OBB, unchanged
│   ├── <your APK>.apk                can be deleted after the first start
│   ├── lib/                          libapp.so, libc++_shared.so, libfmodex.so,
│   │                                 libfmodevent.so, libNimble.so
│   ├── assets/                       the APK's assets
│   └── icon.jpg                      the game's icon from your APK (put on the .nro)
├── save/                             everything to back up
│   ├── progress/                     your career: nfstr_save.sb
│   ├── settings/                     the game's own settings: language, version, agreement
│   ├── states/                       your save states (slot1.state ... slot6.state)
│   └── achievements.txt              your achievements
├── music/                            YOUR songs for the races (MP3, FLAC), if you want them
├── cache/                            translated-code lists and deko3d's compiled shaders (safe to delete)
├── logs/                             log.txt (this start), previous-log.txt, older-log.txt
└── settings.ini                      the port's settings (created at the first start)
```

The folder and the `.nro` can be renamed or moved: the port always uses the folder it was started
from. `save/`, `cache/`, `logs/` and `settings.ini` are made by the port at its first start.

0.4.0 tidied the folder like the Spider-Man 2 and Pepperland ports' (one `.nro` name, everything to
back up in `save/`, the logs in `logs/`). Its first start does it to an older folder by itself: it
moves the log into `logs/`, and removes the old
versioned `.nro`, the `source/` copy of the source code that 0.2.5 to 0.3.2 shipped, and the
`prepare_sd.py` their zip put at the root of the SD card (each only when it is the port's own).

## Your own songs

Make a folder named `music` in the port's folder and put MP3 or FLAC files in it (subfolders are
fine). At the next start they join the game's race playlist: they play in races and show in the
pause menu's song box with their artist and title (from the file's tags, or from a file name like
`Artist - Title.mp3`). In GAME SETTINGS (Options → GAME SETTINGS), CONTROLS & SOUND, *Your songs* picks
**With the game's** (the default), **Only yours** or **Off** (`custom_music` in `settings.ini`). A file that
isn't really MP3 or FLAC, or is damaged or cut short, is left out, and the log says why.

## Achievements and save states

- **Achievements**: Options → **ACHIEVEMENTS** (where MORE GAMES was). L/R switch between all,
  unlocked and locked. A notice shows when one unlocks (*Achievement notices* in GAME SETTINGS,
  CONTROLS & SOUND, turns it off).
- **GAME SETTINGS**: Options → **GAME SETTINGS** (where USAGE SHARING was), or **X** on the game's
  own SETTINGS page (in a race: pause → SETTINGS → **X**). **L / R** switch its categories:
  GRAPHICS, PERFORMANCE, CONTROLS & SOUND and UPDATES. Up/Down picks a setting, Left/Right or **A**
  changes it, **B** goes back. Changes are saved in `settings.ini` at once; NEXT START marks the
  ones that apply when the game starts again. The debug menu (ZL + ZR + −) keeps the technical
  settings (graphics API, GL thread, direct memory) and the live information.
- **Save states**: in a race, pause → **SAVE STATES** (where HELP was; the help pages are still in
  Options). Pick a slot: **X** saves, **A** loads, **Y** deletes (press twice), **B** goes back. A
  state loads only in the event it was saved in. Your career save is never touched.

## Updating

**Inside the game** (0.4.0 and later; the console must be online):

1. Open **Options → GAME SETTINGS** and go to **UPDATES** with **L / R** (or tap the tab).
2. **Check for updates** (A) asks GitHub for the newest release of the port. A newer one shows its
   version, size and what's new.
3. **Download and install** (A) downloads that release's `.nro` with a progress bar and checks it:
   the size and SHA-256 the release gives, and that it is this port's `.nro` of that version. Only
   then does it take the place of the running one, which is kept as `NFSMostWanted2012.nro.old`. If
   anything fails (no internet, GitHub's hourly limit, a full SD card, a file that doesn't check
   out), nothing is changed.
4. **Restart with ...** (A) closes the game and starts the new version. What the game hadn't saved
   yet is lost, as when you quit.

Only the `.nro` is replaced: `game/`, `save/`, `music/`, `cache/`, `logs/` and `settings.ini` stay.
To go back, delete `NFSMostWanted2012.nro` and rename `NFSMostWanted2012.nro.old` to
`NFSMostWanted2012.nro`.

**By hand** (and to get 0.4.0 itself, as 0.3.2 and earlier have no updater):

1. Copy the `switch` folder of the new release onto the SD card, as when installing. `game/`,
   `save/` and `settings.ini` are kept.
2. The new version removes the `.nro` of older versions in its folder the first time it starts
   (never a newer one).
3. If you use a forwarder made for 0.3.2 or earlier, make it again after the new version's first
   start (once: from 0.4.0 on the name stays).

**Coming from 0.1.0 to 0.2.0** (folder `switch/NFSMostWanted/`) or from a test version
(`switch/nfsmw/`): just copy the new `switch` folder and start **NFS Most Wanted 2012 Loader**. The
first time, it moves your game files, progress and settings from the old folder into
`switch/NFSMostWanted2012/` and removes the old version. It only touches the old folder if it really
holds this port's files, and it never overwrites anything.

## Saves and backups

The game keeps your whole career in one file:

```
switch/NFSMostWanted2012/save/progress/nfstr_save.sb
```

Money (SP), reputation and Most Wanted rank, cars and upgrades and the events you've done are all
records inside it. Copy that file to back up your career, and copy it back to restore it. The game's
own settings (language, accepted agreement) are in `save/settings/`. Your achievements are in
`achievements.txt` and your save states in `states/`, beside the `.nro`.

## Optional: the PC script

`tools/prepare_sd.py` (in this repository since 0.4.0, no longer in the release zip; needs Python 3) does the first-start setup on a computer
instead, before the SD card goes into the console. It can also give the port **the game's own
icon** from your APK, so the Homebrew Menu shows the Need for Speed icon (needs
`pip install pillow`). The released `.nro` never contains EA's artwork.

With the SD card as drive `E:` (all on one line):

```
python prepare_sd.py --apk NFS_MW.apk --obb main.1003128.com.ea.games.nfs13_row.obb --nro E:\switch\NFSMostWanted2012\NFSMostWanted2012.nro --out E:\switch\NFSMostWanted2012
```

macOS / Linux: `python3 prepare_sd.py ... --out /Volumes/SD/switch/NFSMostWanted2012`.

The script checks your files and says what it did: `libapp.so sha256 a73dcc17...: 1.3.128
(armeabi-v7a)` means your APK is the tested build.

## Troubleshooting

| Message or problem | What to do |
|---|---|
| **"Game files missing"** | Put your APK (or `.xapk`) into `switch/NFSMostWanted2012/game/` and start again: the port takes what it needs out of it. |
| **"Game data missing"** | The OBB is not in `game/`. Copy `main.1003128.com.ea.games.nfs13_row.obb` there, unchanged (or put your `.xapk` there). |
| **"... is not a valid OBB"** | The OBB must be the original file. Don't unzip, convert or re-zip it. |
| **"Setting up the game did not work"** | The message says why: an APK with only the 64-bit build (use one with `lib/armeabi-v7a`), a damaged file (copy it again), or not enough free space. |
| **"Please start the Homebrew Menu in title-takeover mode"** | Hold **R** while launching a game, then open the port. See [Starting the game](#starting-the-game). |
| **"A game file is damaged"** | One of the game's libraries in `game/lib/` was cut off or damaged (an interrupted copy, or an SD card error). The port has already deleted it: put your APK back into `game/` and start again, and it takes a fresh copy out of it. If this keeps happening, check your SD card on a computer. |
| **The game closes right after it starts** | Update to 0.2.8 or later: it fixes a crash at start-up that happened on some consoles. If it still closes, look at the end of `logs/log.txt`: since 0.2.8 a `CRASH` section, or a line marked `E/`, says what happened. Make sure you started in title-takeover mode (**R + a game**). Then please [report](#reporting-a-bug) it with the log. |
| **After a long session, a car doesn't appear in the garage and then a race stays black** | Update to 0.3.1 or later. Up to 0.3.0 the port ran out of threads after about 90 car and race loads (about an hour of play, sooner when browsing many cars); the log then shows `pthread_create failed`. |
| **The game crashes or the screen stays black** | In `settings.ini`, try `direct_memory=off`, then `gl_thread=off` (one at a time; each takes effect at the next start). |
| **The game crashes, the screen stays black or the picture looks wrong (0.4.0)** | Start the port while holding **ZL**: it then draws with OpenGL instead of deko3d. If that helps, choose OpenGL in the debug menu (SYSTEM, *Graphics API*) and please open an issue with `logs/log.txt`. A start on deko3d that stops in its first half minute makes the next start use OpenGL by itself (debug menu, INFORMATION, *Graphics* says so). |
| **The update didn't work** | The UPDATES page says why (no internet, GitHub's limit of requests for an hour, a full SD card...). Nothing was changed: try again later, or copy the new release zip onto the SD card by hand. |
| **Low frame rate** | In GAME SETTINGS, PERFORMANCE, set *Frame-rate counter: Full*. `logs/log.txt` gets a `perf:` line every 10 seconds that ends by naming what holds the frame rate back (game code, graphics driver or GPU). With the CPU clock on *Auto* (the default since 0.4.0) the port raises it by itself while the game code needs it, and writes a `CPU clock auto` line each time; when the GPU holds it back, a higher GPU clock helps. |
| **Short stutters although the counter shows 30** | The `perf:` lines in `logs/log.txt` count them ("hitches") and show how long the game waited for the SD card ("game waited"). Please [report](#reporting-a-bug) them with the log. A slow or nearly full SD card makes them worse. |
| **Loading is slow** | The first start after installing (or after deleting `cache/`) is the slowest: from the second start on, the port translates the game's code ahead of time (the JIT cache, in `cache/`). the log has a line `thread ... finished after ...` for each loading screen; please include it in a report. |
| **The sound crackles** | Lower *Sound volume* in GAME SETTINGS, CONTROLS & SOUND. 70% is the default; 100% is the game's full mix, which is cut off at loud moments. If the sound breaks up instead, the log counts the "dropouts": please report it. |
| **The console freezes** | Wait a moment and try to close the game from the HOME menu before you hold the power button: forcing the console off while it writes to the SD card can damage files. |
| **The Homebrew Menu shows the port twice** | An older `.nro` is still in the folder: delete it (or start the new version once, which removes it). |

## Reporting a bug

Open an [issue](../../../issues/new/choose) and attach **`logs/log.txt`** from the port's folder (and `logs/previous-log.txt` if the port crashed and you started it again). Please
include the port version, your firmware and Atmosphère versions, and whether you played handheld or
docked. If the game closed with an error, also attach the newest file in
`sd:/atmosphere/crash_reports/`, if there is one. Never attach game files (APK, OBB or `.so` files).

## Glossary

| Word | What it means |
|---|---|
| **APK** | The file an Android app is installed from. It holds the game's program code and small files. |
| **OBB** | The big data file of an Android game (cars, tracks, sounds). Here: `main.1003128.com.ea.games.nfs13_row.obb`. |
| **XAPK / APKS** | A bundle that packs the APK (and sometimes the OBB) into one file. The port reads them as they are. |
| **Atmosphère** | The custom firmware that lets a Switch run homebrew. |
| **emuMMC** | A copy of the Switch's system on the SD card, used to run custom firmware without touching the console's own system. The safer way to run homebrew. |
| **Homebrew Menu** | The menu that lists and starts homebrew apps (`.nro` files) on the Switch. |
| **Title takeover** | Opening the Homebrew Menu by holding **R** while starting a game, so homebrew gets all the memory a game gets. Needed for this port. |
| **`.nro`** | A homebrew app for the Switch. `NFSMostWanted2012.nro` is the port. |
| **SD card root** | The top level of the SD card, outside any folder. The `switch` folder goes there. |
