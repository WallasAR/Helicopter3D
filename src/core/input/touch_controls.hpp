#pragma once

#include "core/math/types.hpp"

#include <array>
#include <cstdint>
#include <glm/vec2.hpp>

namespace h3d {

struct TouchButtonVisual {
    glm::vec2 center{0.0f};
    float radius = 11.0f;
    bool pressed = false;
};

struct TouchVisualState {
    bool visible = false;
    glm::vec2 left_center{40.0f, 138.0f};
    glm::vec2 left_knob{0.0f}; // normalized [-1, 1]
    glm::vec2 right_center{280.0f, 138.0f};
    glm::vec2 right_knob{0.0f}; // normalized [-1, 1]
    float stick_radius = 22.0f;

    TouchButtonVisual btn_fire{{242.0f, 148.0f}, 11.0f, false};
    TouchButtonVisual btn_missile{{242.0f, 120.0f}, 11.0f, false};
    TouchButtonVisual btn_engine{{280.0f, 98.0f}, 11.0f, false};
    TouchButtonVisual btn_pause{{304.0f, 52.0f}, 10.0f, false};
};

/// Pure zero-allocation virtual dual-joystick + action button state for touch screens.
class TouchControls {
  public:
    static constexpr std::size_t kMaxFingers = 8;

    void reset();
    void on_finger_down(std::int64_t finger_id, float ui_x, float ui_y);
    void on_finger_motion(std::int64_t finger_id, float ui_x, float ui_y);
    void on_finger_up(std::int64_t finger_id);

    /// Merges virtual stick axes and button presses into `input` and clears one-frame edges.
    void apply_to_input(InputState& input);

    bool any_touch_seen() const {
        return any_touch_seen_;
    }

    TouchVisualState visual_state(bool show_controls) const;

  private:
    enum class Role : std::uint8_t {
        None = 0,
        LeftStick,
        RightStick,
        FireBtn,
        MissileBtn,
        EngineBtn,
        PauseBtn,
    };

    struct FingerSlot {
        bool active = false;
        std::int64_t id = 0;
        Role role = Role::None;
        glm::vec2 pos{0.0f};
    };

    std::array<FingerSlot, kMaxFingers> slots_{};
    glm::vec2 left_axis_{0.0f};
    glm::vec2 right_axis_{0.0f};
    bool holding_fire_ = false;
    bool pending_missile_ = false;
    bool pending_engine_ = false;
    bool pending_pause_ = false;
    bool any_touch_seen_ = false;

    void recompute_axes();
};

} // namespace h3d
