#pragma once

#include "core/combat/combat.hpp"
#include "core/flight/helicopter.hpp"
#include "core/mission/mission.hpp"
#include "core/rng/prng.hpp"
#include "core/sim/particles.hpp"
#include "core/world/terrain.hpp"

#include <array>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace h3d {

struct DefenseTurretSlot {
    bool built = false;
    glm::vec3 pos{0.0f};
    float yaw_deg = 0.0f;
    float pitch_deg = 12.0f;
    float cooldown_s = 0.0f;
    int level = 1;
};

struct TowerDefenseStepEvents {
    bool wave_advanced_now = false;
    bool turret_fired_now = false;
    bool base_damaged_now = false;
};

/// Pure deterministic Tower Defense director: base protection, 5 enemy waves, and auto-turrets.
class TowerDefenseDirector {
  public:
    static constexpr int kMaxTurrets = 6;
    static constexpr int kMaxWaves = 5;
    static constexpr float kBaseMaxHp = 500.0f;
    static constexpr int kBuildCost = 50;
    static constexpr int kUpgradeCost = 75;

    void reset(glm::vec2 base_xz, const TerrainField& terrain);

    bool try_deploy_or_upgrade(glm::vec2 player_xz);

    TowerDefenseStepEvents step(float dt, HelicopterSim& heli, CombatSim& combat,
                                const CombatStepEvents& combat_ev, const TerrainField& terrain,
                                float margin_m, ParticlePool& particles, Prng& rng);

    const std::array<DefenseTurretSlot, kMaxTurrets>& turrets() const {
        return turrets_;
    }

    glm::vec3 base_pos() const {
        return base_pos_;
    }
    float base_hp() const {
        return base_hp_;
    }
    float base_max_hp() const {
        return kBaseMaxHp;
    }
    int scrap() const {
        return scrap_;
    }
    int wave() const {
        return wave_;
    }
    int kills() const {
        return kills_;
    }
    int built_turret_count() const;
    int next_action_cost(glm::vec2 player_xz) const;
    float elapsed_s() const {
        return elapsed_s_;
    }
    MissionOutcome outcome() const {
        return outcome_;
    }

  private:
    void spawn_wave_unit(EnemyType type, CombatSim& combat, const TerrainField& terrain,
                         float margin_m, Prng& rng);

    std::array<DefenseTurretSlot, kMaxTurrets> turrets_{};
    glm::vec3 base_pos_{0.0f};
    float base_hp_ = kBaseMaxHp;
    int scrap_ = 100;
    int wave_ = 1;
    int wave_remaining_spawns_ = 0;
    int kills_ = 0;
    float spawn_timer_s_ = 1.5f;
    float intermission_s_ = 2.0f;
    float elapsed_s_ = 0.0f;
    MissionOutcome outcome_ = MissionOutcome::Active;
};

} // namespace h3d
