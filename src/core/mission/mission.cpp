#include "core/mission/mission.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace h3d {

void MissionSystem::clear() {
    objectives_.fill(ObjectiveState{});
    objective_count_ = 0;
    checkpoints_.fill(CheckpointEntity{});
    checkpoint_count_ = 0;
    next_checkpoint_idx_ = 0;
    checkpoints_passed_ = 0;
    survivors_.fill(SurvivorEntity{});
    survivor_count_ = 0;
    survivors_rescued_ = 0;
    pad_positions_.fill(glm::vec2(0.0f));
    pad_count_ = 0;
    medals_ = MissionMedalThresholds{};
    time_limit_s_ = 600.0f;
    elapsed_s_ = 0.0f;
    outcome_ = MissionOutcome::Active;
    combat_and_pad_score_ = 0;
    mission_bonus_score_ = 0;
    combo_count_ = 0;
    combo_timer_s_ = 0.0f;
}

void MissionSystem::reset(const std::vector<MissionObjectiveInput>& objectives,
                          const std::vector<MissionCheckpointInput>& checkpoints,
                          const std::vector<glm::vec2>& survivors,
                          const std::vector<HelipadZone>& helipads, const TerrainField& terrain,
                          MissionMedalThresholds medals, float time_limit_s) {
    clear();

    medals_ = medals;
    time_limit_s_ = std::max(10.0f, time_limit_s);

    pad_count_ = std::min(helipads.size(), HelipadSystem::kMaxHelipads);
    for (std::size_t i = 0; i < pad_count_; ++i) {
        pad_positions_[i] = helipads[i].pos;
    }

    checkpoint_count_ = std::min(checkpoints.size(), kMaxCheckpoints);
    for (std::size_t i = 0; i < checkpoint_count_; ++i) {
        const float gy = terrain.height_at(checkpoints[i].pos.x, checkpoints[i].pos.y, true);
        checkpoints_[i].active = true;
        checkpoints_[i].passed = false;
        checkpoints_[i].pos =
            glm::vec3(checkpoints[i].pos.x, gy + checkpoints[i].agl_m, checkpoints[i].pos.y);
        checkpoints_[i].radius_m = std::max(2.0f, checkpoints[i].radius_m);
    }

    survivor_count_ = std::min(survivors.size(), kMaxSurvivors);
    for (std::size_t i = 0; i < survivor_count_; ++i) {
        const float gy = terrain.height_at(survivors[i].x, survivors[i].y, true);
        survivors_[i].active = true;
        survivors_[i].rescued = false;
        survivors_[i].pos = glm::vec3(survivors[i].x, gy, survivors[i].y);
    }

    objective_count_ = std::min(objectives.size(), kMaxObjectives);
    for (std::size_t i = 0; i < objective_count_; ++i) {
        const auto& src = objectives[i];
        ObjectiveState& dst = objectives_[i];
        dst.active = true;
        dst.kind = src.kind;
        dst.enemy_type = src.enemy_type;
        dst.pad_index = src.pad_index;
        dst.par_time_s = src.par_time_s;
        dst.required = src.required;
        dst.score = src.score;
        dst.completed = false;
        dst.current_count = 0;

        if (src.kind == ObjectiveKind::Checkpoints) {
            dst.target_count = static_cast<int>(checkpoint_count_);
        } else if (src.kind == ObjectiveKind::Rescue) {
            dst.target_count =
                (src.target_count > 0) ? src.target_count : static_cast<int>(survivor_count_);
        } else {
            dst.target_count = std::max(1, src.target_count);
        }

        const std::size_t copy_len = std::min(src.id.size(), dst.id.size() - 1);
        std::memcpy(dst.id.data(), src.id.data(), copy_len);
        dst.id[copy_len] = '\0';
    }

    // Resolve `after` prerequisite indices without runtime allocations
    for (std::size_t i = 0; i < objective_count_; ++i) {
        const auto& after_ids = objectives[i].after_ids;
        ObjectiveState& dst = objectives_[i];
        dst.prereq_count = 0;
        for (const std::string& req_id : after_ids) {
            if (dst.prereq_count >= ObjectiveState::kMaxPrereqs) {
                break;
            }
            for (std::size_t j = 0; j < objective_count_; ++j) {
                if (req_id == objectives_[j].id.data()) {
                    dst.prereq_indices[dst.prereq_count++] = static_cast<int>(j);
                    break;
                }
            }
        }
        dst.unlocked = (dst.prereq_count == 0);
    }
}

