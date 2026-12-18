#pragma once

#include "core/flight/tuning.hpp"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace h3d {

struct InputState;

enum class EngineState {
    Off = 0,
    Spooling,
    On,
    Falling,
    Crashed,
};

struct HelicopterState {
    glm::vec3 pos{0.0f, 0.9f, 0.0f};
    glm::vec3 vel{0.0f};
    float yaw_deg = 0.0f;
    float pitch_deg = 0.0f;
    float roll_deg = 0.0f;

    EngineState engine = EngineState::Off;
    float rotor_rpm = 0.0f;      // 0.0 .. 1.0
    float main_rotor_deg = 0.0f; // 0 .. 360
    float tail_rotor_deg = 0.0f; // 0 .. 360

    float agl_m = 0.0f;
    bool grounded = true;
    bool crash_just_triggered = false;
    bool touchdown_just_occurred = false;
    bool fuel_empty_triggered = false;
    float touchdown_vy_mps = 0.0f;
    float touchdown_tilt_deg = 0.0f;
    float fuel = 100.0f;

    float boost_remaining_s = 0.0f;
    float boost_cooldown_s = 0.0f;
    float flare_active_s = 0.0f;
    float flare_cooldown_s = 0.0f;
    glm::vec3 flare_decoy_pos{0.0f};
    bool boost_just_activated = false;
    bool flare_just_deployed = false;
};

/// Pure deterministic fixed-step helicopter flight & engine state simulation.
class HelicopterSim {
  public:
    explicit HelicopterSim(FlightTuning tuning = {}) : tuning_(tuning) {
        reset({0.0f, 0.0f}, 0.0f);
    }

    void set_tuning(const FlightTuning& tuning) {
        tuning_ = tuning;
    }
    const FlightTuning& tuning() const {
        return tuning_;
    }

    void reset(glm::vec2 xz_pos, float yaw_deg, float ground_y = 0.0f);

    /// Advances simulation by one fixed step `dt` given input and local ground elevation.
    void step(float dt, const InputState& input, float ground_y = 0.0f);

    const HelicopterState& state() const {
        return curr_;
    }
    HelicopterState& mutable_state() {
        return curr_;
    }
    const HelicopterState& prev_state() const {
        return prev_;
    }

    /// Returns interpolated render state for alpha in [0, 1].
    HelicopterState interpolated(float alpha) const;

    glm::vec3 forward_xz() const;
    glm::vec3 right_xz() const;

  private:
    FlightTuning tuning_;
    HelicopterState prev_;
    HelicopterState curr_;
};

} // namespace h3d
