// The CPU clock "Auto" (0.4.0): the lowest of the console's CPU clocks that
// holds the frame rate, found while the game runs instead of a fixed overclock.
//
// Every half second perf.cpp hands over what the frames of that half second
// cost: how many there were, how many came late (over 1.25 times the frame
// budget), and the busiest CPU thread's work per frame (the game's thread, or
// the GL thread) at the clock in use. Then:
//  - frames came late while that thread was near the budget: one clock up at
//    once (the CPU held the frame rate back);
//  - frames came late with the CPU far from the budget: the clock stays (the
//    GPU or a load held it back, and more CPU would not help);
//  - several calm windows in a row (no late frame, and the work would still fit
//    in 75% of the budget at the next clock down): one clock down;
//  - a clock that had to be raised again soon after going down is kept longer
//    each time (no back and forth).
// Only arithmetic on the numbers given, so tools/tests/clock_governor_test.cpp
// checks it on a computer.
#pragma once

#include <algorithm>
#include <cstdint>

namespace game::perf {

class ClockGovernor {
public:
    // The CPU clocks of Nintendo's own performance profiles, in kHz.
    static constexpr int kSteps = 5;
    static constexpr uint32_t kKhz[kSteps] = {1020000, 1224000, 1428000, 1581000, 1785000};

    // The step to start at (0: 1020 MHz, the console's own clock).
    explicit ClockGovernor(int start = 0) : step_(std::clamp(start, 0, kSteps - 1)) {}

    // One window (about half a second) of frames. Returns true when the step changed.
    bool Window(int frames, int late, double busiest_ms, double budget_ms) {
        windows_++;
        if (frames <= 0 || budget_ms <= 0) return false;
        const bool cpu_near_limit = busiest_ms > 0.80 * budget_ms;
        if ((late >= 2 && cpu_near_limit) || busiest_ms > 0.95 * budget_ms) {
            calm_ = 0;
            if (step_ == kSteps - 1) return false;
            // up soon after coming down: that clock does not hold here, wait longer before the next try
            if (windows_ - last_down_ < 16) need_calm_ = std::min(need_calm_ * 2, kMaxCalm);
            step_++;
            ups_++;
            return true;
        }
        if (late > 0) {
            calm_ = 0;
            return false;
        }
        if (step_ == 0) return false;
        const double at_lower = busiest_ms * double(kKhz[step_]) / double(kKhz[step_ - 1]);
        if (at_lower >= 0.75 * budget_ms) {
            calm_ = 0;
            return false;
        }
        if (++calm_ < need_calm_) return false;
        calm_ = 0;
        step_--;
        downs_++;
        last_down_ = windows_;
        return true;
    }

    int step() const { return step_; }
    uint32_t khz() const { return kKhz[step_]; }
    int ups() const { return ups_; }
    int downs() const { return downs_; }

private:
    static constexpr int kMaxCalm = 120;  // windows: a minute
    int step_ = 0;
    int calm_ = 0, need_calm_ = 8;  // calm windows before a step down: 4 s at first
    long windows_ = 0, last_down_ = -1000;
    int ups_ = 0, downs_ = 0;
};

}  // namespace game::perf
