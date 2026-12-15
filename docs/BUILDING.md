# Building the port

[← Back to the README](../README.md)

- [Building for Switch](#building-for-switch)
- [Desktop test build (Linux)](#desktop-test-build-linux)
- [Making a release](#making-a-release)
- [Third-party code](#third-party-code)

## Building for Switch

Requires [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev`,
`switch-mesa` and `switch-libdrm_nouveau` installed (`dkp-pacman -S switch-dev switch-mesa switch-libdrm_nouveau`),
CMake 3.16 or newer, and the Boost headers on the build machine (Dynarmic uses a few
header-only Boost libraries; devkitPro has no Boost package). Install them with
`apt install libboost-dev` (Debian/Ubuntu), `brew install boost` (macOS) or
`pacman -S mingw-w64-x86_64-boost` (MSYS2), or point CMake at them with
`-DNFSMW_BOOST_INCLUDE=<folder that contains boost/>`. Only the `boost/` folder is passed
to the Switch compiler.

```
cmake -B build-switch -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-switch -j
```

The result is `build-switch/NFSMostWanted2012.nro`. Copy it to `sd:/switch/NFSMostWanted2012/` (or
pack a release with `tools/make_release.py`).

**deko3d and libuam (0.4.0).** The Switch build draws with deko3d (devkitPro's `deko3d` package,
`dkp-pacman -S deko3d`) and compiles the game's shaders on the console with libuam, deko3d's shader
compiler, which devkitPro has no package of. `bash tools/build_libuam.sh` builds it once (a fixed
commit of [averne/libuam](https://github.com/averne/libuam)) into `$DEVKITPRO/portlibs/switch`; it
needs meson, ninja, bison, flex and Python's mako, and devkitPro's `dkp-meson-scripts`. CMake links
it as one object whose only global symbols are its `uam_` functions (`uam_private.o`), because
switch-mesa's libEGL carries another copy of Mesa's GLSL compiler. Mesa's OpenGL ES stays linked as
the backup graphics API.

**Tests on a PC.** `tools/dkshaders/dkshaders.cpp` rewrites the game's dumped shaders
(`NFSMW_DUMP_SHADERS=<folder>` on the desktop build) for deko3d and compiles them with a host build
of libuam, as the console does (the command is at its top). `bash tools/tests/update_test.sh` tests the
in-game updater's own parts against a local server, and `tools/tests/clock_governor_test.cpp` the
CPU clock Auto (the commands are at their tops).

## Desktop test build (Linux)

```
cmake -B build -G Ninja && cmake --build build
NFSMW_ROOT=<port folder> ./build/nfsmw --frames 300 --screenshot-every 30
```

`<port folder>` has the same layout as on the Switch (`game/` with the OBB, `lib/` and
`assets/`; `save/` is created), so a folder made by `tools/prepare_sd.py` works for both.
`NFSMW_UPDATE_SERVER=<port>` points GAME SETTINGS' UPDATES page at a local test server
(`tools/tests/update_test_server.py`) instead of GitHub; `NFSMW_SELF=<name>.nro` names the `.nro` it
replaces in the port's folder.

It renders off-screen with Mesa at 1280x720 (`--width 1920 --height 1080` for the docked size)
and writes PNG screenshots. `NFSMW_WAV=out.wav` records the audio.
The frame-rate limit from `settings.ini` applies here too (30 by default); set
`fps_limit=off` there for fast automated runs, or pass `--fps N` for one run.
Debug helpers: `NFSMW_INPUT="2000 tap 590 535; 2500 stick -0.5 0 10; 2600 press A"`
scripts touch and controller input by frame. `NFSMW_TRACE_WINDOW=N` prints the host calls per N
frames. `NFSMW_DUMP_EVERY=N` prints what every game thread is waiting on. `NFSMW_TRACE_JNI=1` logs
every Java call the game makes.
`NFSMW_CONTROL=<dir>` drives the game interactively: commands appended to `<dir>/cmd.txt`
(`press A`, `press ZL+ZR+MINUS`, `tap x y`, `rstick 0 -1 20`, `tilt 30`, `wait 30`, `shot name`,
`cmd dumpui`, `cmd fbtrace`) run one after another; `with <command>` runs a command together
with the next one (`with press A 40` then `stick 1 0 40`: drift while steering). `tilt` simulates the motion sensor, in degrees;
`cmd dumpui` logs every button on screen with its name and position; `cmd fbtrace` logs the
framebuffers and viewports of the next two frames.
Profiling: `cmd profile` logs, for 200 frames of the main thread, the time and number of every
host call, the guest code time and the GL calls the filter dropped (`NFSMW_COUNT_INSNS=1`
adds the number of guest instructions). `cmd sample` takes a sampling profile of the
translated game code (run with `NFSMW_SAMPLE_OUT=<file>` and `PERF_BUILDID_DIR=<dir>`, then
`tools/profile.py <file> <dir>/perf-<pid>.map <log> <game lib dir>`). For comparisons:
`NFSMW_NO_GL_THREAD=1`, `NFSMW_NO_GL_FILTER=1`, `NFSMW_PAGE_TABLE=1` (page-table memory model)
and `NFSMW_UNSAFE_FP=1` (x86 only: skip exact ARM floating-point emulation).
`NFSMW_PATCH="libapp.so+0x340138=e3a03001,libapp.so+0x34013c=e5c43023"` turns on the game's
own debug AI driver, so races drive themselves during automated tests.
`NFSMW_TEST_DOCK="600:1920x1080,1800:1280x720"` changes the display size at those frames, as
docking and undocking do. `NFSMW_NO_OBB_PATCH=1` and `NFSMW_NO_ART_PATCH=1` leave the game's texts
and layouts, and its controls picture, as they are (MOGA); `NFSMW_OBB_PATCH_DUMP=1` logs every text
changed. For smooth recordings, `NFSMW_RECORD_FPS=30` gives the game a clock that advances 1/30 s
per frame whatever the PC's speed, and `NFSMW_SHOT_RANGE=<from>:<to>` limits `--screenshot-every`
to those frames (the race clip in the README: `--screenshot-every 1`). The controls pages' pictures are drawn by `tools/make_controller_art.py` (Pillow), which
writes `src/game/controller_art_images.inc`; `--preview DIR` also saves them as PNG files. `NFSMW_TEST_SLOT_NULL=1` checks the 0.3.0 game fix for
the per-frame value store: about 900 frames in, it calls that function with a slot taken away
(with `NFSMW_NO_SLOT_FIX=1` as well, the game crashes there, as it did before the fix).
`NFSMW_FEATURES_ADD=<mask>` and `NFSMW_FEATURES_REMOVE=<mask>` add and take away the game's own
feature flags of its detail levels before it reads them (see [TECHNICAL.md](TECHNICAL.md); the log
line `game features: 0x...` shows them), and the control commands `cmd af<N>` / `cmd aa<N>` change
texture filtering and anti-aliasing mid-run, for comparisons of the same frame.
`NFSMW_NO_GUEST_FAST=1` leaves `strcmp`, `strlen`, `tolower`, `toupper` and `__aeabi_memclr4/8` as
host calls (see TECHNICAL.md, Loading 0.3.1), and `NFSMW_HOST_CALLS_TOP=<n>` lists that many host
functions in the `host calls` part of a loading thread's log line.
`NFSMW_THREAD_LIMIT=96` refuses new threads past that number, as the Switch does, and
`NFSMW_NO_THREAD_REAP=1` never releases detached threads, as up to 0.3.0 on the Switch: together
they reproduce the 0.3.0 garage bug on the desktop (a car that never loads after enough loads).
0.3.2: `NFSMW_RUMBLE_LOG=1` logs the vibration (each camera shake, the crash level it matched,
the nitro gauge, every change sent to the controller); `NFSMW_INPUT_LOG=1` logs each button the
game receives and every switch between menus and racing; `NFSMW_GC_LOG=1` logs every pass of the
Java object collector (`NFSMW_NO_JNI_GC=1` turns it off, `NFSMW_GC_OBJECTS=<n>` runs a pass after
every n new objects instead of 4000); `NFSMW_GUEST_MIB=1280` gives the game's heap only as much
room as on the console, and `NFSMW_HEAP_BEST_FIT=1` places big blocks as up to 0.3.1 (see
TECHNICAL.md, Big blocks at the top of the heap); `NFSMW_FALLBACK_FONTS="file[#index]=tag,..."`
chooses the fonts for letters the game's fonts lack (tags `ja`, `ko`, `zh-hans`, `zh-hant`, `any`;
the default is Noto Sans CJK and Droid Sans Fallback when installed); `NFSMW_TEST_NRO=<file>`
puts the game's icon and title into that `.nro` instead of the running one, and
`NFSMW_NO_ICON=1` leaves the `.nro` alone. `NFSMW_PROBE=<off>,<off>...` logs every call of those
`libapp.so` functions (each must start with `push {...}` / `add fp, sp, #n`), with
`NFSMW_PROBE_ONCE=1` (each function and `r0` once) and `NFSMW_PROBE_DUMP=<words>` (the first words
at `r0`).
0.4.0: `NFSMW_FLOW_LOG=1` logs the game's menu flow (each node and output: how the pause menu's
SAVE STATES button is found); `NFSMW_STATE_PARTS=<mask>` loads only some parts of a save state
(1 bodies, 2 transforms, 4 inertia, 8 car and wheel fields, 16 motion states, 32 loose parts,
64 the other racers, 128 race clock and nitro, 256 the wheels' ground caches; 511, all, is the
default); the desktop's `cmd state_save N`, `cmd state_load N` and `cmd memdump` (all guest
memory into the root folder) help with the race's objects. `NFSMW_TEX_LOG=1` logs every texture
of 4 MiB and more (made, deleted); `NFSMW_OBB_NO_POOL=1` gives each OBB cache block its own
allocation, as up to 0.3.2; `NFSMW_GPU_MODEL=1` with `tools/alloctrace/` records a session's
allocations for a replay of the Switch's heap (see its README and TECHNICAL.md, The port's own
heap). `tools/tests/big_heap_test.cpp` tests the Switch's region for big blocks (see the top of
the file for the command).
`-DNFSMW_SWITCH_TEST=ON` builds with the Switch memory/JIT model. The ARM64 cross build
(`cmake/aarch64-linux.cmake`, `-DNFSMW_NO_GL=ON`) runs under `qemu-aarch64`.

## Making a release

Never commit or attach game files: not the APK, the OBB, the `.so` libraries, the extracted
assets, a `game/` or `save/` folder or a prepared `switch/` folder. The `.gitignore` keeps them
out of the repository. `python3 tools/make_release.py` packs everything into one zip for a
GitHub release, with no game files:

```
NFSMostWanted2012-<version>.zip     THE download
└── switch/NFSMostWanted2012/       goes on the SD card
    ├── NFSMostWanted2012.nro       the port (plain icon; one name for every version)
    ├── README.txt                  the player's guide: the folder, install, controls, GAME SETTINGS,
    │                               graphics API, updating, troubleshooting, what's new, SHA-256
    ├── LICENSES.txt                the open-source components and their full licenses
    └── game/PUT_YOUR_GAME_HERE.txt where the player's APK and OBB go
NFSMostWanted2012-<version>.nro     the same .nro on its own: what the in-game updater downloads
NFSMostWanted2012-<version>-symbols.elf   the build's symbols
```

`save/`, `cache/`, `logs/` and `settings.ini` are made by the port at its first start. Since 0.4.0
the zip has no `source/` copy (the source is on GitHub and in the release's "Source code" archives)
and no `prepare_sd.py` (it is in `tools/`).

The symbols file is the symbols of that exact
build (from `build-switch/nfsmw.elf`, without debug sections). Attach it to the release as well:
a crash report in the log gives addresses as offsets in the port's code (`nfsmw.elf+0x...`), and
`aarch64-none-elf-addr2line -f -C -e NFSMostWanted2012-<version>-symbols.elf 0x...` names the
function.

Only two text files go on the SD card. `README.txt` comes from `res/switch-README.txt` (with
the version, date and checksum filled in; its "What's new" section is the changelog), and
`LICENSES.txt` is generated from the component list in `tools/make_release.py` and the license
texts (`res/licenses/` for the components devkitPro provides). For each release, update
`NFSMW_VERSION` at the top of `CMakeLists.txt` (it sets the version shown in the Homebrew
Menu and the `.nro`'s NACP, which the in-game updater compares with the release; the zip and the
`.nro` asset's names; and the first line of `logs/log.txt`) and add the version to
the "What's new" section.

Players copy `switch/` onto the root of the SD card and put their APK and OBB into `game/`; the
port sets itself up at the first start (`tools/prepare_sd.py` is optional).

Then create a GitHub release with the tag `v<version>` (the in-game updater only takes a release whose
tag names the same version as its `.nro`, and skips drafts and pre-releases) and attach the zip, the
`.nro` and the symbols file. The release notes (English, then Spanish) follow the same order every time:

1. One line on what the version brings, then the "No game files are included" box.
2. **"Which file do I download?" / "¿Qué archivo descargo?"**, a table: the zip is the only file
   players need; the `.nro` is what the in-game updater downloads (it can also replace the `.nro` by
   hand); the `-symbols.elf` is for developers (crash reports); "Source code" is added by GitHub and
   has nothing to play with. The table lists each file's SHA-256: GitHub also shows it as the
   asset's digest, which the updater checks.
3. What's new (from [CHANGELOG.md](../CHANGELOG.md), in players' words), how to install, updating
   from the previous version, known issues.
4. At the end, the `.nro`'s SHA-256 (as `make_release.py` prints it).

## Third-party code

`external/` holds the third-party code the port builds with, so a checkout builds without
downloading anything: Dynarmic at a pinned commit with `patches/dynarmic-switch.patch` already
applied (and its own externals), and the stb headers. `tools/fetch_deps.sh` re-creates `external/`
from upstream if you want to start from the original sources. Licenses:
[THIRD_PARTY.md](../THIRD_PARTY.md).
