// NFS Most Wanted 2012 (Android) loader: runs the game's 32-bit ARM code through
// Dynarmic and plays the part of the Android Activity around it.
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "core/cpu.h"
#include "core/crash.h"
#include "core/elf.h"
#include "core/jit_cache.h"
#include "core/memory.h"
#include "game/achievements.h"
#include "game/audio.h"
#include "game/config.h"
#include "game/controller_art.h"
#include "game/custom_music.h"
#include "game/fixes.h"
#include "game/graphics_api.h"
#include "game/update.h"
#include "game/input.h"
#include "game/debug_menu.h"
#include "game/motion.h"
#include "game/paths.h"
#include "game/setup.h"
#include "game/states.h"
#include "game/native.h"
#include "game/obb_patch.h"
#include "game/perf.h"
#include "game/port_menu.h"
#include "game/icon.h"
#include "game/prefs.h"
#include "game/rumble.h"
#include "game/ui_nav.h"
#include "hle/gl_queue.h"
#include "hle/hle.h"
#include "hle/jni/jni.h"
#include "platform/platform.h"
#include "platform/thread.h"

#ifndef NFSMW_VERSION
#define NFSMW_VERSION "dev"
#endif

namespace jni {
int run_loop_state();
jref activity();
jref asset_manager();
jref run_loop();
}  // namespace jni

namespace game {
Settings& settings() {
    static Settings s;
    return s;
}
float Settings::performance_score() const { return perf::performance_score(width, height); }
}  // namespace game

namespace {

using jni::Value;

const char* kGA = "com/ea/ironmonkey/GameActivityMain";

Value native(const char* cls, const char* name, const char* sig, std::vector<Value> args = {}, jni::jref thiz = 0) {
    LOGI(">> %s.%s", cls, name);
    auto t0 = std::chrono::steady_clock::now();
    Value v = jni::call_native(cls, name, sig, thiz, args);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    LOGI("<< %s.%s (%.1f ms)", cls, name, ms);
    return v;
}

void parse_args(int argc, char** argv) {
    auto& s = game::settings();
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--frames") s.max_frames = std::stoi(next());
        else if (a == "--screenshot-every") s.screenshot_every = std::stoi(next());
        else if (a == "--screenshot-dir") s.screenshot_dir = next();
        else if (a == "--width") { s.width = std::stoi(next()); s.size_forced = true; }
        else if (a == "--height") { s.height = std::stoi(next()); s.size_forced = true; }
        else if (a == "--trace-gl") hle::gl_set_trace(true);
        else if (a == "--fps") s.fps_limit = std::stoi(next());
        else if (a == "--quiet") logging::g_min_level = logging::Info;
        else if (a == "--verbose") logging::g_min_level = logging::Verbose;
    }
}

}  // namespace