void MissionSystem::bump_combo(int base_points, int& out_bonus) {
    if (combo_timer_s_ > 0.0f) {
        combo_count_ = std::min(kMaxComboMultiplier, combo_count_ + 1);
    } else {
        combo_count_ = 1;
    }
    combo_timer_s_ = kComboWindowS;
    if (base_points > 0 && combo_count_ > 1) {
        const int extra = (base_points * (combo_count_ - 1)) / 2;
        mission_bonus_score_ += extra;
        out_bonus += extra;
    }
}

int MissionSystem::count_killed_of_type(const CombatSim& combat, EnemyType type) const {
    int killed = 0;
    for (const auto& e : combat.enemies()) {
        if (e.active && !e.alive && e.type == type) {
            ++killed;
        }
    }
    return killed;
}

MedalRank MissionSystem::compute_medal(int score) const {
    if (score >= medals_.gold) {
        return MedalRank::Gold;
    }
    if (score >= medals_.silver) {
        return MedalRank::Silver;
    }
    if (score >= medals_.bronze) {
        return MedalRank::Bronze;
    }
    return MedalRank::None;
}

MissionStepEvents MissionSystem::step(float dt, const HelicopterState& heli,
                                      const CombatSim& combat,
                                      const CombatStepEvents& combat_events,
                                      const HelipadStepEvents& helipad_events) {
    MissionStepEvents ev{};
    combat_and_pad_score_ = combat.score();

    if (outcome_ != MissionOutcome::Active) {
        return ev;
    }

    elapsed_s_ += dt;
    combo_timer_s_ = std::max(0.0f, combo_timer_s_ - dt);

    // 1. Combo tracking for kills & perfect landings
    if (combat_events.enemies_killed_now > 0) {
        bump_combo(combat_events.score_gained, ev.bonus_score_gained);
    }
    if (helipad_events.perfect_landing_now) {
        bump_combo(HelipadSystem::kPerfectLandingBonus, ev.bonus_score_gained);
    }

    // 2. Checkpoints (ordered rings)
    if (next_checkpoint_idx_ >= 0 &&
        static_cast<std::size_t>(next_checkpoint_idx_) < checkpoint_count_) {
        CheckpointEntity& cp = checkpoints_[static_cast<std::size_t>(next_checkpoint_idx_)];
        if (cp.active && !cp.passed && heli.engine != EngineState::Crashed) {
            const float d = glm::length(heli.pos - cp.pos);
            if (d <= cp.radius_m) {
                cp.passed = true;
                ++checkpoints_passed_;
                ++next_checkpoint_idx_;
                ev.checkpoint_passed_now = true;
                constexpr int kCpPoints = 100;
                mission_bonus_score_ += kCpPoints;
                ev.bonus_score_gained += kCpPoints;
                bump_combo(kCpPoints, ev.bonus_score_gained);
            }
        }
    }

    // 3. Survivors rescue (low hover / landing near survivor)
    if (heli.engine != EngineState::Crashed && heli.agl_m <= kRescueMaxAglM) {
        for (std::size_t i = 0; i < survivor_count_; ++i) {
            SurvivorEntity& s = survivors_[i];
            if (!s.active || s.rescued) {
                continue;
            }
            const float dx = heli.pos.x - s.pos.x;
            const float dz = heli.pos.z - s.pos.z;
            if (std::hypot(dx, dz) <= kRescueRadiusM) {
                s.rescued = true;
                ++survivors_rescued_;
                ev.survivor_rescued_now = true;
                constexpr int kRescuePoints = 150;
                mission_bonus_score_ += kRescuePoints;
                ev.bonus_score_gained += kRescuePoints;
                bump_combo(kRescuePoints, ev.bonus_score_gained);
            }
        }
    }

    // 4. Evaluate objective dependencies and completion
    for (std::size_t i = 0; i < objective_count_; ++i) {
        ObjectiveState& obj = objectives_[i];
        if (!obj.active) {
            continue;
        }
        bool ready = true;
        for (std::uint8_t k = 0; k < obj.prereq_count; ++k) {
            const int pidx = obj.prereq_indices[k];
            if (pidx >= 0 && static_cast<std::size_t>(pidx) < objective_count_) {
                if (!objectives_[static_cast<std::size_t>(pidx)].completed) {
                    ready = false;
                    break;
                }
            }
        }
        obj.unlocked = ready;
        if (!obj.unlocked || obj.completed) {
            continue;
        }

        bool done = false;
        switch (obj.kind) {
        case ObjectiveKind::Destroy:
            obj.current_count = count_killed_of_type(combat, obj.enemy_type);
            done = (obj.current_count >= obj.target_count);
            break;
        case ObjectiveKind::Land:
            done = (heli.grounded && heli.engine != EngineState::Crashed &&
                    helipad_events.inside_pad && helipad_events.pad_index == obj.pad_index);
            obj.current_count = done ? 1 : 0;
            break;
        case ObjectiveKind::Checkpoints:
            obj.current_count = checkpoints_passed_;
            done = (checkpoints_passed_ >= obj.target_count);
            break;
        case ObjectiveKind::Rescue:
            obj.current_count = survivors_rescued_;
            done = (survivors_rescued_ >= obj.target_count);
            break;
        case ObjectiveKind::Deliver:
            obj.current_count = (survivors_rescued_ > 0 && helipad_events.inside_pad &&
                                 heli.grounded && helipad_events.pad_index == obj.pad_index)
                                    ? 1
                                    : 0;
            done = (obj.current_count >= obj.target_count);
            break;
        }

        if (done) {
            obj.completed = true;
            ev.objective_completed_now = true;
            int pts = obj.score;
            if (obj.kind == ObjectiveKind::Checkpoints && obj.par_time_s > 0.0f &&
                elapsed_s_ <= obj.par_time_s) {
                pts += 300;
            }
            mission_bonus_score_ += pts;
            ev.bonus_score_gained += pts;
        }
    }

    // 5. Mission victory / defeat check
    int required_total = 0;
    int required_done = 0;
    for (std::size_t i = 0; i < objective_count_; ++i) {
        if (objectives_[i].active && objectives_[i].required) {
            ++required_total;
            if (objectives_[i].completed) {
                ++required_done;
            }
        }
    }

    if (required_total > 0 && required_done == required_total) {
        outcome_ = MissionOutcome::Victory;
        ev.outcome_changed_now = true;
        return ev;
    }

    if (heli.engine == EngineState::Crashed || elapsed_s_ >= time_limit_s_) {
        outcome_ = MissionOutcome::Defeat;
        ev.outcome_changed_now = true;
    }

    return ev;
}

