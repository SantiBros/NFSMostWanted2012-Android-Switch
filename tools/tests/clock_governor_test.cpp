// Tests for src/game/clock_governor.h (the CPU clock "Auto", 0.4.0) with made-up scenes: how much CPU work a frame
// needs at 1020 MHz, the work shrinking with the clock as the game's does.
// Build and run on a PC:
//   g++ -O2 -std=c++17 -I src tools/tests/clock_governor_test.cpp -o /tmp/clock_governor_test && /tmp/clock_governor_test
#include <cstdio>
#include <string>

#include "game/clock_governor.h"

using game::perf::ClockGovernor;

namespace {
int g_failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) g_failed++;
}

constexpr double kBudget = 1000.0 / 30;

struct Run {
    int late_windows = 0, changes = 0;
    double last_ms = 0;
};
// `windows` half seconds of a scene whose frames need work_1020 ms of the busiest thread at 1020 MHz; gpu_ms: the
// GPU's time per frame (frames come late when it is over the budget, whatever the CPU clock).
Run Scene(ClockGovernor& g, double work_1020, int windows, double gpu_ms = 0) {
    Run r;
    for (int w = 0; w < windows; w++) {
        const double work = work_1020 * 1020000.0 / g.khz();
        const double frame = std::max({work, gpu_ms, kBudget});
        const int frames = int(500 / frame);
        const int late = frame > 1.25 * kBudget ? frames : (work > kBudget * 1.02 ? frames / 3 : 0);
        if (late) r.late_windows++;
        if (g.Window(frames, late, work, kBudget)) r.changes++;
        r.last_ms = work;
    }
    return r;
}
}  // namespace

int main() {
    {
        ClockGovernor g;
        Run r = Scene(g, 20, 120);
        Check(g.khz() == 1020000 && r.changes == 0, "a light scene stays at 1020 MHz");
    }
    {
        ClockGovernor g;
        Run r = Scene(g, 38, 120);
        Check(g.khz() == 1224000 || g.khz() == 1428000, "38 ms at 1020 MHz: 1224 or 1428 MHz, not more (" + std::to_string(g.khz() / 1000) + ")");
        Check(r.late_windows <= 3, "late only while it found the clock (" + std::to_string(r.late_windows) + " windows)");
        Run r2 = Scene(g, 38, 600);
        Check(r2.late_windows <= 3 && r2.changes <= 4, "then steady for five minutes (" + std::to_string(r2.changes) + " changes, " +
                                                          std::to_string(r2.late_windows) + " late windows)");
    }
    {
        ClockGovernor g;
        Scene(g, 55, 60);
        Check(g.khz() == 1785000, "55 ms at 1020 MHz needs 1785 MHz (" + std::to_string(g.khz() / 1000) + ")");
        Scene(g, 18, 200);
        Check(g.khz() == 1020000, "back to 1020 MHz when the scene is light again (" + std::to_string(g.khz() / 1000) + ")");
    }
    {
        ClockGovernor g;
        Run r = Scene(g, 15, 120, 45);
        Check(g.khz() == 1020000 && r.changes == 0, "frames late because of the GPU: the CPU clock stays");
    }
    {
        // a scene right at the edge of 1224 MHz: no back and forth every few seconds
        ClockGovernor g;
        Run r = Scene(g, 33, 1200);
        Check(r.changes <= 12, "at the edge of a clock: " + std::to_string(r.changes) + " changes in ten minutes");
        Check(g.khz() <= 1428000, "and no more than one step above what it needs (" + std::to_string(g.khz() / 1000) + ")");
    }
    std::printf("%s\n", g_failed ? "SOME TESTS FAILED" : "all tests passed");
    return g_failed ? 1 : 0;
}