int main(int argc, char** argv) {
    game::paths::init(argc, argv);  // the port's folder: where the .nro was started from
    crash::install();                // a crash of the port is reported in log.txt
    platform::startup_checks();
    // Switch: blocks of 1 MiB and more (the guest space, the JIT, the GPU's
    // textures) from here on go to their own region at the top of the heap.
    platform::host_heap_init();
    platform::sample_set_main_thread();
    parse_args(argc, argv);
    auto& S = game::settings();
    // Switch: 1280x720 in handheld mode, 1920x1080 docked (desktop: --width/--height).
    if (!S.size_forced) platform::preferred_display_size(S.width, S.height);
    LOGI("display: %dx%d", S.width, S.height);
    LOGI("NFS Most Wanted 2012 loader %s starting (folder: %s)", NFSMW_VERSION, game::paths::root().c_str());
    if (const std::string sys = platform::system_info(); !sys.empty()) LOGI("%s", sys.c_str());
    game::paths::prepare();  // tidy up an older folder layout, create game/ and save/
    game::update::init();    // GAME SETTINGS > UPDATES (0.4.0)
    // First start: set the game up from the player's APK (in game/) when the
    // libraries, assets or OBB are missing, then start again on a clean screen.
    bool after_setup = false;
    for (int i = 1; i < argc; i++) after_setup = after_setup || std::strcmp(argv[i], "--after-setup") == 0;
    if (game::setup::run() && platform::finish_setup_screen(game::paths::self_nro(), !after_setup)) return 0;
    game::icon::update();  // the game's icon (from the player's APK) on their copy of the .nro (0.3.2)

    game::prefs::load();  // settings.ini: gyro steering, performance options
    mem::init();
    cpu::init(game::prefs::at_startup().direct_memory);
    hle::register_all();
    game::input::register_java();
    if (S.fps_limit > 0) game::perf::set_fps_override(S.fps_limit);  // desktop --fps (this run only)
    // Threaded GL: keep core 2 for the GL thread (Switch); the game's own
    // threads, most of which start before the GL context exists, use core 1.
    if (game::prefs::at_startup().gl_thread && !std::getenv("NFSMW_NO_GL_THREAD")) platform::reserve_core_for_gl(2);
    game::motion::load_settings();
    cpu::attach_current_thread(8 * 1024 * 1024);
    if (u64 used = 0, total = 0; platform::memory_usage(used, total) && total > used)
        LOGI("memory: %llu MiB free after reserving the game's memory and the JIT",
             (unsigned long long)((total - used) >> 20));

    // Same order as GameActivityMain.onCreate's System.loadLibrary calls.
    const std::string lib = game::paths::lib_dir() + "/";
    for (const char* name : {"libfmodex.so", "libfmodevent.so", "libc++_shared.so", "libNimble.so", "libapp.so"}) {
        const std::string path = lib + name;
        std::string why;
        elf::Module* m = elf::load(path, name, &why);
        if (!m && why.empty())
            fatal("Game files missing.\n\n%s was not found.\n\nPut your APK of the game (version 1.3.128, an "
                  ".apk or .xapk file) into the game folder:\n%s\nand start again: the port takes the files it "
                  "needs out of it by itself.",
                  game::paths::display(path).c_str(), game::paths::display(game::paths::game_dir()).c_str());
        if (!m) {
            // Cut off or malformed: it would crash the loader. The setup takes
            // the libraries out of the player's APK, so deleting the bad copy
            // lets the next start take a fresh one.
            const bool removed = std::remove(path.c_str()) == 0;
            LOGE("%s %s", removed ? "deleted" : "could not delete", path.c_str());
            fatal("A game file is damaged.\n\n%s cannot be used: %s.\n\n%sput your APK of the game (version "
                  "1.3.128, an .apk or .xapk file) into the game folder:\n%s\nand start again: the port takes a "
                  "fresh copy out of it.\n\nIf this happens again, your SD card may have errors: check it on a "
                  "computer.",
                  game::paths::display(path).c_str(), why.c_str(),
                  removed ? "The port has deleted it. Now " : "Delete it, then ",
                  game::paths::display(game::paths::game_dir()).c_str());
        }
        using game::setup::LibraryCheck;
        u32 recorded = 0;
        switch (game::setup::check_library(name, m->file_size, m->file_crc, &recorded)) {
        case LibraryCheck::Tested: break;
        case LibraryCheck::AsExtracted:
            LOGW("%s is not the build of 1.3.128 the port was tested with (it is the one from your APK): the game "
                 "may not work",
                 name);
            break;
        case LibraryCheck::Changed:
            LOGE("%s has changed since the setup took it out of your APK (crc32 %08X now, %08X then): it may be "
                 "damaged. If the game crashes, delete the folder game/lib and start again with your APK in game/",
                 name, m->file_crc, recorded);
            break;
        case LibraryCheck::Unknown:
            LOGW("%s is not the build of 1.3.128 the port was tested with: the game may not work", name);
            break;
        }
    }
    {
        const std::string assets = game::paths::assets_dir();
        DIR* d = ::opendir(assets.c_str());
        bool any = false;
        while (dirent* e = d ? ::readdir(d) : nullptr) any = any || e->d_name[0] != '.';
        if (d) ::closedir(d);
        if (!any)
            fatal("Game files missing.\n\nThe folder %s (the assets of your APK) is missing or empty.\n\nPut your "
                  "APK of the game (version 1.3.128, an .apk or .xapk file) into the game folder:\n%s\nand start "
                  "again: the port takes the files it needs out of it by itself.",
                  game::paths::display(assets).c_str(), game::paths::display(game::paths::game_dir()).c_str());
    }
    // The game's data is the OBB file itself: a zip archive the game opens on
    // its own. It must be there unchanged (not extracted), in the game folder.
    {
        const std::string obb = game::paths::obb();
        FILE* f = std::fopen(obb.c_str(), "rb");
        if (!f)
            fatal("Game data missing.\n\nCopy your OBB file (%s), unchanged (do not unzip it), into the game "
                  "folder:\n%s\n\nIf your copy of the game is one .xapk file, putting that file into the game "
                  "folder is enough.",
                  game::obb_name().c_str(), game::paths::display(game::paths::game_dir()).c_str());
        LOGI("game data: %s", obb.c_str());
        unsigned char sig[2] = {};
        const size_t n = std::fread(sig, 1, sizeof sig, f);
        std::fclose(f);
        if (n != sizeof sig || sig[0] != 'P' || sig[1] != 'K')
            fatal("%s is not a valid OBB: it must be the original file (a zip archive), not extracted or converted",
                  game::paths::display(obb).c_str());
        game::obb_patch::start(obb);  // texts that say "Switch" instead of "MOGA" (in memory, in the background)
        game::controller_art::prepare();  // the controls pages' pictures, decoded in the background
    }
    crash::test_point("libs");
    elf::relocate_all();
    jit_cache::fingerprint();  // the game's own code, before the loader patches it
    // Debugging aid: NFSMW_PATCH="libapp.so+0x34013c=e5c43023,..." overwrites
    // guest words before anything runs (used to switch on the game's own
    // debug options, e.g. its AI driver, for automated test runs).
    if (const char* p = std::getenv("NFSMW_PATCH")) {
        std::string all = p;
        size_t i = 0;
        while (i < all.size()) {
            size_t j = all.find(',', i);
            if (j == std::string::npos) j = all.size();
            std::string item = all.substr(i, j - i);
            size_t plus = item.find('+'), eq = item.find('=');
            elf::Module* m = plus != std::string::npos ? elf::find(item.substr(0, plus)) : nullptr;
            if (m && eq != std::string::npos) {
                u32 off = (u32)std::stoul(item.substr(plus + 1, eq - plus - 1), nullptr, 16);
                u32 val = (u32)std::stoul(item.substr(eq + 1), nullptr, 16);
                mem::w32(m->base + off, val);
                LOGW("debug patch: %s+0x%X = %08X", m->name.c_str(), off, val);
            }
            i = j + 1;
        }
    }
    game::fixes::apply();
    game::audio::install();  // sound volume
    game::native::apply();  // native versions of the game's hottest OBB-reading code
    game::rumble::install();  // vibration from the game's camera shakes (0.3.2)
    game::custom_music::install_hook();  // which song plays (0.4.0)
    game::achievements::install();  // the game's counters (0.4.0)
    game::states::install();        // save states: the race's objects (0.4.0)
    game::port_menu::install();     // the ACHIEVEMENTS, SAVE STATES and GAME SETTINGS buttons (0.4.0)
    game::ui::init();  // controller navigation for the touch menus
    // JIT cache: after every patch to the game's code, before any of it runs.
    if (game::prefs::at_startup().jit_cache && !std::getenv("NFSMW_NO_JIT_CACHE")) {
        jit_cache::init(game::paths::cache_dir());
        jit_cache::start_worker_warmup();
        hle::glq::set_idle_work(&jit_cache::main_idle_step);
    }
    elf::run_initializers();
    crash::test_point("init");

    for (elf::Module* m : elf::all()) {
        if (u32 onload = m->find_export("JNI_OnLoad")) {
            LOGI(">> %s JNI_OnLoad", m->name.c_str());
            u32 ver = (u32)cpu::current().call(onload, {jni::vm(), 0});
            LOGI("<< JNI_OnLoad -> 0x%X", ver);
        }
    }

    // Telemetry off: the game reads this flag at start-up (it writes "1" by default).
    {
        std::string flag = hle::map_path((game::files_dir() + "/enable.telemetry").c_str());
        if (FILE* f = std::fopen(flag.c_str(), "wb")) {
            std::fputs("0", f);
            std::fclose(f);
        }
    }

    // GameActivityMain.onCreate
    native("com/ea/EAIO/EAIO", "StartupNativeImpl",
           "(Landroid/content/res/AssetManager;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
           {Value::L(jni::asset_manager()), Value::L(jni::new_string("/data")),
            Value::L(jni::new_string(game::files_dir())), Value::L(jni::new_string(game::external_root()))});
    native("com/ea/EAMIO/StorageDirectory", "StartupNativeImpl", "()V");
    native(kGA, "nativeOnCreate", "()V", {}, jni::activity());
    // onStart / onResume
    native(kGA, "nativeOnStart", "()V", {}, jni::activity());
    native(kGA, "nativeOnResume", "()V", {}, jni::activity());
    if (!std::getenv("NFSMW_NO_AUDIO")) game::audio::start();  // FMODAudioDevice.start() in onResume

    // GL thread: surface callbacks
    game::graphics_api::choose();  // deko3d, or OpenGL (0.4.0)
    if (!platform::gl_init(S.width, S.height)) fatal("could not create an OpenGL ES 2 context");
    game::graphics_api::started();
    game::perf::init(S.width, S.height);  // vsync / frame limit, clocks, 3D resolution
    {
        // Phone effects (0.3.1): the game's effect flags of detail level High
        // (fog, wet roads, car reflections, particles, engine echo...) added to
        // Medium, which keeps its fewer objects; "highest" adds those of Highest.
        constexpr u32 kHighEffects = 0x002F0702u;     // flags 1, 8-10, 16-19, 21
        constexpr u32 kHighestEffects = 0x06008000u;  // flags 15, 25, 26
        const int tier = game::perf::startup_tier(), fx = game::prefs::at_startup().effects;
        u32 add = 0;
        if (fx != game::prefs::kEffectsGame && tier == game::prefs::kQualityMedium) add |= kHighEffects;
        if (fx == game::prefs::kEffectsHighest &&
            (tier == game::prefs::kQualityMedium || tier == game::prefs::kQualityHigh))
            add |= kHighestEffects;
        game::fixes::set_feature_overrides(add, 0);
    }
    // Threaded GL: the game's GL calls run on their own thread (Switch: core 2).
    if (game::prefs::at_startup().gl_thread && !std::getenv("NFSMW_NO_GL_THREAD")) {
        if (!hle::glq::start(2)) platform::reserve_core_for_gl(-1);
    }
    native(kGA, "nativeSurfaceCreated",
           "(Ljavax/microedition/khronos/opengles/GL10;Ljavax/microedition/khronos/egl/EGLConfig;)V",
           {Value::L(0), Value::L(0)}, jni::activity());
    native(kGA, "nativeSurfaceChanged", "(Ljavax/microedition/khronos/opengles/GL10;II)V",
           {Value::L(0), Value::I(S.width), Value::I(S.height)}, jni::activity());

    if (S.screenshot_every) ::mkdir(S.screenshot_dir.c_str(), 0755);
    bool started = false;
    auto t_start = std::chrono::steady_clock::now();
    // The game reads its view size once, at start-up, and cannot change it
    // later (verified: after a full context re-creation at the new size it
    // keeps drawing the old view). Since 0.3.0 the loader changes the real
    // screen instead when the console is docked or undocked: the window is
    // re-created at the new size (720p handheld, 1080p docked) and everything
    // the game draws is scaled to it (hle::gl_set_output_size), so the game
    // renders at the new resolution without knowing it.
    int mode_w = S.width, mode_h = S.height;
    // The controls page's picture: a handheld console in handheld mode, a
    // gamepad when docked (1080p).
    game::controller_art::set_handheld(mode_h < 1080);
    int prof_frames = 0;
    double prof_tick = 0, prof_cpu = 0;
    for (int frame = 1; S.max_frames == 0 || frame <= S.max_frames; frame++) {
        game::perf::frame_begin();
        game::fixes::frame();
        game::audio::frame();
        {
            // Vibration: fade the game's camera shakes into the controller.
            static auto last = std::chrono::steady_clock::now();
            const auto now = std::chrono::steady_clock::now();
            game::rumble::hold(game::debug_menu::is_open() || game::port_menu::is_open());
            const float dt = std::chrono::duration<float>(now - last).count();
            game::rumble::frame(dt);
            if (started) game::achievements::tick(dt);  // 0.4.0
            game::states::frame();
            last = now;
        }
        if (frame == 60) jit_cache::spare_may_go();  // the game's service threads are running by now
        if (frame == 90) crash::test_point("frame");
        if (!S.size_forced && frame % 30 == 0) {
            int want_w = S.width, want_h = S.height;
            platform::preferred_display_size(want_w, want_h);
            if (want_w != mode_w || want_h != mode_h) {
                game::controller_art::set_handheld(want_h < 1080);
                const auto t0 = std::chrono::steady_clock::now();
                bool ok = false;
                hle::glq::sync([&] { ok = platform::gl_resize(want_w, want_h); });
                if (ok) {
                    mode_w = want_w;
                    mode_h = want_h;
                    hle::gl_set_output_size(want_w, want_h);
                    game::perf::set_output_size(want_w, want_h);
                    LOGI("display: now %dx%d (the game's screen stays %dx%d and is drawn at the new size), %.0f ms",
                         want_w, want_h, S.width, S.height,
                         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                } else {
                    // Keep the current size; the console scales the picture.
                    // Try again only after the next change of mode.
                    mode_w = want_w;
                    mode_h = want_h;
                }
            }
        }
        if (!started) {
            // GameActivityMain.onDrawFrame: splash until the native side has its context
            static auto glClearColor = (void (*)(float, float, float, float))platform::gl_get_proc("glClearColor");
            static auto glClear = (void (*)(unsigned))platform::gl_get_proc("glClear");
            hle::glq::call(glClearColor, 1.f, 1.f, 1.f, 1.f);
            hle::glq::call(glClear, 0x4100u);
            hle::gl_end_game_frame();  // with anti-aliasing the clear went to its framebuffer
            if (frame >= 3 && native(kGA, "nativeRestoreContext", "()Z", {}, jni::activity()).i()) {
                native(kGA, "nativeOnStart", "()V", {}, jni::activity());
                native(kGA, "nativeOnResume", "()V", {}, jni::activity());
                started = true;
            }
        } else if (jni::run_loop_state() == 1) {
            game::input::pump();
            // NFSMW_TRACE_WINDOW=N: summarize host calls made by the game loop every N frames
            static const int trace_window = std::getenv("NFSMW_TRACE_WINDOW") ? std::atoi(std::getenv("NFSMW_TRACE_WINDOW")) : 0;
            if (trace_window && frame % trace_window == 1) {
                cpu::trace_calls_begin();
                cpu::trace_all(true);
            }
            // per-frame cost split: total tick vs time inside the host GL driver
            static double acc_tick = 0, acc_gl = 0, acc_calls = 0;
            static int acc_n = 0;
            u64 gl0 = hle::gl_time_ns(), calls0 = hle::gl_call_count();
#if defined(__linux__)
            timespec cpu0;
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu0);
#endif
            auto tk0 = std::chrono::steady_clock::now();
            game::ui::frame_begin();
            game::perf::game_ticked();
            platform::sample_gate(true, &cpu::current().in_thunk);
            jni::call_native("com/ea/ironmonkey/RunLoop", "nativeOnRunLoopTick", "()V", jni::run_loop(), {});
            platform::sample_gate(false, nullptr);
            hle::gl_flush_state();  // vertex arrays the state filter held back, before the overlay
            hle::gl_end_game_frame();  // anti-aliasing: the game's picture to the screen
            jni::collect_garbage();    // Java objects the game no longer uses (0.3.2)
            double tick_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tk0).count();
            double gl_ms = (hle::gl_time_ns() - gl0) / 1e6;
            u64 calls = hle::gl_call_count() - calls0;
            if (prof_frames > 0) {  // debug command "profile": time per host function
                double cpu_ms = 0;
#if defined(__linux__)
                timespec cpu1;
                clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu1);
                cpu_ms = (cpu1.tv_sec - cpu0.tv_sec) * 1e3 + (cpu1.tv_nsec - cpu0.tv_nsec) / 1e6;
#endif
                if (prof_frames == 200) cpu::profile_begin(), prof_tick = 0, prof_cpu = 0;
                else prof_tick += tick_ms, prof_cpu += cpu_ms;
                if (--prof_frames == 0) {
                    cpu::profile_end(199, prof_tick);
                    LOGI("profile: main thread CPU time %.2f ms per frame of %.2f ms wall (the rest it was waiting "
                         "or preempted)", prof_cpu / 199, prof_tick / 199);
                }
            }
            game::perf::record_tick(tick_ms, gl_ms, calls);
            game::states::capture_picture(S.width, S.height);  // the race before the pause menu (0.4.0)
            acc_tick += tick_ms;
            acc_gl += gl_ms;
            acc_calls += (double)calls;
            if (++acc_n == 100) {
                LOGD("perf: game tick %.2f ms/frame, of which GL driver %.2f ms (%.0f calls), game code + system "
                     "calls %.2f ms",
                     acc_tick / acc_n, acc_gl / acc_n, acc_calls / acc_n, (acc_tick - acc_gl) / acc_n);
                acc_tick = acc_gl = acc_calls = 0;
                acc_n = 0;
            }
            if (trace_window && frame % trace_window == 0) {
                char label[64];
                std::snprintf(label, sizeof label, "frames %d-%d", frame - trace_window + 1, frame);
                cpu::trace_calls_end(label);
                cpu::trace_all(false);
            }
        }
        if (started) {
            game::ui::update();
            game::ui::draw(S.width, S.height);
            game::input::draw_overlay(S.width, S.height);
            game::perf::draw_counter(S.width, S.height);      // under the port's pages
            game::port_menu::draw(S.width, S.height);         // 0.4.0
            game::achievements::draw_notices(S.width, S.height);
            game::debug_menu::draw(S.width, S.height);  // on top of everything
        }
        if (std::string dc = platform::debug_command(); !dc.empty()) {
            if (dc == "dumpui") game::ui::dump("debug command");
            if (dc == "threads") cpu::dump_threads();
            if (dc == "navoff") game::input::set_navigation_enabled(false);
            if (dc == "navon") game::input::set_navigation_enabled(true);
            if (dc == "fbtrace") hle::gl_fbtrace(2);
            if (dc == "profile") prof_frames = 200;
            if (dc == "sample") platform::sample_start();
            // Reverse engineering (desktop): the whole guest memory to a file,
            // with libapp.so's base in its name.
            if (dc.rfind("state_check", 0) == 0) game::states::debug_check(dc.c_str() + 11);
            if (dc.rfind("state_save", 0) == 0 || dc.rfind("state_load", 0) == 0) {  // state_save1...
                const int slot = std::atoi(dc.c_str() + 10) - 1;
                const auto r = dc[6] == 's' ? game::states::save(slot) : game::states::load(slot);
                LOGI("debug: %s: %s", dc.c_str(), game::states::result_text(r));
            }
            if (dc.rfind("memdump", 0) == 0) {
                elf::Module* app = elf::find("libapp.so");
                char name[160];
                std::snprintf(name, sizeof name, "%s/%s_%08X.bin", game::paths::root().c_str(), dc.c_str(),
                              app ? app->base : 0);
                if (FILE* df = std::fopen(name, "wb")) {
                    // 1 MiB at a time; parts that cannot be read (not mapped) as zeros.
                    static std::vector<u8> zeros(1 << 20);
                    setvbuf(df, nullptr, _IONBF, 0);
                    for (u64 a = 0; a < mem::g_size; a += 1 << 20) {
                        const size_t n = (size_t)std::min<u64>(1 << 20, mem::g_size - a);
                        if (std::fwrite(mem::g_base + a, 1, n, df) != n) {
                            std::clearerr(df);
                            std::fseek(df, (long)a, SEEK_SET);
                            std::fwrite(zeros.data(), 1, n, df);
                        }
                    }
                    std::fclose(df);
                    LOGI("memdump: %s", name);
                }
            }
            // Graphics options for comparisons: "cmd af<N>" (texture filtering), "cmd aa<N>" (anti-aliasing).
            if (dc.size() > 2 && (dc.rfind("af", 0) == 0 || dc.rfind("aa", 0) == 0)) {
                const int n = std::atoi(dc.c_str() + 2);
                if (dc[1] == 'f') game::prefs::get().anisotropy = std::max(1, n);
                else game::prefs::get().msaa = n > 1 ? n : 0;
                game::perf::apply();
            }
        }
        if (hle::gl_fbtrace_left() > 0) { LOGI("fb: ---- swap ----"); hle::gl_fbtrace(hle::gl_fbtrace_left() - 1); }
        // Screenshots (desktop): of the finished frame, before the swap.
        if (std::string shot = platform::take_pending_screenshot(); !shot.empty()) {
            hle::glq::sync([&] { platform::gl_screenshot(shot); });
            LOGI("control: frame %d -> %s", frame, shot.c_str());
        }
        // Desktop: NFSMW_SHOT_RANGE=<from>:<to> limits --screenshot-every to those frames.
        static const std::pair<int, int> shot_range = [] {
            int a = 0, b = 1 << 30;
            if (const char* e = std::getenv("NFSMW_SHOT_RANGE")) std::sscanf(e, "%d:%d", &a, &b);
            return std::make_pair(a, b);
        }();
        hle::record_clock_frame();
        if (S.screenshot_every && frame % S.screenshot_every == 0 && frame >= shot_range.first &&
            frame <= shot_range.second) {
            char path[256];
            std::snprintf(path, sizeof path, "%s/frame_%05d.png", S.screenshot_dir.c_str(), frame);
            hle::glq::sync([&] { platform::gl_screenshot(path); });
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            LOGI("frame %d (%.1f fps avg, %llu GL calls, heap %.1f MiB) -> %s", frame, frame / secs,
                 (unsigned long long)hle::gl_call_count(), mem::heap_bytes_in_use() / 1048576.0, path);
        }
        hle::glq::swap(&platform::gl_swap);  // on the GL thread when threaded
        game::graphics_api::frame(started);  // deko3d's start check; a GPU error
        game::update::frame();
        if (game::update::restart_requested()) {
            LOGI("update: closing to start the new version");
            break;
        }
        if (!S.screenshot_every && frame % 500 == 0) {
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            LOGI("frame %d at %.1f s", frame, secs);
        }
        static const int dump_every = std::getenv("NFSMW_DUMP_EVERY") ? std::atoi(std::getenv("NFSMW_DUMP_EVERY")) : 0;
        if (dump_every && frame % dump_every == 0) cpu::dump_threads();
        game::perf::frame_end();  // frame-rate limit, statistics
        if (platform::gl_should_close()) break;
    }
    cpu::dump_threads();
    LOGI("network calls refused during this run: %u", hle::blocked_network_attempts());
    LOGI("done");
    jit_cache::save();
    game::update::start_next();  // after an update: the homebrew loader starts the new .nro
    logging::close();
    std::fflush(nullptr);
    std::_Exit(0);
}
