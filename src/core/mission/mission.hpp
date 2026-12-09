#pragma once

#include "core/combat/combat.hpp"
#include "core/flight/helicopter.hpp"
#include "core/world/helipad.hpp"
#include "core/world/terrain.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace h3d {

enum class ObjectiveKind : std::uint8_t {
    Destroy = 0,
    Land,
    Checkpoints,
    Rescue,
    Deliver,
};

enum class MedalRank : std::uint8_t {
    None = 0,
    Bronze = 1,
    Silver = 2,
    Gold = 3,
};

enum class MissionOutcome : std::uint8_t {
    Active = 0,
    Victory = 1,
    Defeat = 2,
};

struct MissionObjectiveInput {
    std::string id;
    ObjectiveKind kind = ObjectiveKind::Destroy;
    EnemyType enemy_type = EnemyType::AaTank;
    int pad_index = -1;
    int target_count = 1;
    float par_time_s = 0.0f;
    bool required = true;
    int score = 0;
    std::vector<std::string> after_ids;
};

struct MissionCheckpointInput {
    glm::vec2 pos{0.0f};
    float agl_m = 10.0f;
    float radius_m = 9.0f;
};

struct MissionMedalThresholds {
    int bronze = 1200;
    int silver = 2500;
    int gold = 4000;
};

struct CheckpointEntity {
    bool active = false;
    bool passed = false;
    glm::vec3 pos{0.0f};
    float radius_m = 9.0f;
};

struct SurvivorEntity {
    bool active = false;
    bool rescued = false;
    glm::vec3 pos{0.0f};
};

struct ObjectiveState {
    static constexpr std::size_t kMaxPrereqs = 4;

    bool active = false;
    ObjectiveKind kind = ObjectiveKind::Destroy;
    EnemyType enemy_type = EnemyType::AaTank;
    int pad_index = -1;
    int current_count = 0;
    int target_count = 1;
    float par_time_s = 0.0f;
    bool required = true;
    bool unlocked = true;
    bool completed = false;
    int score = 0;
    std::array<int, kMaxPrereqs> prereq_indices{{-1, -1, -1, -1}};
    std::uint8_t prereq_count = 0;
    std::array<char, 32> id{};
};

struct MissionStepEvents {
    bool checkpoint_passed_now = false;
    bool survivor_rescued_now = false;
    bool objective_completed_now = false;
    bool outcome_changed_now = false;
    int bonus_score_gained = 0;
};

/// Pure deterministic data-driven mission, combo, checkpoint, rescue, and medal simulation.
class MissionSystem {
  public:
    static constexpr std::size_t kMaxCheckpoints = 32;
    static constexpr std::size_t kMaxSurvivors = 32;
    static constexpr std::size_t kMaxObjectives = 16;
    static constexpr float kComboWindowS = 6.0f;
    static constexpr int kMaxComboMultiplier = 5;
    static constexpr float kRescueRadiusM = 7.0f;
    static constexpr float kRescueMaxAglM = 6.5f;

    void clear();
    void reset(const std::vector<MissionObjectiveInput>& objectives,
               const std::vector<MissionCheckpointInput>& checkpoints,
               const std::vector<glm::vec2>& survivors, const std::vector<HelipadZone>& helipads,
               const TerrainField& terrain, MissionMedalThresholds medals, float time_limit_s);

    MissionStepEvents step(float dt, const HelicopterState& heli, const CombatSim& combat,
                           const CombatStepEvents& combat_events,
                           const HelipadStepEvents& helipad_events);

    MissionOutcome outcome() const {
        return outcome_;
    }
    MedalRank medal() const {
        return compute_medal(total_score());
    }
    MedalRank compute_medal(int score) const;

    int total_score() const {
        return combat_and_pad_score_ + mission_bonus_score_;
    }
    int mission_bonus_score() const {
        return mission_bonus_score_;
    }
    int combo_multiplier() const {
        return (combo_timer_s_ > 0.0f) ? std::clamp(combo_count_, 1, kMaxComboMultiplier) : 1;
    }
    float combo_timer() const {
        return combo_timer_s_;
    }

    float elapsed_s() const {
        return elapsed_s_;
    }
    float time_limit_s() const {
        return time_limit_s_;
    }
    float remaining_s() const {
        return std::max(0.0f, time_limit_s_ - elapsed_s_);
    }

    const std::array<ObjectiveState, kMaxObjectives>& objectives() const {
        return objectives_;
    }
    std::size_t objective_count() const {
        return objective_count_;
    }
    const ObjectiveState* primary_active_objective() const;

    const std::array<CheckpointEntity, kMaxCheckpoints>& checkpoints() const {
        return checkpoints_;
    }
    std::size_t checkpoint_count() const {
        return checkpoint_count_;
    }
    int next_checkpoint_index() const {
        return next_checkpoint_idx_;
    }
    int checkpoints_passed() const {
        return checkpoints_passed_;
    }

    const std::array<SurvivorEntity, kMaxSurvivors>& survivors() const {
        return survivors_;
    }
    std::size_t survivor_count() const {
        return survivor_count_;
    }
    int survivors_rescued() const {
        return survivors_rescued_;
    }

    /// World-space target position of the current highest-priority objective for compass/arrows.
    bool active_target_position(const CombatSim& combat, glm::vec3& out_pos) const;

  private:
    void bump_combo(int base_points, int& out_bonus);
    int count_killed_of_type(const CombatSim& combat, EnemyType type) const;

    std::array<ObjectiveState, kMaxObjectives> objectives_{};
    std::size_t objective_count_ = 0;

    std::array<CheckpointEntity, kMaxCheckpoints> checkpoints_{};
    std::size_t checkpoint_count_ = 0;
    int next_checkpoint_idx_ = 0;
    int checkpoints_passed_ = 0;

    std::array<SurvivorEntity, kMaxSurvivors> survivors_{};
    std::size_t survivor_count_ = 0;
    int survivors_rescued_ = 0;

    std::array<glm::vec2, HelipadSystem::kMaxHelipads> pad_positions_{};
    std::size_t pad_count_ = 0;

    MissionMedalThresholds medals_{};
    float time_limit_s_ = 600.0f;
    float elapsed_s_ = 0.0f;

    MissionOutcome outcome_ = MissionOutcome::Active;
    int combat_and_pad_score_ = 0;
    int mission_bonus_score_ = 0;
    int combo_count_ = 0;
    float combo_timer_s_ = 0.0f;
};

} // namespace h3d
