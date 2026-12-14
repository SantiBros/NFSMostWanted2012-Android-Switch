#include "game/prefs.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "core/common.h"
#include "game/paths.h"
#include "platform/platform.h"

namespace game::prefs {

namespace {
Values g_values;
Values g_startup;

bool parse_bool(const char* v) {
    return !std::strcmp(v, "on") || !std::strcmp(v, "1") || !std::strcmp(v, "true") || !std::strcmp(v, "yes");
}

// "1785" / "460.8" (MHz) -> kHz; "stock" -> kClockStock; "auto" -> kClockAuto.
int parse_clock(const char* v, bool allow_auto) {
    if (!std::strcmp(v, "stock") || !std::strcmp(v, "0")) return kClockStock;
    if (!std::strcmp(v, "auto")) return allow_auto ? kClockAuto : kClockStock;
    double mhz = std::atof(v);
    if (mhz < 50 || mhz > 3000) return allow_auto ? kClockAuto : kClockStock;
    return (int)std::lround(mhz * 1000);
}

std::string clock_text(int khz) {
    if (khz == kClockStock) return "stock";
    if (khz == kClockAuto) return "auto";
    char b[32];
    if (khz % 1000) std::snprintf(b, sizeof b, "%.1f", khz / 1000.0);
    else std::snprintf(b, sizeof b, "%d", khz / 1000);
    return b;
}

const char* quality_text(int q) {
    switch (q) {
    case kQualityHighest: return "highest";
    case kQualityHigh: return "high";
    case kQualityLow: return "low";
    default: return "medium";
    }
}

int parse_quality(const char* v) {
    if (!std::strcmp(v, "highest")) return kQualityHighest;
    if (!std::strcmp(v, "high")) return kQualityHigh;
    if (!std::strcmp(v, "medium")) return kQualityMedium;
    if (!std::strcmp(v, "low")) return kQualityLow;
    return kQualityMedium;
}

// Hand-edited clock values are snapped to the rates the console uses.
int snap(int khz, std::initializer_list<int> allowed) {
    if (khz <= 0) return khz;  // stock / auto
    int best = *allowed.begin();
    for (int a : allowed)
        if (std::abs(a - khz) < std::abs(best - khz)) best = a;
    return best;
}

// "off" / "4x"
std::string times_text(int n) { return n > 1 ? std::to_string(n) + "x" : "off"; }
int parse_times(const char* v, std::initializer_list<int> allowed) {
    const int n = std::atoi(v);  // "4x" -> 4, "off" -> 0
    int best = 0;
    for (int a : allowed)
        if (a <= n) best = a;
    return best > 1 ? best : (allowed.size() && *allowed.begin() == 1 ? 1 : 0);
}
const char* effects_text(int e) { return e == kEffectsHigh ? "high" : e == kEffectsHighest ? "highest" : "off"; }
int parse_effects(const char* v) {
    if (!std::strcmp(v, "high")) return kEffectsHigh;
    if (!std::strcmp(v, "highest")) return kEffectsHighest;
    return kEffectsGame;
}
const char* vibration_text(int v) {
    return v == kVibrationOff ? "off" : v == kVibrationLow ? "low" : v == kVibrationStrong ? "strong" : "normal";
}
int parse_vibration(const char* v) {
    if (!std::strcmp(v, "off")) return kVibrationOff;
    if (!std::strcmp(v, "low")) return kVibrationLow;
    if (!std::strcmp(v, "strong")) return kVibrationStrong;
    return kVibrationNormal;
}
const char* music_text(int m) { return m == 0 ? "off" : m == 2 ? "only" : "mix"; }
int parse_music(const char* v) {
    if (!std::strcmp(v, "off")) return 0;
    if (!std::strcmp(v, "only")) return 2;
    return 1;
}
const char* overlay_text(int o) { return o == kOverlayFps ? "fps" : o == kOverlayFull ? "full" : "off"; }
int parse_overlay(const char* v) {
    if (!std::strcmp(v, "fps")) return kOverlayFps;
    if (!std::strcmp(v, "full")) return kOverlayFull;
    return kOverlayOff;
}
}  // namespace

Values& get() { return g_values; }
const Values& at_startup() { return g_startup; }
Values defaults() { return Values{}; }
std::string path() { return paths::settings_file(); }

void save() {
    const Values& v = g_values;
    FILE* f = std::fopen(path().c_str(), "wb");
    if (!f) {
        LOGW("settings: cannot write %s", path().c_str());
        return;
    }
    std::fprintf(f,
                 "# NFS Most Wanted 2012 loader settings\n"
                 "\n"
                 "# Gyro steering: tilt the console (or controller) like a steering wheel.\n"
                 "# Also switched on/off in the game: Options > Controls > TILT TO STEER.\n"
                 "gyro_steering=%s\n"
                 "# Tilt in degrees for full steering lock (smaller = more sensitive), 10-60.\n"
                 "gyro_max_angle=%.0f\n"
                 "# Set to on if the car steers the wrong way.\n"
                 "gyro_invert=%s\n"
                 "\n"
                 "# Performance. These are also in the debug menu: hold ZL + ZR and press Minus.\n"
                 "# Frame rate limit: 30, 60 or off. The game is made for 30.\n"
                 "fps_limit=%s\n"
                 "# Wait for the screen refresh before showing a frame (no tearing).\n"
                 "vsync=%s\n"
                 "# Resolution of the 3D scene in races, in percent of the screen (50-100).\n"
                 "# Menus and the race HUD always use the full resolution.\n"
                 "scene_resolution=%d\n"
                 "# The game's detail level: highest, high, medium (recommended) or low.\n"
                 "# Takes effect the next time the game starts.\n"
                 "quality=%s\n"
                 "# Switch clocks in MHz, or stock (the console's normal clocks).\n"
                 "# cpu_clock: auto (recommended: the console's own 1020 while that holds 30 FPS,\n"
                 "# one step higher only while the game needs it), or 1020, 1224, 1428, 1581, 1785.\n"
                 "# gpu_clock: auto (460.8 handheld, stock docked), 307.2, 384, 460.8, 614.4 or 768.\n"
                 "# mem_clock: 1331.2 or 1600.\n"
                 "cpu_clock=%s\n"
                 "gpu_clock=%s\n"
                 "mem_clock=%s\n"
                 "# Faster loading: the CPU runs at 1785 MHz while the game loads (loading screens,\n"
                 "# a car in the garage), as official Switch games do, then goes back to cpu_clock.\n"
                 "loading_boost=%s\n"
                 "# Anisotropic filtering: sharper textures seen at a slant (roads, walls):\n"
                 "# off, 2x, 4x, 8x or 16x. (Called texture_filtering in 0.3.1.)\n"
                 "anisotropic_filtering=%s\n"
                 "# Smoother edges (multisample anti-aliasing): off, 2x or 4x. Costs GPU time.\n"
                 "anti_aliasing=%s\n"
                 "# Effects the game gives only fast phones (fog, wet roads, car reflections,\n"
                 "# particles...), added to detail level Medium: off, high or highest (next start).\n"
                 "phone_effects=%s\n"
                 "# Frame rate counter: off, fps or full.\n"
                 "overlay=%s\n"
                 "\n"
                 "# Vibration (rumble) in races: crashes, takedowns, nitro. off, low, normal or strong.\n"
                 "vibration=%s\n"
                 "\n"
                 "# Sound volume in percent (50-100): the volume of the game's sound mix. The game\n"
                 "# mixes so loud that loud moments are cut off (a harsh crackle); a lower value\n"
                 "# leaves room for them. Turn the console's volume up instead.\n"
                 "sound_volume=%d\n"
                 "\n"
                 "# Your own songs in the races: MP3 or FLAC files in the music folder beside the\n"
                 "# .nro. mix (with the game's songs), only (instead of them) or off (next start).\n"
                 "custom_music=%s\n"
                 "# A notice at the top of the screen when an achievement unlocks: on or off.\n"
                 "achievement_notices=%s\n"
                 "\n"
                 "# Graphics API: deko3d (the Switch's own; less CPU work per frame) or opengl\n"
                 "# (Mesa, the port's API before 0.5.0). Hold ZL while the port starts for OpenGL\n"
                 "# that time only (next start).\n"
                 "graphics_api=%s\n"
                 "# yes when a start on deko3d stopped before the game had drawn for half a minute,\n"
                 "# or deko3d reported a GPU error: OpenGL is used until deko3d is chosen again.\n"
                 "deko3d_failed=%s\n"
                 "# Run the game's graphics calls on their own CPU core (next start).\n"
                 "gl_thread=%s\n"
                 "# Remember which parts of the game's code were translated for the Switch's CPU\n"
                 "# (in cache/) and translate them ahead of time in later sessions: faster\n"
                 "# loading, fewer stutters when something happens for the first time (next start).\n"
                 "jit_cache=%s\n"
                 "# Switch: translated game code reads and writes its memory directly instead of\n"
                 "# through a lookup table (faster). Turn off if the game crashes (next start).\n"
                 "direct_memory=%s\n",
                 v.gyro_steering ? "on" : "off", v.gyro_max_angle, v.gyro_invert ? "on" : "off",
                 v.fps_limit ? std::to_string(v.fps_limit).c_str() : "off", v.vsync ? "on" : "off", v.scene_scale,
                 quality_text(v.quality), clock_text(v.cpu_khz).c_str(), clock_text(v.gpu_khz).c_str(),
                 clock_text(v.mem_khz).c_str(), v.loading_boost ? "on" : "off", times_text(v.anisotropy).c_str(),
                 times_text(v.msaa).c_str(), effects_text(v.effects), overlay_text(v.overlay), vibration_text(v.vibration), v.sound_volume,
                 music_text(v.custom_music), v.achievement_notices ? "on" : "off",
                 v.graphics_api == kApiOpenGL ? "opengl" : "deko3d", v.deko3d_failed ? "yes" : "no",
                 v.gl_thread ? "on" : "off", v.jit_cache ? "on" : "off",
                 v.direct_memory ? "on" : "off");
    std::fclose(f);
}

void load() {
    Values& v = g_values;
    v = Values{};
    FILE* f = std::fopen(path().c_str(), "rb");
    if (!f) {
        save();  // write the defaults so the file can be edited
        g_startup = v;
        return;
    }
    bool has_perf = false, has_sound = false, has_jit = false, has_boost = false, has_gfx = false, has_032 = false,
         has_040 = false, has_050 = false;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        char key[64] = {}, val[64] = {};
        if (line[0] == '#' || std::sscanf(line, " %63[^= ] = %63s", key, val) != 2) continue;
        if (!std::strcmp(key, "gyro_steering")) v.gyro_steering = parse_bool(val);
        else if (!std::strcmp(key, "gyro_max_angle")) v.gyro_max_angle = std::clamp((float)std::atof(val), 10.f, 60.f);
        else if (!std::strcmp(key, "gyro_invert")) v.gyro_invert = parse_bool(val);
        else if (!std::strcmp(key, "fps_limit")) {
            int n = std::atoi(val);
            v.fps_limit = n >= 45 ? 60 : n > 0 ? 30 : 0;
            has_perf = true;
        } else if (!std::strcmp(key, "vsync")) v.vsync = parse_bool(val);
        else if (!std::strcmp(key, "scene_resolution")) v.scene_scale = std::clamp(std::atoi(val), 50, 100);
        else if (!std::strcmp(key, "quality")) v.quality = parse_quality(val);
        else if (!std::strcmp(key, "cpu_clock")) v.cpu_khz = parse_clock(val, true);
        else if (!std::strcmp(key, "gpu_clock")) v.gpu_khz = parse_clock(val, true);
        else if (!std::strcmp(key, "mem_clock")) v.mem_khz = parse_clock(val, false);
        else if (!std::strcmp(key, "loading_boost")) {
            v.loading_boost = parse_bool(val);
            has_boost = true;
        }
        else if (!std::strcmp(key, "anisotropic_filtering") || !std::strcmp(key, "texture_filtering")) {
            v.anisotropy = parse_times(val, {1, 2, 4, 8, 16});
            has_gfx = true;
            has_032 = has_032 || !std::strcmp(key, "anisotropic_filtering");
        }
        else if (!std::strcmp(key, "anti_aliasing")) v.msaa = parse_times(val, {0, 2, 4});
        else if (!std::strcmp(key, "phone_effects")) v.effects = parse_effects(val);
        else if (!std::strcmp(key, "overlay")) v.overlay = parse_overlay(val);
        else if (!std::strcmp(key, "vibration")) v.vibration = parse_vibration(val);
        else if (!std::strcmp(key, "sound_volume")) {
            v.sound_volume = std::clamp(std::atoi(val), 50, 100);
            has_sound = true;
        }
        else if (!std::strcmp(key, "custom_music")) {
            v.custom_music = parse_music(val);
            has_040 = true;
        }
        else if (!std::strcmp(key, "achievement_notices")) v.achievement_notices = parse_bool(val);
        else if (!std::strcmp(key, "graphics_api")) {
            v.graphics_api = !std::strcmp(val, "opengl") || !std::strcmp(val, "gl") ? kApiOpenGL : kApiDeko3d;
            has_050 = true;
        }
        else if (!std::strcmp(key, "deko3d_failed")) v.deko3d_failed = parse_bool(val);
        else if (!std::strcmp(key, "gl_thread")) v.gl_thread = parse_bool(val);
        else if (!std::strcmp(key, "jit_cache")) {
            v.jit_cache = parse_bool(val);
            has_jit = true;
        }
        else if (!std::strcmp(key, "direct_memory")) v.direct_memory = parse_bool(val);
    }
    std::fclose(f);
    v.cpu_khz = snap(v.cpu_khz, {1020000, 1224000, 1428000, 1581000, 1785000});
    v.gpu_khz = snap(v.gpu_khz, {307200, 384000, 460800, 614400, 768000});
    v.mem_khz = snap(v.mem_khz, {1331200, 1600000});
    if (!has_050 && v.cpu_khz == kClockStock) {
        // stock was the default before 0.5.0: auto starts there and goes higher only when the game needs it
        v.cpu_khz = kClockAuto;
        LOGI("settings: CPU clock stock -> auto (0.5.0's default; a fixed clock can still be chosen)");
    }
    if (!has_perf || !has_sound || !has_jit || !has_boost || !has_gfx || !has_032 || !has_040 || !has_050) save();  // older file: add the settings it does not have yet
    g_startup = v;
    LOGI("settings: fps limit %s, vsync %s, 3D resolution %d%%, quality %s, clocks cpu %s gpu %s mem %s, loading boost "
         "%s, anisotropic filtering %s, anti-aliasing %s, phone effects %s, vibration %s, custom music %s, graphics %s%s",
         v.fps_limit ? std::to_string(v.fps_limit).c_str() : "off", v.vsync ? "on" : "off", v.scene_scale,
         quality_text(v.quality), clock_text(v.cpu_khz).c_str(), clock_text(v.gpu_khz).c_str(),
         clock_text(v.mem_khz).c_str(), v.loading_boost ? "on" : "off", times_text(v.anisotropy).c_str(),
         times_text(v.msaa).c_str(), effects_text(v.effects), vibration_text(v.vibration), music_text(v.custom_music),
         v.graphics_api == kApiOpenGL ? "opengl" : "deko3d", v.deko3d_failed ? " (deko3d failed once: OpenGL)" : "");
}

}  // namespace game::prefs
