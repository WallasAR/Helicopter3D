#pragma once

#include "core/flight/helicopter.hpp"

#include <cstdint>
#include <glm/vec3.hpp>

namespace h3d {

class CombatSim;
class HelipadSystem;
class MissionSystem;
class ParticlePool;
class SurvivorDirector;
class TowerDefenseDirector;
struct MapData;
struct PlayerProfile;

inline constexpr float kFixedDt = 1.0f / 60.0f;
inline constexpr int kMaxCatchupSteps = 5;
inline constexpr int kInternalWidth = 320;
inline constexpr int kInternalHeight = 180;

enum class GameMode : std::uint8_t {
    Mission = 0,
    Survivor = 1,
    TowerDefense = 2,
};

enum class GameScreen : std::uint8_t {
    Menu = 0,
    MapSelect,
    Briefing,
    Playing,
    Paused,
    Settings,
    Result,
};

struct MenuUiSnapshot {
    GameMode mode = GameMode::Mission;
    GameScreen screen = GameScreen::Menu;
    GameScreen settings_return_screen = GameScreen::Menu;
    int menu_cursor = 0;
    int selected_map_index = 0;
    int map_count = 0;
    int workshop_cursor = 0; // 0..3 upgrades, 4 = skin cycle
    int pause_cursor = 0;    // 0 = resume, 1 = settings, 2 = restart, 3 = exit to maps
    int settings_cursor = 0; // 0 = sfx, 1 = music, 2 = scale, 3 = touch, 4 = back
    int result_cursor = 0;
    int last_credits_earned = 0;
    int unlocked_skin_index = -1;
    int survivor_wave = 1;
    int survivor_kills = 0;
    int survivor_level = 1;
    float survivor_elapsed_s = 0.0f;
    int td_wave = 1;
    int td_kills = 0;
    float td_base_hp = 500.0f;
    bool td_victory = false;
    bool ui_mouse_active = false;
    float ui_mouse_x = 0.0f;
    float ui_mouse_y = 0.0f;
};

struct InputState {
    bool quit_requested = false;
    bool pause_pressed = false;
    bool toggle_debug = false;
    bool fire_primary = false;
    bool fire_secondary = false;
    bool activate_boost = false;
    bool deploy_flares = false;
    bool build_turret = false;
    bool toggle_engine = false;
    bool toggle_mouse_look = false;
    bool reset_requested = false;
    bool next_map = false;
    int select_map_index = -1;
    bool menu_up = false;
    bool menu_down = false;
    bool menu_left = false;
    bool menu_right = false;
    bool menu_confirm = false;
    bool mouse_clicked = false;
    int mouse_drawable_x = 0;
    int mouse_drawable_y = 0;
    float move_forward = 0.0f;
    float move_right = 0.0f;
    float yaw_input = 0.0f;
    float collective = 0.0f;
    float cam_orbit = 0.0f;
    float cam_pitch = 0.0f;
    float cam_zoom = 0.0f;
    float mouse_cam_orbit_deg = 0.0f;
    float mouse_cam_pitch_m = 0.0f;
    float mouse_cam_zoom_m = 0.0f;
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
    const MissionSystem* mission = nullptr;
    const SurvivorDirector* survivor = nullptr;
    const TowerDefenseDirector* tower_defense = nullptr;
    const PlayerProfile* profile = nullptr;
    const MapData* map = nullptr;
    MenuUiSnapshot ui{};
    glm::vec3 aim_dir{0.0f, 0.0f, -1.0f};
    float fps = 60.0f;
    float interpolation_alpha = 0.0f;
    int max_render_scale = 0;
    bool show_debug_overlay = true;
    bool show_touch_controls = false;
    glm::vec2 touch_left_knob{0.0f};
    glm::vec2 touch_right_knob{0.0f};
    bool touch_fire_pressed = false;
    bool touch_missile_pressed = false;
    bool touch_engine_pressed = false;
    bool touch_pause_pressed = false;
};

} // namespace h3d
