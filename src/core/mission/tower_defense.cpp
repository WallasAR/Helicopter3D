#include "core/mission/tower_defense.hpp"

#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace h3d {

namespace {

constexpr float kTwoPi = 6.2831853f;

int wave_enemy_budget(int wave) {
    return 5 + wave * 3;
}

} // namespace

void TowerDefenseDirector::reset(glm::vec2 base_xz, const TerrainField& terrain) {
    const float world_w = terrain.empty() ? 256.0f : terrain.width_m();
    const float world_d = terrain.empty() ? 256.0f : terrain.depth_m();
    const float bx = std::clamp(base_xz.x, 36.0f, std::max(46.0f, world_w - 36.0f));
    const float bz = std::clamp(base_xz.y, 36.0f, std::max(46.0f, world_d - 36.0f));
    const float gy = terrain.height_at(bx, bz, true);
    base_pos_ = {bx, gy, bz};

    for (int i = 0; i < kMaxTurrets; ++i) {
        DefenseTurretSlot& slot = turrets_[static_cast<std::size_t>(i)];
        slot = DefenseTurretSlot{};
        const float ang = (kTwoPi * static_cast<float>(i)) / static_cast<float>(kMaxTurrets);
        const float tx = bx + std::cos(ang) * 22.0f;
        const float tz = bz + std::sin(ang) * 22.0f;
        const float tgy = terrain.height_at(tx, tz, true);
        slot.pos = {tx, tgy, tz};
        slot.yaw_deg = glm::degrees(std::atan2(std::cos(ang), -std::sin(ang)));
        slot.built = (i == 0);
        slot.level = 1;
    }

    base_hp_ = kBaseMaxHp;
    scrap_ = 100;
    wave_ = 1;
    wave_remaining_spawns_ = wave_enemy_budget(1);
    kills_ = 0;
    spawn_timer_s_ = 1.0f;
    intermission_s_ = 1.5f;
    elapsed_s_ = 0.0f;
    outcome_ = MissionOutcome::Active;
}

int TowerDefenseDirector::built_turret_count() const {
    int count = 0;
    for (const auto& t : turrets_) {
        if (t.built) {
            ++count;
        }
    }
    return count;
}

int TowerDefenseDirector::next_action_cost(glm::vec2 player_xz) const {
    for (const auto& t : turrets_) {
        if (!t.built) {
            return kBuildCost;
        }
    }
    int best_lvl = 3;
    float best_d2 = 1e9f;
    for (const auto& t : turrets_) {
        if (t.built && t.level < 3) {
            const float dx = t.pos.x - player_xz.x;
            const float dz = t.pos.z - player_xz.y;
            const float d2 = dx * dx + dz * dz;
            if (d2 < best_d2) {
                best_d2 = d2;
                best_lvl = t.level;
            }
        }
    }
    return (best_lvl < 3) ? kUpgradeCost : 0;
}

bool TowerDefenseDirector::try_deploy_or_upgrade(glm::vec2 player_xz) {
    int best_unbuilt = -1;
    float best_unbuilt_d2 = 1e9f;
    for (int i = 0; i < kMaxTurrets; ++i) {
        const auto& t = turrets_[static_cast<std::size_t>(i)];
        if (!t.built) {
            const float dx = t.pos.x - player_xz.x;
            const float dz = t.pos.z - player_xz.y;
            const float d2 = dx * dx + dz * dz;
            if (d2 < best_unbuilt_d2) {
                best_unbuilt_d2 = d2;
                best_unbuilt = i;
            }
        }
    }

    if (best_unbuilt >= 0) {
        if (scrap_ < kBuildCost) {
            return false;
        }
        scrap_ -= kBuildCost;
        auto& slot = turrets_[static_cast<std::size_t>(best_unbuilt)];
        slot.built = true;
        slot.level = 1;
        slot.cooldown_s = 0.0f;
        return true;
    }

    // All slots built -> upgrade closest turret below level 3
    int best_upg = -1;
    float best_upg_d2 = 1e9f;
    for (int i = 0; i < kMaxTurrets; ++i) {
        const auto& t = turrets_[static_cast<std::size_t>(i)];
        if (t.built && t.level < 3) {
            const float dx = t.pos.x - player_xz.x;
            const float dz = t.pos.z - player_xz.y;
            const float d2 = dx * dx + dz * dz;
            if (d2 < best_upg_d2) {
                best_upg_d2 = d2;
                best_upg = i;
            }
        }
    }
    if (best_upg >= 0 && scrap_ >= kUpgradeCost) {
        scrap_ -= kUpgradeCost;
        ++turrets_[static_cast<std::size_t>(best_upg)].level;
        return true;
    }
    return false;
}

void TowerDefenseDirector::spawn_wave_unit(EnemyType type, CombatSim& combat,
                                           const TerrainField& terrain, float margin_m, Prng& rng) {
    const float world_w = terrain.empty() ? 256.0f : terrain.width_m();
    const float world_d = terrain.empty() ? 256.0f : terrain.depth_m();
    const float min_x = margin_m;
    const float min_z = margin_m;
    const float max_x = std::max(margin_m + 10.0f, world_w - margin_m);
    const float max_z = std::max(margin_m + 10.0f, world_d - margin_m);

    const float angle = rng.range_float(0.0f, kTwoPi);
    const float dist = rng.range_float(72.0f, 94.0f);
    const float sx = std::clamp(base_pos_.x + std::cos(angle) * dist, min_x, max_x);
    const float sz = std::clamp(base_pos_.z + std::sin(angle) * dist, min_z, max_z);
    const float agl = (type == EnemyType::EnemyHeli) ? 16.0f : 12.0f;

    (void)combat.spawn_runtime_enemy(type, {sx, sz}, agl, terrain);
}

