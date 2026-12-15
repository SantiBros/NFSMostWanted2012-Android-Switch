#include "game/setting_item.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "core/common.h"
#include "game/motion.h"
#include "game/overlay.h"
#include "game/perf.h"
#include "game/rumble.h"

namespace game::setting {

using prefs::Values;

int value(const Item& it) {
    const Values& v = prefs::get();
    if (it.field_int) return v.*it.field_int;
    if (it.field_bool) return (v.*it.field_bool) ? 1 : 0;
    if (it.field_float) return (int)std::lround(v.*it.field_float);
    return 0;
}

int current_index(const Item& it) {
    const int v = value(it);
    for (size_t i = 0; i < it.choices.size(); i++)
        if (it.choices[i].value == v) return (int)i;
    return -1;
}

int recommended_index(const Item& it) {
    const Values d = prefs::defaults();
    const int v = it.field_int    ? d.*it.field_int
                  : it.field_bool ? (d.*it.field_bool ? 1 : 0)
                  : it.field_float ? (int)std::lround(d.*it.field_float)
                                   : 0;
    for (size_t i = 0; i < it.choices.size(); i++)
        if (it.choices[i].value == v) return (int)i;
    return -1;
}

std::string value_text(const Item& it, const std::string& degrees) {
    const int i = current_index(it);
    if (i >= 0) return it.choices[i].text;
    const int v = value(it);
    if (it.field_int == &Values::scene_scale || it.field_int == &Values::sound_volume) return std::to_string(v) + "%";
    if (it.field_float) return std::to_string(v) + " " + degrees;
    if (it.field_int == &Values::cpu_khz || it.field_int == &Values::gpu_khz || it.field_int == &Values::mem_khz)
        return mhz_text(v);
    return std::to_string(v);
}

void set_index(const Item& it, int index, const char* menu) {
    if (it.kind != Kind::Setting || it.choices.empty()) return;
    index = std::clamp(index, 0, (int)it.choices.size() - 1);
    const int v = it.choices[index].value;
    Values& vals = prefs::get();
    // Choosing deko3d again (from "deko3d (OpenGL now)" via OpenGL, or by hand) gives it another try.
    if (it.field_int == &Values::graphics_api && vals.graphics_api != v) vals.deko3d_failed = false;
    if (it.field_int) vals.*it.field_int = v;
    if (it.field_bool) vals.*it.field_bool = v != 0;
    if (it.field_float) vals.*it.field_float = (float)v;
    LOGI("%s: %s = %s", menu, it.label.c_str(), it.choices[index].text.c_str());
    prefs::save();
    if (it.field_bool == &Values::gyro_steering || it.field_float == &Values::gyro_max_angle ||
        it.field_bool == &Values::gyro_invert)
        motion::reset();
    if (!it.restart) perf::apply();
    if (it.field_int == &Values::vibration) rumble::test_pulse();  // feel the new strength
}

void step(const Item& it, int dir, bool wrap, const char* menu) {
    if (it.kind != Kind::Setting || it.choices.empty()) return;
    const int n = (int)it.choices.size();
    int i = current_index(it);
    if (i < 0) i = dir > 0 ? -1 : n;
    int j = i + dir;
    if (wrap) j = (j % n + n) % n;
    else j = std::clamp(j, 0, n - 1);
    if (j != i) set_index(it, j, menu);
}

std::string mhz_text(int khz) {
    char b[32];
    if (khz % 1000) std::snprintf(b, sizeof b, "%.1f MHz", khz / 1000.0);
    else std::snprintf(b, sizeof b, "%d MHz", khz / 1000);
    return b;
}

std::string fmt(const char* f, ...) {
    char b[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(b, sizeof b, f, ap);
    va_end(ap);
    return b;
}

std::vector<std::string> wrap(const std::string& s, float px, float width) {
    std::vector<std::string> lines;
    std::string cur;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        const std::string word = s.substr(i, j - i);
        const std::string trial = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && overlay::text_width(trial, px) > width) {
            lines.push_back(cur);
            cur = word;
        } else {
            cur = trial;
        }
        i = j + 1;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

}  // namespace game::setting
