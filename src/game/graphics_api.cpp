#include "game/graphics_api.h"

#include <chrono>
#include <cstdio>
#include <string>

#include "core/common.h"
#include "game/paths.h"
#include "game/prefs.h"
#include "platform/platform.h"

namespace game::graphics_api {

namespace {
constexpr double kCheckSeconds = 30;
bool g_checking = false;
bool g_seen_drawing = false;
std::chrono::steady_clock::time_point g_drawing_since;

std::string check_path() { return paths::cache_dir() + "/deko3d.check"; }

bool check_found() {
    FILE* f = std::fopen(check_path().c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    std::remove(check_path().c_str());
    return true;
}

void check_start() {
    if (FILE* f = std::fopen(check_path().c_str(), "wb")) {
        std::fputs("deko3d started; removed once the game has drawn for half a minute. Found at a start: that start "
                   "uses OpenGL (settings.ini, deko3d_failed=yes).\n",
                   f);
        std::fclose(f);
        g_checking = true;
    }
}

void mark_failed(const char* why) {
    auto& v = prefs::get();
    if (!v.deko3d_failed) {
        v.deko3d_failed = true;
        prefs::save();
    }
    LOGW("graphics: %s: OpenGL from the next start, until deko3d is chosen again (debug menu, GRAPHICS > Graphics "
         "API)",
         why);
}
}  // namespace

void choose() {
    const prefs::Values& v = prefs::at_startup();
    platform::GraphicsApi api = v.graphics_api == prefs::kApiOpenGL ? platform::GraphicsApi::kOpenGL
                                                                     : platform::GraphicsApi::kDeko3d;
    if (api == platform::GraphicsApi::kDeko3d) {
        platform::InputState in;
        platform::poll_input(in);
        if (in.buttons & platform::BTN_ZL) {
            api = platform::GraphicsApi::kOpenGL;
            LOGI("graphics: ZL held at start: OpenGL this time");
        } else if (check_found()) {
            mark_failed("the last start on deko3d stopped before the game had drawn for half a minute");
            api = platform::GraphicsApi::kOpenGL;
        } else if (v.deko3d_failed) {
            LOGI("graphics: deko3d failed on an earlier start (settings.ini, deko3d_failed=yes): OpenGL");
            api = platform::GraphicsApi::kOpenGL;
        }
    }
    platform::gl_choose(api, paths::cache_dir() + "/deko3d.cache");
}

void started() {
    LOGI("graphics: %s", platform::gl_info().c_str());
    if (platform::gl_api() == platform::GraphicsApi::kDeko3d) check_start();
}

void frame(bool game_drawing) {
    if (platform::gl_failed()) {
        if (g_checking) std::remove(check_path().c_str());
        g_checking = false;
        mark_failed("deko3d reported a GPU error");
        fatal("The graphics stopped: deko3d, the Switch's graphics API, reported a GPU error. Start the port again: "
              "it uses OpenGL from now on (the debug menu's GRAPHICS > Graphics API can choose deko3d again). "
              "Please report this with log.txt.");
    }
    if (!g_checking || !game_drawing) return;
    const auto now = std::chrono::steady_clock::now();
    if (!g_seen_drawing) {
        g_seen_drawing = true;
        g_drawing_since = now;
    }
    if (std::chrono::duration<double>(now - g_drawing_since).count() < kCheckSeconds) return;
    std::remove(check_path().c_str());
    g_checking = false;
    LOGI("graphics: deko3d drew the game for half a minute: the start check is done");
}

}  // namespace game::graphics_api
