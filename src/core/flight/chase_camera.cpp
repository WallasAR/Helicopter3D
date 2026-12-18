#include "core/flight/chase_camera.hpp"

#include <algorithm>
#include <cmath>
#include <glm/trigonometric.hpp>

namespace h3d {

namespace {

float wrap_deg_360(float deg) {
    deg = std::fmod(deg, 360.0f);
    if (deg < 0.0f) {
        deg += 360.0f;
    }
    return deg;
}

glm::vec3 compute_aim_fwd(float yaw_deg, float pitch_deg) {
    const float y_rad = glm::radians(yaw_deg);
    const float p_rad = glm::radians(pitch_deg);
    const float cp = std::cos(p_rad);
    return {std::sin(y_rad) * cp, std::sin(p_rad), -std::cos(y_rad) * cp};
}

glm::vec3 desired_anchor(const HelicopterState& target) {
    return target.pos + glm::vec3(0.0f, 1.85f, 0.0f);
}

glm::vec3 desired_cam_pos(const HelicopterState& target, float aim_yaw_deg, float aim_pitch_deg,
                          float zoom_m) {
    const glm::vec3 fwd = compute_aim_fwd(aim_yaw_deg, aim_pitch_deg);
    return desired_anchor(target) - fwd * zoom_m;
}

glm::vec3 desired_look_pos(const HelicopterState& target, float aim_yaw_deg, float aim_pitch_deg) {
    const glm::vec3 fwd = compute_aim_fwd(aim_yaw_deg, aim_pitch_deg);
    return desired_anchor(target) + fwd * 32.0f;
}

} // namespace

void ChaseCamera::reset(const HelicopterState& target) {
    aim_yaw_deg_ = wrap_deg_360(target.yaw_deg);
    aim_pitch_deg_ = -10.0f;
    zoom_m_ = 10.5f;
    shake_trauma_ = 0.0f;
    shake_phase_ = 0.0f;
    prev_shake_ = glm::vec3(0.0f);
    curr_shake_ = glm::vec3(0.0f);
    curr_pos_ = desired_cam_pos(target, aim_yaw_deg_, aim_pitch_deg_, zoom_m_);
    prev_pos_ = curr_pos_;
    curr_look_ = desired_look_pos(target, aim_yaw_deg_, aim_pitch_deg_);
    prev_look_ = curr_look_;
}

void ChaseCamera::add_shake(float trauma) {
    if (trauma > 0.0f) {
        shake_trauma_ = std::min(1.0f, shake_trauma_ + trauma);
    }
}

void ChaseCamera::apply_mouse_delta(float orbit_deg, float pitch_deg, float zoom_m) {
    aim_yaw_deg_ = wrap_deg_360(aim_yaw_deg_ + orbit_deg);
    aim_pitch_deg_ = std::clamp(aim_pitch_deg_ + pitch_deg, -45.0f, 32.0f);
    zoom_m_ = std::clamp(zoom_m_ + zoom_m, 5.5f, 18.0f);
}

void ChaseCamera::step(float dt, const HelicopterState& target, float orbit_input,
                       float pitch_input, float zoom_input) {
    prev_pos_ = curr_pos_;
    prev_look_ = curr_look_;
    prev_shake_ = curr_shake_;

    aim_yaw_deg_ = wrap_deg_360(aim_yaw_deg_ + orbit_input * 90.0f * dt);
    aim_pitch_deg_ = std::clamp(aim_pitch_deg_ + pitch_input * 45.0f * dt, -45.0f, 32.0f);
    zoom_m_ = std::clamp(zoom_m_ + zoom_input * 8.0f * dt, 5.5f, 18.0f);

    const glm::vec3 goal_pos = desired_cam_pos(target, aim_yaw_deg_, aim_pitch_deg_, zoom_m_);
    const glm::vec3 goal_look = desired_look_pos(target, aim_yaw_deg_, aim_pitch_deg_);

    const float pos_blend = 1.0f - std::exp(-14.0f * dt);
    const float look_blend = 1.0f - std::exp(-22.0f * dt);

    curr_pos_ += (goal_pos - curr_pos_) * pos_blend;
    curr_look_ += (goal_look - curr_look_) * look_blend;

    if (shake_trauma_ > 0.001f) {
        shake_phase_ += dt * 42.0f;
        const float mag = shake_trauma_ * shake_trauma_ * 0.45f;
        curr_shake_.x = std::sin(shake_phase_ * 1.13f) * mag;
        curr_shake_.y = std::cos(shake_phase_ * 1.47f) * mag * 0.8f;
        curr_shake_.z = std::sin(shake_phase_ * 0.89f + 1.3f) * mag * 0.6f;
        shake_trauma_ = std::max(0.0f, shake_trauma_ - dt * 1.85f);
    } else {
        shake_trauma_ = 0.0f;
        curr_shake_ = glm::vec3(0.0f);
    }
}

glm::vec3 ChaseCamera::aim_forward() const {
    return compute_aim_fwd(aim_yaw_deg_, aim_pitch_deg_);
}

glm::vec3 ChaseCamera::position(float alpha) const {
    const float t = std::clamp(alpha, 0.0f, 1.0f);
    return (prev_pos_ + (curr_pos_ - prev_pos_) * t) +
           (prev_shake_ + (curr_shake_ - prev_shake_) * t);
}

glm::vec3 ChaseCamera::look_target(float alpha) const {
    const float t = std::clamp(alpha, 0.0f, 1.0f);
    return (prev_look_ + (curr_look_ - prev_look_) * t) +
           (prev_shake_ + (curr_shake_ - prev_shake_) * t) * 0.55f;
}

} // namespace h3d