TowerDefenseStepEvents TowerDefenseDirector::step(float dt, HelicopterSim& heli, CombatSim& combat,
                                                  const CombatStepEvents& combat_ev,
                                                  const TerrainField& terrain, float margin_m,
                                                  ParticlePool& particles, Prng& rng) {
    TowerDefenseStepEvents out{};
    if (outcome_ != MissionOutcome::Active) {
        return out;
    }

    elapsed_s_ += dt;

    if (combat_ev.enemies_killed_now > 0) {
        const int k = combat_ev.enemies_killed_now;
        kills_ += k;
        scrap_ += 20 * k;
        combat.set_resources(combat.player_hp(), combat.mg_ammo() + 10 * k, combat.missiles_ammo());
        HelicopterState& hs = heli.mutable_state();
        hs.fuel = std::min(heli.tuning().fuel_capacity, hs.fuel + 4.0f * static_cast<float>(k));
    }

    if (intermission_s_ > 0.0f) {
        intermission_s_ = std::max(0.0f, intermission_s_ - dt);
    } else if (wave_remaining_spawns_ > 0) {
        spawn_timer_s_ -= dt;
        if (spawn_timer_s_ <= 0.0f) {
            spawn_timer_s_ = std::max(0.65f, 1.45f - 0.14f * static_cast<float>(wave_ - 1));
            --wave_remaining_spawns_;

            const float r = rng.range_float(0.0f, 1.0f);
            EnemyType sp_type = EnemyType::Drone;
            if (wave_ >= 2 && r > 0.72f) {
                sp_type = EnemyType::EnemyHeli;
            } else if (r > 0.42f) {
                sp_type = EnemyType::AaTank;
            }
            spawn_wave_unit(sp_type, combat, terrain, margin_m, rng);
        }
    }

    // Steer enemy attackers toward the Command Base
    combat.march_patrol_enemies_toward({base_pos_.x, base_pos_.z}, dt, terrain);

    // Check enemies sieging Command Base + update auto-turrets
    for (const auto& e : combat.enemies()) {
        if (!e.active || !e.alive) {
            continue;
        }
        const float dx = e.pos.x - base_pos_.x;
        const float dz = e.pos.z - base_pos_.z;
        if (dx * dx + dz * dz <= 14.0f * 14.0f) {
            base_hp_ = std::max(0.0f, base_hp_ - 12.0f * dt);
            out.base_damaged_now = true;
        }
    }

    for (auto& t : turrets_) {
        if (!t.built) {
            continue;
        }
        t.cooldown_s = std::max(0.0f, t.cooldown_s - dt);
        const float range = 54.0f + 8.0f * static_cast<float>(t.level - 1);
        const float range2 = range * range;

        int best_idx = -1;
        float best_d2 = range2;
        const auto& enemies = combat.enemies();
        for (std::size_t i = 0; i < enemies.size(); ++i) {
            if (!enemies[i].active || !enemies[i].alive) {
                continue;
            }
            const glm::vec3 ec = combat.enemy_center(enemies[i]);
            const glm::vec3 diff = ec - (t.pos + glm::vec3(0.0f, 1.5f, 0.0f));
            const float d2 = diff.x * diff.x + diff.y * diff.y + diff.z * diff.z;
            if (d2 <= best_d2) {
                best_d2 = d2;
                best_idx = static_cast<int>(i);
            }
        }

        if (best_idx >= 0) {
            const glm::vec3 muzzle = t.pos + glm::vec3(0.0f, 1.65f, 0.0f);
            const glm::vec3 target =
                combat.enemy_center(enemies[static_cast<std::size_t>(best_idx)]);
            const glm::vec3 delta = target - muzzle;
            const float dlen = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
            if (dlen > 0.1f) {
                const glm::vec3 dir = delta / dlen;
                t.yaw_deg = glm::degrees(std::atan2(dir.x, -dir.z));
                const float hdist = std::max(0.1f, std::hypot(dir.x, dir.z));
                t.pitch_deg = std::clamp(glm::degrees(std::atan2(dir.y, hdist)), -15.0f, 75.0f);

                if (t.cooldown_s <= 0.0f) {
                    t.cooldown_s = std::max(0.22f, 0.50f - 0.10f * static_cast<float>(t.level - 1));
                    const float dmg = 8.5f + 4.0f * static_cast<float>(t.level - 1);
                    combat.fire_ally_tracer(muzzle + dir * 1.3f, dir * 115.0f, dmg);
                    particles.emit_muzzle_flash(muzzle + dir * 1.3f, dir * 115.0f, rng);
                    out.turret_fired_now = true;
                }
            }
        }
    }

    if (base_hp_ <= 0.0f || combat.player_hp() <= 0.0f ||
        heli.state().engine == EngineState::Crashed) {
        outcome_ = MissionOutcome::Defeat;
        return out;
    }

    if (wave_remaining_spawns_ == 0 && combat.enemies_alive() == 0) {
        if (wave_ >= kMaxWaves) {
            outcome_ = MissionOutcome::Victory;
        } else {
            ++wave_;
            wave_remaining_spawns_ = wave_enemy_budget(wave_);
            intermission_s_ = 3.0f;
            scrap_ += 40;
            out.wave_advanced_now = true;
        }
    }

    return out;
}

} // namespace h3d
