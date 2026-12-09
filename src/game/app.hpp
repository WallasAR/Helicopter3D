#pragma once

#include "content/map_loader.hpp"
#include "core/combat/combat.hpp"
#include "core/flight/chase_camera.hpp"
#include "core/flight/helicopter.hpp"
#include "core/math/types.hpp"
#include "core/result.hpp"
#include "core/rng/prng.hpp"
#include "core/sim/clock.hpp"
#include "core/sim/particles.hpp"
#include "core/world/helipad.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"

#include <string>
#include <vector>

namespace h3d {

/// Top-level application coordinator connecting Platform, Core simulation, Content, and Renderer.
class App {
  public:
    Result<void> init();
    int run();
    void shutdown();

  private:
    Result<void> load_map_by_index(std::size_t index);
    bool tick_and_render(float dt_s, const InputState& input, int draw_w, int draw_h);
    void step_simulation(const InputState& input);

    Platform platform_;
    Renderer renderer_;
    FixedStepClock clock_;
    Prng rng_{1337ULL};
    FlightTuning base_tuning_{};
    EnemySpecTable enemy_specs_{};
    HelicopterSim heli_;
    ChaseCamera chase_cam_;
    ParticlePool particles_;
    CombatSim combat_;
    HelipadSystem helipads_;

    std::vector<std::string> available_maps_;
    std::size_t current_map_index_ = 0;
    MapData current_map_;
    std::vector<EnemySpawnInput> current_spawns_;
    std::vector<HelipadZone> current_helipads_;
    glm::vec3 last_aim_dir_{0.0f, 0.0f, -1.0f};

    float fps_smoothed_ = 60.0f;
    bool show_debug_overlay_ = true;
    bool pending_toggle_engine_ = false;
    bool pending_reset_ = false;
    bool pending_fire_secondary_ = false;
};

} // namespace h3d
