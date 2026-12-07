#pragma once

#include <cstdint>

namespace h3d {

inline constexpr float kFixedDt = 1.0f / 60.0f;
inline constexpr int kMaxCatchupSteps = 5;
inline constexpr int kInternalWidth = 320;
inline constexpr int kInternalHeight = 180;

struct InputState {
    bool quit_requested = false;
    bool pause_pressed = false;
    bool fire_primary = false;
    bool fire_secondary = false;
    bool toggle_engine = false;
    float move_forward = 0.0f;
    float move_right = 0.0f;
    float yaw_input = 0.0f;
    float collective = 0.0f;
};

struct FrameSnapshot {
    std::uint64_t tick = 0;
    float sim_time_s = 0.0f;
    float triangle_angle_rad = 0.0f;
    float interpolation_alpha = 0.0f;
};

} // namespace h3d
