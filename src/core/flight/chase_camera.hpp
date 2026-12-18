#pragma once

#include "core/flight/helicopter.hpp"

#include <glm/vec3.hpp>

namespace h3d {

/// Smoothly damped 3rd-person chase camera with user orbit, zoom, and deterministic trauma shake.
class ChaseCamera {
  public:
    void reset(const HelicopterState& target);
    void step(float dt, const HelicopterState& target, float orbit_input, float pitch_input,
              float zoom_input);
    void apply_mouse_delta(float orbit_deg, float pitch_m, float zoom_m);

    void add_shake(float trauma);

    glm::vec3 position(float alpha) const;
    glm::vec3 look_target(float alpha) const;
    glm::vec3 aim_forward() const;

    float aim_yaw_deg() const {
        return aim_yaw_deg_;
    }
    float aim_pitch_deg() const {
        return aim_pitch_deg_;
    }
    float zoom_distance() const {
        return zoom_m_;
    }

  private:
    glm::vec3 prev_pos_{0.0f, 5.0f, 10.0f};
    glm::vec3 curr_pos_{0.0f, 5.0f, 10.0f};
    glm::vec3 prev_look_{0.0f, 1.5f, 0.0f};
    glm::vec3 curr_look_{0.0f, 1.5f, 0.0f};
    glm::vec3 prev_shake_{0.0f};
    glm::vec3 curr_shake_{0.0f};

    float aim_yaw_deg_ = 0.0f;
    float aim_pitch_deg_ = -10.0f;
    float zoom_m_ = 10.5f;
    float shake_trauma_ = 0.0f;
    float shake_phase_ = 0.0f;
};

} // namespace h3d
