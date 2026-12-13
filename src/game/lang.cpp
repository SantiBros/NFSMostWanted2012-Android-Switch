#include "game/lang.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "game/paths.h"

namespace game::lang {

namespace {
std::mutex g_mutex;
bool g_spanish = false;
std::chrono::steady_clock::time_point g_next{};
}  // namespace

bool spanish() {
    std::lock_guard lk(g_mutex);
    const auto now = std::chrono::steady_clock::now();
    if (now < g_next) return g_spanish;
    g_next = now + std::chrono::seconds(2);  // the player may change it in the game's settings
    // The game writes its language as a length (2 bytes) and the code: "es", "en", "fr"...
    if (FILE* f = std::fopen((paths::settings_dir() + "/locale").c_str(), "rb")) {
        char b[16] = {};
        const size_t n = std::fread(b, 1, sizeof b - 1, f);
        std::fclose(f);
        if (n >= 4) g_spanish = std::strncmp(b + 2, "es", 2) == 0;
    }
    return g_spanish;
}

}  // namespace game::lang
