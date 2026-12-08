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
    bool toggle_debug = false;
    bool fire_primary = false;
    bool fire_secondary = false;
    bool toggle_engine = false;
    bool reset_requested = false;
    float move_forward = 0.0f;
    float move_right = 0.0f;
    float yaw_input = 0.0f;
    float collective = 0.0f;
    float cam_orbit = 0.0f;
    float cam_pitch = 0.0f;
    float cam_zoom = 0.0f;
};

struct FrameSnapshot {
    std::uint64_t tick = 0;
    float sim_time_s = 0.0f;
    float scene_angle_rad = 0.0f;
    float cam_orbit_rad = 0.0f;
    float cam_height_m = 5.5f;
    float fps = 60.0f;
    float interpolation_alpha = 0.0f;
    bool show_debug_overlay = true;
};

} // namespace h3d
