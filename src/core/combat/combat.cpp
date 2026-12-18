#include "core/combat/combat.hpp"

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace h3d {

namespace {

constexpr float kPi = 3.14159265359f;

float wrap_deg(float deg) {
    deg = std::fmod(deg, 360.0f);
    if (deg < 0.0f) {
        deg += 360.0f;
    }
    return deg;
}

float turn_angle_deg(float curr_deg, float target_deg, float max_delta_deg) {
    float diff = std::fmod(target_deg - curr_deg, 360.0f);
    if (diff > 180.0f) {
        diff -= 360.0f;
    } else if (diff < -180.0f) {
        diff += 360.0f;
    }
    if (std::abs(diff) <= max_delta_deg) {
        return wrap_deg(target_deg);
    }
    return wrap_deg(curr_deg + (diff > 0.0f ? max_delta_deg : -max_delta_deg));
}

float yaw_from_dir_xz(float dx, float dz) {
    if (std::abs(dx) < 1e-5f && std::abs(dz) < 1e-5f) {
        return 0.0f;
    }
    // Forward is (+sin(yaw), 0, -cos(yaw)), matching HelicopterSim
    return wrap_deg(glm::degrees(std::atan2(dx, -dz)));
}

glm::vec3 safe_normalize(glm::vec3 v, glm::vec3 fallback) {
    const float len2 = glm::dot(v, v);
    if (len2 < 1e-8f) {
        return fallback;
    }
    return v * (1.0f / std::sqrt(len2));
}

glm::vec3 apply_cone_spread(glm::vec3 dir, float max_deg, Prng& rng) {
    if (max_deg <= 0.001f) {
        return dir;
    }
    const glm::vec3 d = safe_normalize(dir, {0.0f, 0.0f, -1.0f});
    const glm::vec3 up_ref =
        std::abs(d.y) < 0.95f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 right = safe_normalize(glm::cross(d, up_ref), {1.0f, 0.0f, 0.0f});
    const glm::vec3 up = glm::cross(right, d);

    const float phi = rng.range_float(0.0f, 2.0f * kPi);
    const float radius_rad = glm::radians(max_deg) * std::sqrt(rng.range_float(0.0f, 1.0f));
    const float s = std::sin(radius_rad);
    const float c = std::cos(radius_rad);
    return safe_normalize(d * c + (right * std::cos(phi) + up * std::sin(phi)) * s, d);
}

} // namespace

EnemySpecTable EnemySpecTable::defaults() {
    EnemySpecTable table{};
    table.specs[static_cast<std::size_t>(EnemyType::Turret)] = {
        EnemyType::Turret, 40.0f, 50.0f, 1.0f, 6.0f, false, 0.0f, 150, 1.6f, 2.4f};
    table.specs[static_cast<std::size_t>(EnemyType::AaTank)] = {
        EnemyType::AaTank, 60.0f, 60.0f, 1.2f, 10.0f, false, 4.0f, 300, 2.0f, 2.2f};
    table.specs[static_cast<std::size_t>(EnemyType::Drone)] = {
        EnemyType::Drone, 20.0f, 35.0f, 0.8f, 4.0f, true, 12.0f, 120, 1.3f, 1.4f};
    table.specs[static_cast<std::size_t>(EnemyType::EnemyHeli)] = {
        EnemyType::EnemyHeli, 90.0f, 85.0f, 1.35f, 12.0f, true, 16.0f, 500, 2.2f, 2.4f};
    return table;
}

bool segment_intersects_sphere(glm::vec3 seg_a, glm::vec3 seg_b, glm::vec3 center, float radius) {
    const glm::vec3 ab = seg_b - seg_a;
    const float ab_len2 = glm::dot(ab, ab);
    if (ab_len2 <= 1e-8f) {
        const glm::vec3 diff = seg_a - center;
        return glm::dot(diff, diff) <= radius * radius;
    }
    const float t = std::clamp(glm::dot(center - seg_a, ab) / ab_len2, 0.0f, 1.0f);
    const glm::vec3 closest = seg_a + ab * t;
    const glm::vec3 diff = closest - center;
    return glm::dot(diff, diff) <= radius * radius;
}

void CombatSim::clear() {
    for (auto& e : enemies_) {
        e = EnemyEntity{};
    }
    for (auto& p : projectiles_) {
        p = Projectile{};
    }
    next_proj_slot_ = 0;
    player_hp_ = weapons_.player_max_hp;
    mg_ammo_ = weapons_.mg_max_ammo;
    missiles_ammo_ = weapons_.missile_max_ammo;
    mg_cooldown_s_ = 0.0f;
    missile_cooldown_s_ = 0.0f;
    lock_target_idx_ = -1;
    lock_progress_ = 0.0f;
    damage_flash_alpha_ = 0.0f;
    hit_marker_timer_ = 0.0f;
    score_ = 0;
    enemies_alive_ = 0;
    enemies_total_ = 0;
}

namespace {

void init_enemy_slot(EnemyEntity& e, std::size_t slot_seed, const EnemySpawnInput& sp,
                     const EnemySpec& spec, const TerrainField& terrain) {
    e = EnemyEntity{};
    e.active = true;
    e.alive = true;
    e.type = sp.type;
    e.ai_state = AiState::Patrol;
    e.max_hp = spec.max_hp;
    e.hp = spec.max_hp;
    e.agl_m = spec.flying ? std::max(8.0f, sp.agl_m) : 0.0f;

    const float gy = terrain.height_at(sp.pos.x, sp.pos.y, true);
    e.pos = glm::vec3(sp.pos.x, gy + e.agl_m, sp.pos.y);
    e.prev_pos = e.pos;
    e.vel = glm::vec3(0.0f);
    e.yaw_deg = wrap_deg(static_cast<float>((slot_seed * 67) % 360));
    e.prev_yaw_deg = e.yaw_deg;
    e.fire_cooldown_s = spec.fire_interval_s * 0.5f;
    e.patrol_phase_s = static_cast<float>(slot_seed) * 1.37f;

    const std::size_t pcount = std::min(sp.patrol.size(), EnemyEntity::kMaxPatrolPoints);
    e.patrol_count = static_cast<std::uint8_t>(pcount);
    for (std::size_t j = 0; j < pcount; ++j) {
        e.patrol_points[j] = sp.patrol[j];
    }
    if (e.patrol_count == 0) {
        e.patrol_points[0] = sp.pos;
        e.patrol_count = 1;
    }
    e.patrol_index = (e.patrol_count > 1) ? 1 : 0;
}

} // namespace

void CombatSim::reset(const std::vector<EnemySpawnInput>& spawns, const TerrainField& terrain) {
    clear();

    const std::size_t count = std::min(spawns.size(), kMaxEnemies);
    for (std::size_t i = 0; i < count; ++i) {
        const EnemySpawnInput& sp = spawns[i];
        const EnemySpec& spec = specs_.get(sp.type);
        init_enemy_slot(enemies_[i], i, sp, spec, terrain);
        ++enemies_alive_;
        ++enemies_total_;
    }
}

bool CombatSim::spawn_runtime_enemy(EnemyType type, glm::vec2 xz, float agl_m,
                                    const TerrainField& terrain) {
    int chosen = -1;
    for (std::size_t i = 0; i < kMaxEnemies; ++i) {
        if (!enemies_[i].active || !enemies_[i].alive) {
            chosen = static_cast<int>(i);
            if (!enemies_[i].active) {
                break;
            }
        }
    }
    if (chosen < 0) {
        return false;
    }
    EnemySpawnInput sp{};
    sp.type = type;
    sp.pos = xz;
    sp.agl_m = agl_m;
    const EnemySpec& spec = specs_.get(type);
    init_enemy_slot(enemies_[static_cast<std::size_t>(chosen)],
                    static_cast<std::size_t>(enemies_total_), sp, spec, terrain);
    ++enemies_alive_;
    ++enemies_total_;
    return true;
}

glm::vec3 CombatSim::enemy_center(const EnemyEntity& e) const {
    const EnemySpec& spec = specs_.get(e.type);
    return e.pos + glm::vec3(0.0f, spec.hit_height_m * 0.5f, 0.0f);
}

void CombatSim::add_score(int points) {
    if (points > 0) {
        score_ += points;
    }
}

void CombatSim::set_resources(float hp, int mg_ammo, int missiles_ammo) {
    player_hp_ = std::clamp(hp, 0.0f, weapons_.player_max_hp);
    mg_ammo_ = std::clamp(mg_ammo, 0, weapons_.mg_max_ammo);
    missiles_ammo_ = std::clamp(missiles_ammo, 0, weapons_.missile_max_ammo);
}

void CombatSim::fire_ally_tracer(glm::vec3 pos, glm::vec3 vel, float damage) {
    spawn_projectile(true, ProjectileKind::MgBullet, pos, vel, damage, 1.2f, -1);
}

void CombatSim::march_patrol_enemies_toward(glm::vec2 goal_xz, float dt,
                                            const TerrainField& terrain) {
    for (auto& e : enemies_) {
        if (!e.active || !e.alive || e.type == EnemyType::Turret) {
            continue;
        }
        const glm::vec2 delta = goal_xz - glm::vec2(e.pos.x, e.pos.z);
        const float dist = std::hypot(delta.x, delta.y);
        if (dist <= 9.0f) {
            continue;
        }
        const glm::vec2 dir = delta / dist;
        const float spd = std::max(3.5f, specs_.get(e.type).speed_mps * 0.65f);
        e.pos.x += dir.x * spd * dt;
        e.pos.z += dir.y * spd * dt;
        e.yaw_deg = turn_angle_deg(e.yaw_deg, yaw_from_dir_xz(dir.x, dir.y), 140.0f * dt);
        const float gy = terrain.height_at(e.pos.x, e.pos.z, true);
        if (e.type == EnemyType::AaTank) {
            e.pos.y = gy;
        } else {
            const float target_y = gy + std::max(10.0f, e.agl_m);
            e.pos.y += (target_y - e.pos.y) * std::min(1.0f, 3.0f * dt);
        }
    }
}

int CombatSim::active_projectile_count() const {
    int count = 0;
    for (const auto& p : projectiles_) {
        if (p.active) {
            ++count;
        }
    }
    return count;
}

void CombatSim::spawn_projectile(bool from_player, ProjectileKind kind, glm::vec3 pos,
                                 glm::vec3 vel, float damage, float lifetime_s,
                                 int target_enemy_idx) {
    for (std::size_t i = 0; i < kMaxProjectiles; ++i) {
        const std::size_t idx = (next_proj_slot_ + i) % kMaxProjectiles;
        if (!projectiles_[idx].active) {
            Projectile& p = projectiles_[idx];
            p.active = true;
            p.from_player = from_player;
            p.kind = kind;
            p.prev_pos = pos;
            p.pos = pos;
            p.vel = vel;
            p.damage = damage;
            p.age_s = 0.0f;
            p.lifetime_s = lifetime_s;
            p.smoke_accum_s = 0.0f;
            p.target_enemy_idx = target_enemy_idx;
            next_proj_slot_ = (idx + 1) % kMaxProjectiles;
            return;
        }
    }
    Projectile& p = projectiles_[next_proj_slot_];
    p.active = true;
    p.from_player = from_player;
    p.kind = kind;
    p.prev_pos = pos;
    p.pos = pos;
    p.vel = vel;
    p.damage = damage;
    p.age_s = 0.0f;
    p.lifetime_s = lifetime_s;
    p.smoke_accum_s = 0.0f;
    p.target_enemy_idx = target_enemy_idx;
    next_proj_slot_ = (next_proj_slot_ + 1) % kMaxProjectiles;
}

glm::vec3 CombatSim::compute_crosshair_aim_dir(const HelicopterState& heli, glm::vec3 cam_pos,
                                               glm::vec3 cam_target,
                                               const TerrainField& terrain) const {
    const float yaw_rad = glm::radians(heli.yaw_deg);
    const glm::vec3 heli_fwd(std::sin(yaw_rad), 0.0f, -std::cos(yaw_rad));
    const glm::vec3 muzzle = heli.pos + heli_fwd * 1.6f + glm::vec3(0.0f, -0.35f, 0.0f);

    const glm::vec3 cam_dir = safe_normalize(cam_target - cam_pos, heli_fwd);
    if (glm::dot(cam_dir, heli_fwd) < -0.5f) {
        return safe_normalize(heli_fwd + glm::vec3(0.0f, -0.14f, 0.0f), heli_fwd);
    }

    float best_dist = weapons_.missile_range_m;
    bool hit_any = false;

    // 1. Check enemies near center camera ray so crosshair snaps accurately onto targets
    for (const auto& e : enemies_) {
        if (!e.active || !e.alive) {
            continue;
        }
        const glm::vec3 center = enemy_center(e);
        const glm::vec3 to_e = center - cam_pos;
        const float proj = glm::dot(to_e, cam_dir);
        if (proj < 2.0f || proj > best_dist) {
            continue;
        }
        const float radius = specs_.get(e.type).hit_radius_m + 0.9f;
        const glm::vec3 perp = to_e - cam_dir * proj;
        if (glm::dot(perp, perp) <= radius * radius) {
            best_dist = proj;
            hit_any = true;
        }
    }

    // 2. Raymarch terrain along center crosshair ray
    for (float d = 4.0f; d < best_dist; d += 3.0f) {
        const glm::vec3 sample_p = cam_pos + cam_dir * d;
        const float gy = terrain.height_at(sample_p.x, sample_p.z, true);
        if (sample_p.y <= gy) {
            best_dist = d;
            hit_any = true;
            break;
        }
    }

    const float aim_dist = hit_any ? best_dist : 90.0f;
    const glm::vec3 aim_point = cam_pos + cam_dir * aim_dist;
    const glm::vec3 base_dir = safe_normalize(aim_point - muzzle, heli_fwd);

    // 3. Soft aim-assist: gently magnetize MG aim toward closest alive enemy inside a 7.5 deg cone
    constexpr float kSoftAssistConeDeg = 7.5f;
    const float min_cos = std::cos(glm::radians(kSoftAssistConeDeg));
    const float max_range2 = weapons_.missile_range_m * weapons_.missile_range_m;
    float best_cos = min_cos;
    glm::vec3 assist_target_center{0.0f};
    bool has_assist_target = false;

    for (const auto& e : enemies_) {
        if (!e.active || !e.alive) {
            continue;
        }
        const glm::vec3 center = enemy_center(e);
        const glm::vec3 to_e = center - cam_pos;
        const float dist2 = glm::dot(to_e, to_e);
        if (dist2 < 4.0f || dist2 > max_range2) {
            continue;
        }
        const float c = glm::dot(to_e / std::sqrt(dist2), cam_dir);
        if (c >= best_cos) {
            best_cos = c;
            assist_target_center = center;
            has_assist_target = true;
        }
    }

    if (has_assist_target) {
        const glm::vec3 target_dir = safe_normalize(assist_target_center - muzzle, base_dir);
        const float t =
            std::clamp((best_cos - min_cos) / std::max(1e-4f, 1.0f - min_cos), 0.0f, 1.0f);
        const float weight = 0.45f + 0.55f * t;
        return safe_normalize(base_dir + (target_dir - base_dir) * weight, base_dir);
    }

    return base_dir;
}

void CombatSim::update_lock_on(float dt, glm::vec3 muzzle_pos, glm::vec3 aim_dir) {
    if (missiles_ammo_ <= 0) {
        lock_target_idx_ = -1;
        lock_progress_ = 0.0f;
        return;
    }

    const float min_cos = std::cos(glm::radians(weapons_.missile_lock_cone_deg));
    const float max_range2 = weapons_.missile_range_m * weapons_.missile_range_m;

    // Keep current lock target if still inside lock cone + range
    if (lock_target_idx_ >= 0 && lock_target_idx_ < static_cast<int>(kMaxEnemies)) {
        const EnemyEntity& cur = enemies_[static_cast<std::size_t>(lock_target_idx_)];
        if (cur.active && cur.alive) {
            const glm::vec3 to_cur = enemy_center(cur) - muzzle_pos;
            const float dist2 = glm::dot(to_cur, to_cur);
            if (dist2 > 1.0f && dist2 <= max_range2) {
                const float c = glm::dot(safe_normalize(to_cur, aim_dir), aim_dir);
                if (c >= min_cos) {
                    lock_progress_ = std::min(
                        1.0f, lock_progress_ + dt / std::max(0.05f, weapons_.missile_lock_time_s));
                    return;
                }
            }
        }
    }

    // Find best new candidate within cone & range
    int best_idx = -1;
    float best_cos = min_cos;
    for (std::size_t i = 0; i < kMaxEnemies; ++i) {
        const EnemyEntity& e = enemies_[i];
        if (!e.active || !e.alive) {
            continue;
        }
        const glm::vec3 to_e = enemy_center(e) - muzzle_pos;
        const float dist2 = glm::dot(to_e, to_e);
        if (dist2 <= 1.0f || dist2 > max_range2) {
            continue;
        }
        const float c = glm::dot(safe_normalize(to_e, aim_dir), aim_dir);
        if (c > best_cos) {
            best_cos = c;
            best_idx = static_cast<int>(i);
        }
    }

    if (best_idx >= 0) {
        lock_target_idx_ = best_idx;
        lock_progress_ = std::min(1.0f, dt / std::max(0.05f, weapons_.missile_lock_time_s));
    } else {
        lock_target_idx_ = -1;
        lock_progress_ = 0.0f;
    }
}

void CombatSim::update_enemies(float dt, const HelicopterState& heli, const TerrainField& terrain,
                               ParticlePool& particles, Prng& rng) {
    const bool player_targetable = (player_hp_ > 0.0f) && (heli.engine != EngineState::Crashed);

    for (std::size_t i = 0; i < kMaxEnemies; ++i) {
        EnemyEntity& e = enemies_[i];
        if (!e.active || !e.alive) {
            continue;
        }

        e.prev_pos = e.pos;
        e.prev_yaw_deg = e.yaw_deg;
        e.hit_flash_s = std::max(0.0f, e.hit_flash_s - dt);
        e.fire_cooldown_s = std::max(0.0f, e.fire_cooldown_s - dt);
        e.patrol_phase_s += dt;

        if (e.type == EnemyType::Drone || e.type == EnemyType::EnemyHeli) {
            e.rotor_deg =
                wrap_deg(e.rotor_deg + (e.type == EnemyType::EnemyHeli ? 820.0f : 960.0f) * dt);
        }

        const EnemySpec& spec = specs_.get(e.type);
        const glm::vec3 my_center = enemy_center(e);
        const glm::vec3 to_player = heli.pos - my_center;
        const float dist_to_player = glm::length(to_player);

        const float alert_radius = (e.type == EnemyType::Drone || e.type == EnemyType::EnemyHeli)
                                       ? std::max(spec.range_m * 1.75f, 65.0f)
                                       : spec.range_m * 1.35f;

        if (!player_targetable) {
            e.ai_state = AiState::Patrol;
        } else {
            switch (e.ai_state) {
            case AiState::Patrol:
                if (dist_to_player <= alert_radius) {
                    e.ai_state = AiState::Alert;
                    e.alert_timer_s = 0.35f;
                }
                break;
            case AiState::Alert:
                e.alert_timer_s = std::max(0.0f, e.alert_timer_s - dt);
                if (dist_to_player > alert_radius * 1.25f) {
                    e.ai_state = AiState::Patrol;
                } else if (dist_to_player <= spec.range_m && e.alert_timer_s <= 0.0f) {
                    e.ai_state = AiState::Attack;
                }
                break;
            case AiState::Attack:
                if (dist_to_player > spec.range_m * 1.15f) {
                    e.ai_state = AiState::Alert;
                    e.alert_timer_s = 0.15f;
                }
                break;
            }
        }

        // Movement & facing by AI state and enemy type
        if (e.ai_state == AiState::Patrol) {
            if (e.type == EnemyType::Turret) {
                e.yaw_deg = wrap_deg(e.yaw_deg + 26.0f * dt);
                e.turret_pitch_deg = 0.0f;
            } else if (e.type == EnemyType::AaTank) {
                if (e.patrol_count > 1 && spec.speed_mps > 0.0f) {
                    const glm::vec2 wp = e.patrol_points[e.patrol_index];
                    const glm::vec2 cur_xz(e.pos.x, e.pos.z);
                    const glm::vec2 delta = wp - cur_xz;
                    const float dist = std::hypot(delta.x, delta.y);
                    if (dist < 1.0f) {
                        e.patrol_index =
                            static_cast<std::uint8_t>((e.patrol_index + 1) % e.patrol_count);
                    } else {
                        const glm::vec2 dir = delta / dist;
                        e.pos.x += dir.x * spec.speed_mps * dt;
                        e.pos.z += dir.y * spec.speed_mps * dt;
                        e.yaw_deg =
                            turn_angle_deg(e.yaw_deg, yaw_from_dir_xz(dir.x, dir.y), 110.0f * dt);
                    }
                }
                e.pos.y = terrain.height_at(e.pos.x, e.pos.z, true);
                e.turret_pitch_deg = 0.0f;
            } else if (e.type == EnemyType::Drone || e.type == EnemyType::EnemyHeli) {
                glm::vec2 target_xz(e.pos.x, e.pos.z);
                const float orbit_r = (e.type == EnemyType::EnemyHeli) ? 18.0f : 7.0f;
                if (e.patrol_count > 1) {
                    const glm::vec2 wp = e.patrol_points[e.patrol_index];
                    const glm::vec2 delta = wp - glm::vec2(e.pos.x, e.pos.z);
                    if (std::hypot(delta.x, delta.y) < 1.8f) {
                        e.patrol_index =
                            static_cast<std::uint8_t>((e.patrol_index + 1) % e.patrol_count);
                    }
                    target_xz = e.patrol_points[e.patrol_index];
                } else {
                    const glm::vec2 center = e.patrol_points[0];
                    target_xz = center + glm::vec2(std::cos(e.patrol_phase_s * 0.65f) * orbit_r,
                                                   std::sin(e.patrol_phase_s * 0.65f) * orbit_r);
                }
                const glm::vec2 delta = target_xz - glm::vec2(e.pos.x, e.pos.z);
                const float dlen = std::hypot(delta.x, delta.y);
                if (dlen > 0.25f) {
                    const glm::vec2 dir = delta / dlen;
                    const float spd = std::min(spec.speed_mps * 0.55f, dlen / std::max(dt, 0.01f));
                    e.pos.x += dir.x * spd * dt;
                    e.pos.z += dir.y * spd * dt;
                    e.yaw_deg =
                        turn_angle_deg(e.yaw_deg, yaw_from_dir_xz(dir.x, dir.y), 160.0f * dt);
                }
                const float gy = terrain.height_at(e.pos.x, e.pos.z, true);
                const float target_y = gy + e.agl_m + std::sin(e.patrol_phase_s * 2.1f) * 0.6f;
                e.pos.y += (target_y - e.pos.y) * std::min(1.0f, 4.0f * dt);
            }
        } else {
            // Alert or Attack: track player
            const float desired_yaw = yaw_from_dir_xz(to_player.x, to_player.z);
            const float turn_spd =
                (e.type == EnemyType::Drone || e.type == EnemyType::EnemyHeli) ? 200.0f : 150.0f;
            e.yaw_deg = turn_angle_deg(e.yaw_deg, desired_yaw, turn_spd * dt);

            const float horiz_dist = std::max(0.1f, std::hypot(to_player.x, to_player.z));
            e.turret_pitch_deg =
                std::clamp(glm::degrees(std::atan2(to_player.y, horiz_dist)), -15.0f, 75.0f);

            if (e.type == EnemyType::AaTank) {
                e.pos.y = terrain.height_at(e.pos.x, e.pos.z, true);
            } else if (e.type == EnemyType::Drone || e.type == EnemyType::EnemyHeli) {
                const glm::vec2 horiz(to_player.x, to_player.z);
                const float hlen = std::hypot(horiz.x, horiz.y);
                const float max_ring = (e.type == EnemyType::EnemyHeli) ? 45.0f : 20.0f;
                const float min_ring = (e.type == EnemyType::EnemyHeli) ? 26.0f : 12.0f;
                glm::vec2 move_dir(0.0f);
                if (hlen > max_ring) {
                    move_dir = horiz / hlen;
                } else if (hlen > 1.0f && hlen < min_ring) {
                    move_dir = -horiz / hlen;
                } else if (hlen > 1.0f) {
                    // Strafe tangentially around player
                    move_dir = glm::vec2(-horiz.y, horiz.x) / hlen;
                }
                e.pos.x += move_dir.x * spec.speed_mps * dt;
                e.pos.z += move_dir.y * spec.speed_mps * dt;

                const float gy = terrain.height_at(e.pos.x, e.pos.z, true);
                const float min_alt = (e.type == EnemyType::EnemyHeli) ? 10.0f : 5.0f;
                const float target_y = std::max(gy + min_alt, heli.pos.y + 2.0f);
                e.pos.y += (target_y - e.pos.y) * std::min(1.0f, 3.5f * dt);
            }

            if (e.ai_state == AiState::Attack && player_targetable && e.fire_cooldown_s <= 0.0f &&
                dist_to_player <= spec.range_m) {
                e.fire_cooldown_s = spec.fire_interval_s;
                ++e.fire_count;

                const glm::vec3 muzzle =
                    my_center + safe_normalize(to_player, {0.0f, 1.0f, 0.0f}) * 1.6f;
                if (e.type == EnemyType::EnemyHeli && (e.fire_count % 3) == 0) {
                    const glm::vec3 launch_dir =
                        safe_normalize(heli.pos - muzzle, {0.0f, 0.0f, -1.0f});
                    spawn_projectile(false, ProjectileKind::Missile, muzzle, launch_dir * 28.0f,
                                     spec.damage * 1.5f, 4.5f, -1);
                    particles.emit_muzzle_flash(muzzle, launch_dir * 28.0f, rng);
                } else {
                    const glm::vec3 shot_dir = apply_cone_spread(
                        safe_normalize(heli.pos - muzzle, {0.0f, 0.0f, -1.0f}), 3.2f, rng);
                    const float proj_speed = 65.0f;
                    spawn_projectile(false, ProjectileKind::EnemyTracer, muzzle,
                                     shot_dir * proj_speed, spec.damage, 2.2f, -1);
                    particles.emit_muzzle_flash(muzzle, shot_dir * proj_speed, rng);
                }
            }
        }
    }
}

void CombatSim::update_projectiles(float dt, HelicopterState& heli, const TerrainField& terrain,
                                   ParticlePool& particles, Prng& rng,
                                   CombatStepEvents& out_events) {
    for (auto& p : projectiles_) {
        if (!p.active) {
            continue;
        }
        p.age_s += dt;
        if (p.age_s >= p.lifetime_s) {
            p.active = false;
            continue;
        }

        p.prev_pos = p.pos;

        // Homing missile guidance + smoke trail (player or enemy homing)
        if (p.kind == ProjectileKind::Missile) {
            bool has_goal = false;
            glm::vec3 goal_pos{0.0f};
            if (p.from_player) {
                if (p.target_enemy_idx >= 0 && p.target_enemy_idx < static_cast<int>(kMaxEnemies)) {
                    const EnemyEntity& tgt = enemies_[static_cast<std::size_t>(p.target_enemy_idx)];
                    if (tgt.active && tgt.alive) {
                        goal_pos = enemy_center(tgt);
                        has_goal = true;
                    }
                }
            } else {
                // Enemy homing missiles get distracted by active flares!
                if (heli.flare_active_s > 0.0f) {
                    goal_pos = heli.flare_decoy_pos;
                    has_goal = true;
                } else if (player_hp_ > 0.0f && heli.engine != EngineState::Crashed) {
                    goal_pos = heli.pos;
                    has_goal = true;
                }
            }

            if (has_goal) {
                const glm::vec3 desired =
                    safe_normalize(goal_pos - p.pos, safe_normalize(p.vel, {0.0f, 0.0f, -1.0f}));
                const glm::vec3 cur_dir = safe_normalize(p.vel, desired);
                const float turn_rate_deg =
                    p.from_player ? weapons_.missile_turn_rate_deg_s : 95.0f;
                const float max_rad = glm::radians(turn_rate_deg * dt);
                const float cos_a = std::clamp(glm::dot(cur_dir, desired), -1.0f, 1.0f);
                const float ang = std::acos(cos_a);
                glm::vec3 new_dir = desired;
                if (ang > max_rad && ang > 1e-4f) {
                    const float t = max_rad / ang;
                    new_dir = safe_normalize(cur_dir * (1.0f - t) + desired * t, desired);
                }
                const float speed = p.from_player ? weapons_.missile_speed_mps : 28.0f;
                p.vel = new_dir * speed;
            }
            p.smoke_accum_s += dt;
            if (p.smoke_accum_s >= 0.04f) {
                p.smoke_accum_s -= 0.04f;
                particles.emit_missile_smoke(p.pos, rng);
            }
        }

        p.pos += p.vel * dt;

        // Enemy missile hits active flare decoy
        if (!p.from_player && p.kind == ProjectileKind::Missile && heli.flare_active_s > 0.0f &&
            segment_intersects_sphere(p.prev_pos, p.pos, heli.flare_decoy_pos, 1.85f)) {
            particles.emit_explosion(p.pos, 0.7f, rng);
            p.active = false;
            continue;
        }

        // Terrain collision check
        const float gy = terrain.height_at(p.pos.x, p.pos.z, true);
        if (p.pos.y <= gy) {
            p.pos.y = gy;
            if (p.kind == ProjectileKind::Missile) {
                particles.emit_explosion(p.pos, 0.85f, rng);
                out_events.camera_shake += 0.25f;
            } else {
                particles.emit_hit_sparks(p.pos, rng);
            }
            p.active = false;
            continue;
        }

        if (p.from_player) {
            const float proj_pad = (p.kind == ProjectileKind::Missile) ? 0.65f : 0.2f;
            bool hit = false;
            for (auto& e : enemies_) {
                if (!e.active || !e.alive) {
                    continue;
                }
                const EnemySpec& spec = specs_.get(e.type);
                const glm::vec3 center = enemy_center(e);
                if (segment_intersects_sphere(p.prev_pos, p.pos, center,
                                              spec.hit_radius_m + proj_pad)) {
                    e.hp -= p.damage;
                    e.hit_flash_s = 0.12f;
                    if (e.ai_state == AiState::Patrol) {
                        e.ai_state = AiState::Alert;
                        e.alert_timer_s = 0.1f;
                    }
                    hit_marker_timer_ = 0.14f;
                    out_events.hit_marker_triggered = true;

                    if (p.kind == ProjectileKind::Missile) {
                        particles.emit_explosion(center, 0.9f, rng);
                        out_events.camera_shake += 0.35f;
                    } else {
                        particles.emit_hit_sparks(p.pos, rng);
                    }

                    if (e.hp <= 0.0f) {
                        e.hp = 0.0f;
                        e.alive = false;
                        --enemies_alive_;
                        ++out_events.enemies_killed_now;
                        out_events.score_gained += spec.score;
                        score_ += spec.score;
                        particles.emit_explosion(center, 1.15f, rng);
                        out_events.camera_shake += 0.45f;
                    }

                    p.active = false;
                    hit = true;
                    break;
                }
            }
            if (hit) {
                continue;
            }
        } else {
            // Enemy projectile vs player helicopter
            if (player_hp_ > 0.0f && heli.engine != EngineState::Crashed &&
                segment_intersects_sphere(p.prev_pos, p.pos, heli.pos, 1.55f)) {
                player_hp_ = std::max(0.0f, player_hp_ - p.damage);
                damage_flash_alpha_ = std::min(1.0f, damage_flash_alpha_ + 0.72f);
                out_events.damage_flash_triggered = damage_flash_alpha_;
                out_events.camera_shake += 0.35f;
                particles.emit_hit_sparks(p.pos, rng);
                p.active = false;

                if (player_hp_ <= 0.0f) {
                    out_events.player_killed_now = true;
                    out_events.camera_shake += 0.65f;
                    particles.emit_explosion(heli.pos, 1.25f, rng);
                    if (heli.agl_m > 0.25f) {
                        heli.engine = EngineState::Falling;
                    } else {
                        heli.engine = EngineState::Crashed;
                        heli.rotor_rpm = 0.0f;
                        heli.vel = glm::vec3(0.0f);
                        heli.crash_just_triggered = true;
                    }
                }
                continue;
            }
        }
    }
}

CombatStepEvents CombatSim::step(float dt, const CombatInput& input, HelicopterState& heli,
                                 const TerrainField& terrain, ParticlePool& particles, Prng& rng) {
    CombatStepEvents events{};

    mg_cooldown_s_ = std::max(0.0f, mg_cooldown_s_ - dt);
    missile_cooldown_s_ = std::max(0.0f, missile_cooldown_s_ - dt);
    damage_flash_alpha_ = std::max(0.0f, damage_flash_alpha_ - dt * 2.4f);
    hit_marker_timer_ = std::max(0.0f, hit_marker_timer_ - dt);

    // Sync HP when physics crashes helicopter (terrain/prop crash or mid-air engine shutoff)
    if ((heli.engine == EngineState::Crashed || heli.crash_just_triggered) && player_hp_ > 0.0f) {
        player_hp_ = 0.0f;
        damage_flash_alpha_ = 1.0f;
        events.damage_flash_triggered = 1.0f;
        events.player_killed_now = true;
        events.camera_shake += 0.75f;
    }

    const float yaw_rad = glm::radians(heli.yaw_deg);
    const glm::vec3 heli_fwd(std::sin(yaw_rad), 0.0f, -std::cos(yaw_rad));
    const glm::vec3 heli_right(std::cos(yaw_rad), 0.0f, std::sin(yaw_rad));
    const glm::vec3 aim_dir = safe_normalize(input.aim_dir, heli_fwd);
    const glm::vec3 muzzle_pos = heli.pos + heli_fwd * 1.6f + glm::vec3(0.0f, -0.35f, 0.0f);

    const bool can_fire =
        (player_hp_ > 0.0f) && (heli.engine == EngineState::On ||
                                (heli.engine == EngineState::Spooling && heli.rotor_rpm >= 0.85f));

    if (can_fire) {
        update_lock_on(dt, muzzle_pos, aim_dir);

        if (input.fire_primary && mg_ammo_ > 0 && mg_cooldown_s_ <= 0.0f) {
            mg_cooldown_s_ = 1.0f / std::max(1.0f, weapons_.mg_fire_rate_hz);
            --mg_ammo_;

            const glm::vec3 bullet_dir = apply_cone_spread(aim_dir, weapons_.mg_spread_deg, rng);
            const glm::vec3 bullet_vel = bullet_dir * weapons_.mg_speed_mps;
            spawn_projectile(true, ProjectileKind::MgBullet, muzzle_pos, bullet_vel,
                             weapons_.mg_damage, weapons_.mg_lifetime_s, -1);
            particles.emit_muzzle_flash(muzzle_pos + aim_dir * 0.35f, bullet_vel, rng);
            events.camera_shake += 0.06f;
        }

        if (input.fire_secondary && missiles_ammo_ > 0 && missile_cooldown_s_ <= 0.0f) {
            missile_cooldown_s_ = weapons_.missile_cooldown_s;
            --missiles_ammo_;

            const float side = (missiles_ammo_ % 2 == 0) ? 1.05f : -1.05f;
            const glm::vec3 rail_pos =
                heli.pos + heli_right * side + heli_fwd * 0.6f + glm::vec3(0.0f, -0.4f, 0.0f);
            const int tgt_idx = lock_ready() ? lock_target_idx_ : -1;
            const glm::vec3 missile_dir =
                (tgt_idx >= 0)
                    ? safe_normalize(enemy_center(enemies_[static_cast<std::size_t>(tgt_idx)]) -
                                         rail_pos,
                                     aim_dir)
                    : aim_dir;
            spawn_projectile(true, ProjectileKind::Missile, rail_pos,
                             missile_dir * weapons_.missile_speed_mps, weapons_.missile_damage,
                             weapons_.missile_lifetime_s, tgt_idx);
            particles.emit_muzzle_flash(rail_pos, missile_dir * weapons_.missile_speed_mps, rng);
            events.camera_shake += 0.22f;

            if (tgt_idx >= 0) {
                lock_progress_ = 0.0f;
            }
        }
    } else {
        lock_target_idx_ = -1;
        lock_progress_ = 0.0f;
    }

    update_enemies(dt, heli, terrain, particles, rng);
    update_projectiles(dt, heli, terrain, particles, rng, events);

    return events;
}

} // namespace h3d
