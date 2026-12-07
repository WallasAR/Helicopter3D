#pragma once

#include "core/math/types.hpp"

#include <cstdint>

namespace h3d {

/// Accumulates real frame delta time and produces a bounded count of fixed simulation ticks.
class FixedStepClock {
  public:
    explicit FixedStepClock(float step_dt = kFixedDt, int max_steps = kMaxCatchupSteps)
        : step_dt_(step_dt), max_steps_(max_steps) {}

    /// Advances the accumulator by frame_dt (seconds) and returns how many fixed steps to run.
    int advance(float frame_dt);

    float step_dt() const {
        return step_dt_;
    }
    float alpha() const {
        return accumulator_ / step_dt_;
    }
    std::uint64_t total_ticks() const {
        return total_ticks_;
    }
    float sim_time_s() const {
        return static_cast<float>(total_ticks_) * step_dt_;
    }

    void reset();

  private:
    float step_dt_ = kFixedDt;
    int max_steps_ = kMaxCatchupSteps;
    float accumulator_ = 0.0f;
    std::uint64_t total_ticks_ = 0;
};

} // namespace h3d
