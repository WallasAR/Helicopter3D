#pragma once

#include "audio/audio_system.hpp"
#include "content/map_loader.hpp"
#include "core/combat/combat.hpp"
#include "core/flight/chase_camera.hpp"
#include "core/flight/helicopter.hpp"
#include "core/math/types.hpp"
#include "core/meta/profile.hpp"
#include "core/mission/mission.hpp"
#include "core/mission/survivor.hpp"
#include "core/mission/tower_defense.hpp"
#include "core/result.hpp"
#include "core/rng/prng.hpp"
#include "core/sim/clock.hpp"
#include "core/sim/particles.hpp"
#include "core/world/helipad.hpp"
#include "platform/platform.hpp"
#include "render/menu_renderer.hpp"
#include "render/renderer.hpp"

#include <string>
#include <vector>

namespace h3d {

/// Top-level application coordinator managing game flow, audio, persistence, simulation, and
/// rendering.
class App {
  public:
    Result<void> init();
    int run();
    void shutdown();

  private:
    Result<void> load_map_by_index(std::size_t index);
    void ensure_audio_initialized();
    void apply_user_settings();
    void adjust_setting(int row, int dir);
    void start_active_mission();
    void finish_mission_to_result();
    void update_ui_mouse(const InputState& input, int draw_w, int draw_h);
    void save_profile_now();
    void cycle_unlocked_skin(int delta);
    bool handle_ui_input(const InputState& input, int draw_w, int draw_h);

    bool tick_and_render(float dt_s, const InputState& input, int draw_w, int draw_h);
    void step_simulation(const InputState& input);

    Platform platform_;
    AudioSystem audio_;
    Renderer renderer_;
    FixedStepClock clock_;
    Prng rng_{1337ULL};
    FlightTuning base_tuning_{};
    WeaponTuning base_weapons_{};
    EnemySpecTable enemy_specs_{};

    PlayerProfile profile_{};
    HelicopterSim heli_;
    ChaseCamera chase_cam_;
    ParticlePool particles_;
    CombatSim combat_;
    HelipadSystem helipads_;
    MissionSystem mission_;
    SurvivorDirector survivor_;
    TowerDefenseDirector td_;

    std::vector<std::string> available_maps_;
    std::vector<MapCatalogEntry> map_catalog_;
    std::size_t current_map_index_ = 0;
    MapData current_map_;
    std::vector<EnemySpawnInput> current_spawns_;
    std::vector<HelipadZone> current_helipads_;
    std::vector<MissionObjectiveInput> current_objectives_;
    std::vector<MissionCheckpointInput> current_checkpoints_;
    glm::vec3 last_aim_dir_{0.0f, 0.0f, -1.0f};

    MenuUiSnapshot ui_{};
    float result_delay_s_ = 0.0f;
    bool result_recorded_ = false;

    float fps_smoothed_ = 60.0f;
    bool show_debug_overlay_ = true;
    bool pending_toggle_engine_ = false;
    bool pending_reset_ = false;
    bool pending_fire_secondary_ = false;
    bool pending_activate_boost_ = false;
    bool pending_deploy_flares_ = false;
    bool pending_build_turret_ = false;
};

} // namespace h3d
