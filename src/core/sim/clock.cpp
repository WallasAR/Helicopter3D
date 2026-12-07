#include "core/sim/clock.hpp"

#include <algorithm>

namespace h3d {

int FixedStepClock::advance(float frame_dt) {
    // Clamp negative or huge frame spikes (e.g. debugger pause or tab backgrounding).
    const float clamped_dt = std::clamp(frame_dt, 0.0f, step_dt_ * static_cast<float>(max_steps_));
    accumulator_ += clamped_dt;

    int steps = 0;
    while (accumulator_ >= step_dt_ && steps < max_steps_) {
        accumulator_ -= step_dt_;
        ++steps;
        ++total_ticks_;
    }

    if (steps == max_steps_ && accumulator_ >= step_dt_) {
        accumulator_ = 0.0f;
    }

    return steps;
}

void FixedStepClock::reset() {
    accumulator_ = 0.0f;
    total_ticks_ = 0;
}

} // namespace h3d
