#pragma once

#include "core/flight/helicopter.hpp"

#include <cstdint>
#include <glm/vec3.hpp>

namespace h3d {

class CombatSim;
class HelipadSystem;
class ParticlePool;
struct MapData;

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
    bool next_map = false;
    int select_map_index = -1;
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
    HelicopterState heli{};
    float ground_y_under_heli = 0.0f;
    float fuel_capacity = 100.0f;
    glm::vec3 cam_pos{0.0f, 5.0f, 10.0f};
    glm::vec3 cam_target{0.0f, 1.5f, 0.0f};
    const ParticlePool* particles = nullptr;
    const CombatSim* combat = nullptr;
    const HelipadSystem* helipads = nullptr;
    const MapData* map = nullptr;
    glm::vec3 aim_dir{0.0f, 0.0f, -1.0f};
    float fps = 60.0f;
    float interpolation_alpha = 0.0f;
    bool show_debug_overlay = true;
};

} // namespace h3d
