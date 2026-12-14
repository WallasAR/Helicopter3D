#include "core/flight/chase_camera.hpp"

#include <algorithm>
#include <cmath>
#include <glm/trigonometric.hpp>

namespace h3d {

namespace {

glm::vec3 desired_cam_pos(const HelicopterState& target, float orbit_offset_deg, float zoom_m,
                          float height_offset_m) {
    const float angle_rad = glm::radians(target.yaw_deg + orbit_offset_deg);
    const glm::vec3 behind(-std::sin(angle_rad), 0.0f, std::cos(angle_rad));
    return target.pos + behind * zoom_m + glm::vec3(0.0f, height_offset_m, 0.0f);
}

glm::vec3 desired_look_pos(const HelicopterState& target) {
    const float rad = glm::radians(target.yaw_deg);
    const glm::vec3 ahead(std::sin(rad), 0.0f, -std::cos(rad));
    return target.pos + ahead * 2.5f + glm::vec3(0.0f, 0.9f, 0.0f);
}

} // namespace

void ChaseCamera::reset(const HelicopterState& target) {
    orbit_offset_deg_ = 0.0f;
    height_offset_m_ = 3.8f;
    zoom_m_ = 10.5f;
    shake_trauma_ = 0.0f;
    shake_phase_ = 0.0f;
    prev_shake_ = glm::vec3(0.0f);
    curr_shake_ = glm::vec3(0.0f);
    curr_pos_ = desired_cam_pos(target, orbit_offset_deg_, zoom_m_, height_offset_m_);
    prev_pos_ = curr_pos_;
    curr_look_ = desired_look_pos(target);
    prev_look_ = curr_look_;
}

void ChaseCamera::add_shake(float trauma) {
    if (trauma > 0.0f) {
        shake_trauma_ = std::min(1.0f, shake_trauma_ + trauma);
    }
}

void ChaseCamera::apply_mouse_delta(float orbit_deg, float pitch_m, float zoom_m) {
    orbit_offset_deg_ += orbit_deg;
    height_offset_m_ = std::clamp(height_offset_m_ + pitch_m, 1.2f, 11.0f);
    zoom_m_ = std::clamp(zoom_m_ + zoom_m, 5.5f, 18.0f);
}

void ChaseCamera::step(float dt, const HelicopterState& target, float orbit_input,
                       float pitch_input, float zoom_input) {
    prev_pos_ = curr_pos_;
    prev_look_ = curr_look_;
    prev_shake_ = curr_shake_;

    orbit_offset_deg_ += orbit_input * 90.0f * dt;
    height_offset_m_ = std::clamp(height_offset_m_ + pitch_input * 5.0f * dt, 1.2f, 11.0f);
    zoom_m_ = std::clamp(zoom_m_ + zoom_input * 8.0f * dt, 5.5f, 18.0f);

    const glm::vec3 goal_pos =
        desired_cam_pos(target, orbit_offset_deg_, zoom_m_, height_offset_m_);
    const glm::vec3 goal_look = desired_look_pos(target);

    const float pos_blend = 1.0f - std::exp(-6.5f * dt);
    const float look_blend = 1.0f - std::exp(-10.0f * dt);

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
