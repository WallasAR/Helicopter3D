#pragma once

#include "core/combat/combat.hpp"
#include "core/flight/helicopter.hpp"
#include "core/rng/prng.hpp"
#include "core/world/terrain.hpp"

#include <array>
#include <cstdint>

namespace h3d {

enum class SurvivorUpgradeKind : std::uint8_t {
    MgFireRate = 0,
    MgDamage = 1,
    ArmorRepair = 2,
    MissileRack = 3,
    TurboRotor = 4,
    CooldownHaste = 5,
};

struct SurvivorStepEvents {
    bool wave_advanced_now = false;
    bool level_up_triggered_now = false;
};

/// Pure deterministic Survivor-like / bullet-heaven wave spawner and roguelite draft director.
class SurvivorDirector {
  public:
    static constexpr float kWaveDurationS = 20.0f;

    void reset();
    SurvivorStepEvents step(float dt, HelicopterSim& heli, CombatSim& combat,
                            const CombatStepEvents& combat_events, const TerrainField& terrain,
                            float margin_m, Prng& rng);

    void apply_draft_choice(int choice_idx, HelicopterSim& heli, CombatSim& combat);

    bool has_pending_draft() const {
        return pending_draft_;
    }
    const std::array<SurvivorUpgradeKind, 3>& draft_choices() const {
        return draft_choices_;
    }

    int wave() const {
        return wave_;
    }
    int level() const {
        return level_;
    }
    int kills() const {
        return kills_;
    }
    int xp() const {
        return xp_;
    }
    int xp_to_next() const {
        return xp_to_next_;
    }
    float elapsed_s() const {
        return elapsed_s_;
    }
    float wave_remaining_s() const {
        return kWaveDurationS - wave_timer_s_;
    }

    static const char* upgrade_title(SurvivorUpgradeKind kind);
    static const char* upgrade_desc(SurvivorUpgradeKind kind);

  private:
    void spawn_near_player(EnemyType type, const HelicopterState& heli, CombatSim& combat,
                           const TerrainField& terrain, float margin_m, Prng& rng);
    void roll_draft_choices(Prng& rng);

    int wave_ = 1;
    int level_ = 1;
    int kills_ = 0;
    int xp_ = 0;
    int xp_to_next_ = 5;
    float elapsed_s_ = 0.0f;
    float wave_timer_s_ = 0.0f;
    float spawn_timer_s_ = 0.5f;
    bool pending_draft_ = false;
    std::array<SurvivorUpgradeKind, 3> draft_choices_{{SurvivorUpgradeKind::MgFireRate,
                                                       SurvivorUpgradeKind::ArmorRepair,
                                                       SurvivorUpgradeKind::TurboRotor}};
};

} // namespace h3d
