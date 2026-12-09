#include "core/input/touch_controls.hpp"

#include <algorithm>
#include <cmath>

namespace h3d {

namespace {

constexpr glm::vec2 kLeftCenter{40.0f, 138.0f};
constexpr glm::vec2 kRightCenter{280.0f, 138.0f};
constexpr float kStickRadius = 22.0f;

constexpr glm::vec2 kFireCenter{242.0f, 148.0f};
constexpr glm::vec2 kMissileCenter{242.0f, 120.0f};
constexpr glm::vec2 kEngineCenter{280.0f, 98.0f};
constexpr glm::vec2 kPauseCenter{304.0f, 52.0f};

bool inside_circle(glm::vec2 p, glm::vec2 center, float r) {
    const glm::vec2 d = p - center;
    return (d.x * d.x + d.y * d.y) <= (r * r);
}

glm::vec2 normalize_stick(glm::vec2 pos, glm::vec2 center, float radius) {
    glm::vec2 d = (pos - center) / std::max(1.0f, radius);
    const float len = std::hypot(d.x, d.y);
    if (len > 1.0f) {
        d /= len;
    }
    if (len < 0.12f) {
        return {0.0f, 0.0f};
    }
    return d;
}

} // namespace

void TouchControls::reset() {
    slots_.fill(FingerSlot{});
    left_axis_ = {0.0f, 0.0f};
    right_axis_ = {0.0f, 0.0f};
    holding_fire_ = false;
    pending_missile_ = false;
    pending_engine_ = false;
    pending_pause_ = false;
}

void TouchControls::on_finger_down(std::int64_t finger_id, float ui_x, float ui_y) {
    any_touch_seen_ = true;
    const glm::vec2 p(ui_x, ui_y);

    Role role = Role::None;
    if (inside_circle(p, kPauseCenter, 13.0f)) {
        role = Role::PauseBtn;
        pending_pause_ = true;
    } else if (inside_circle(p, kFireCenter, 14.0f)) {
        role = Role::FireBtn;
    } else if (inside_circle(p, kMissileCenter, 14.0f)) {
        role = Role::MissileBtn;
        pending_missile_ = true;
    } else if (inside_circle(p, kEngineCenter, 14.0f)) {
        role = Role::EngineBtn;
        pending_engine_ = true;
    } else if (ui_x < 160.0f) {
        role = Role::LeftStick;
    } else {
        role = Role::RightStick;
    }

    for (auto& s : slots_) {
        if (!s.active) {
            s = FingerSlot{true, finger_id, role, p};
            break;
        }
    }
    recompute_axes();
}

void TouchControls::on_finger_motion(std::int64_t finger_id, float ui_x, float ui_y) {
    for (auto& s : slots_) {
        if (s.active && s.id == finger_id) {
            s.pos = {ui_x, ui_y};
            break;
        }
    }
    recompute_axes();
}

void TouchControls::on_finger_up(std::int64_t finger_id) {
    for (auto& s : slots_) {
        if (s.active && s.id == finger_id) {
            s = FingerSlot{};
            break;
        }
    }
    recompute_axes();
}

void TouchControls::recompute_axes() {
    left_axis_ = {0.0f, 0.0f};
    right_axis_ = {0.0f, 0.0f};
    holding_fire_ = false;

    for (const auto& s : slots_) {
        if (!s.active) {
            continue;
        }
        if (s.role == Role::LeftStick) {
            left_axis_ = normalize_stick(s.pos, kLeftCenter, kStickRadius);
        } else if (s.role == Role::RightStick) {
            right_axis_ = normalize_stick(s.pos, kRightCenter, kStickRadius);
        } else if (s.role == Role::FireBtn) {
            holding_fire_ = true;
        }
    }
}

void TouchControls::apply_to_input(InputState& input) {
    input.move_right = std::clamp(input.move_right + left_axis_.x, -1.0f, 1.0f);
    input.move_forward = std::clamp(input.move_forward - left_axis_.y, -1.0f, 1.0f);
    input.yaw_input = std::clamp(input.yaw_input + right_axis_.x, -1.0f, 1.0f);
    input.collective = std::clamp(input.collective - right_axis_.y, -1.0f, 1.0f);

    if (holding_fire_) {
        input.fire_primary = true;
    }
    if (pending_missile_) {
        input.fire_secondary = true;
        pending_missile_ = false;
    }
    if (pending_engine_) {
        input.toggle_engine = true;
        pending_engine_ = false;
    }
    if (pending_pause_) {
        input.pause_pressed = true;
        pending_pause_ = false;
    }
}

TouchVisualState TouchControls::visual_state(bool show_controls) const {
    TouchVisualState vis{};
    vis.visible = show_controls;
    vis.left_center = kLeftCenter;
    vis.left_knob = left_axis_;
    vis.right_center = kRightCenter;
    vis.right_knob = right_axis_;
    vis.stick_radius = kStickRadius;

    vis.btn_fire.center = kFireCenter;
    vis.btn_fire.pressed = holding_fire_;
    vis.btn_missile.center = kMissileCenter;
    vis.btn_engine.center = kEngineCenter;
    vis.btn_pause.center = kPauseCenter;

    for (const auto& s : slots_) {
        if (!s.active) {
            continue;
        }
        if (s.role == Role::MissileBtn) {
            vis.btn_missile.pressed = true;
        } else if (s.role == Role::EngineBtn) {
            vis.btn_engine.pressed = true;
        } else if (s.role == Role::PauseBtn) {
            vis.btn_pause.pressed = true;
        }
    }
    return vis;
}

} // namespace h3d