const ObjectiveState* MissionSystem::primary_active_objective() const {
    // First look for unlocked incomplete required objective
    for (std::size_t i = 0; i < objective_count_; ++i) {
        if (objectives_[i].active && objectives_[i].required && objectives_[i].unlocked &&
            !objectives_[i].completed) {
            return &objectives_[i];
        }
    }
    // Fallback to any unlocked incomplete optional objective
    for (std::size_t i = 0; i < objective_count_; ++i) {
        if (objectives_[i].active && objectives_[i].unlocked && !objectives_[i].completed) {
            return &objectives_[i];
        }
    }
    return nullptr;
}

bool MissionSystem::active_target_position(const CombatSim& combat, glm::vec3& out_pos) const {
    const ObjectiveState* obj = primary_active_objective();
    if (obj == nullptr) {
        return false;
    }

    switch (obj->kind) {
    case ObjectiveKind::Destroy:
        for (const auto& e : combat.enemies()) {
            if (e.active && e.alive && e.type == obj->enemy_type) {
                out_pos = e.pos;
                return true;
            }
        }
        return false;
    case ObjectiveKind::Land:
    case ObjectiveKind::Deliver:
        if (obj->pad_index >= 0 && static_cast<std::size_t>(obj->pad_index) < pad_count_) {
            const glm::vec2 p = pad_positions_[static_cast<std::size_t>(obj->pad_index)];
            out_pos = {p.x, 0.0f, p.y};
            return true;
        }
        return false;
    case ObjectiveKind::Checkpoints:
        if (next_checkpoint_idx_ >= 0 &&
            static_cast<std::size_t>(next_checkpoint_idx_) < checkpoint_count_) {
            out_pos = checkpoints_[static_cast<std::size_t>(next_checkpoint_idx_)].pos;
            return true;
        }
        return false;
    case ObjectiveKind::Rescue:
        for (std::size_t i = 0; i < survivor_count_; ++i) {
            if (survivors_[i].active && !survivors_[i].rescued) {
                out_pos = survivors_[i].pos;
                return true;
            }
        }
        return false;
    }
    return false;
}

} // namespace h3d
