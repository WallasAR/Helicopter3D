#pragma once

namespace h3d {

struct FlightTuning {
    float max_horiz_speed_mps = 14.0f;
    float horiz_accel_mps2 = 20.0f;
    float horiz_drag_per_s = 4.2f;
    float yaw_rate_deg_s = 90.0f;
    float max_vert_speed_mps = 6.0f;
    float vert_accel_mps2 = 14.0f;
    float vert_drag_per_s = 6.0f;
    float max_altitude_m = 60.0f;
    float max_pitch_deg = 20.0f;
    float max_roll_deg = 25.0f;
    float tilt_response_per_s = 8.0f;
    float spool_time_s = 3.0f;
    float spool_down_time_s = 2.4f;
    float gravity_mps2 = 9.81f;
    float skid_height_m = 0.9f;
    bool hover_assist = true;
    float fuel_capacity = 100.0f;
    float fuel_base_rate_per_s = 1.0f;
    float fuel_max_speed_bonus = 0.5f;
    float ability_cooldown_scale = 1.0f;
    float boost_duration_s = 2.5f;
    float boost_cooldown_s = 7.0f;
    float flare_duration_s = 3.5f;
    float flare_cooldown_s = 8.0f;
    float flare_heal_hp = 0.0f;
};

} // namespace h3d
