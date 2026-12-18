#pragma once

#include "core/flight/helicopter.hpp"
#include "core/rng/prng.hpp"
#include "core/sim/particles.hpp"
#include "core/world/terrain.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace h3d {

enum class EnemyType : std::uint8_t {
    Turret = 0,
    AaTank = 1,
    Drone = 2,
    EnemyHeli = 3,
};

enum class AiState : std::uint8_t {
    Patrol = 0,
    Alert = 1,
    Attack = 2,
};

struct EnemySpec {
    EnemyType type = EnemyType::Turret;
    float max_hp = 40.0f;
    float range_m = 50.0f;
    float fire_interval_s = 1.0f;
    float damage = 6.0f;
    bool flying = false;
    float speed_mps = 0.0f;
    int score = 150;
    float hit_radius_m = 1.6f;
    float hit_height_m = 2.4f;
};

struct EnemySpecTable {
    std::array<EnemySpec, 4> specs{};

    static EnemySpecTable defaults();
    const EnemySpec& get(EnemyType type) const {
        return specs[static_cast<std::size_t>(type)];
    }
};

struct WeaponTuning {
    float player_max_hp = 100.0f;

    float mg_fire_rate_hz = 10.0f;
    int mg_max_ammo = 120;
    float mg_damage = 8.0f;
    float mg_spread_deg = 1.5f;
    float mg_speed_mps = 120.0f;
    float mg_lifetime_s = 1.4f;

    int missile_max_ammo = 6;
    float missile_damage = 60.0f;
    float missile_speed_mps = 40.0f;
    float missile_lock_cone_deg = 12.0f;
    float missile_lock_time_s = 1.0f;
    float missile_range_m = 150.0f;
    float missile_cooldown_s = 0.4f;
    float missile_turn_rate_deg_s = 160.0f;
    float missile_lifetime_s = 4.2f;
};

struct EnemySpawnInput {
    EnemyType type = EnemyType::Turret;
    glm::vec2 pos{0.0f};
    float agl_m = 0.0f;
    std::vector<glm::vec2> patrol;
};

enum class ProjectileKind : std::uint8_t {
    MgBullet = 0,
    Missile = 1,
    EnemyTracer = 2,
};

struct Projectile {
    bool active = false;
    bool from_player = true;
    ProjectileKind kind = ProjectileKind::MgBullet;
    glm::vec3 prev_pos{0.0f};
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    float damage = 8.0f;
    float age_s = 0.0f;
    float lifetime_s = 1.4f;
    float smoke_accum_s = 0.0f;
    int target_enemy_idx = -1;
};

struct EnemyEntity {
    static constexpr std::size_t kMaxPatrolPoints = 8;

    bool active = false;
    bool alive = false;
    EnemyType type = EnemyType::Turret;
    AiState ai_state = AiState::Patrol;

    glm::vec3 prev_pos{0.0f};
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};

    float prev_yaw_deg = 0.0f;
    float yaw_deg = 0.0f;
    float turret_pitch_deg = 0.0f;
    float rotor_deg = 0.0f;

    float hp = 40.0f;
    float max_hp = 40.0f;
    float agl_m = 0.0f;
    float alert_timer_s = 0.0f;
    float fire_cooldown_s = 0.0f;
    float hit_flash_s = 0.0f;
    float patrol_phase_s = 0.0f;

    std::array<glm::vec2, kMaxPatrolPoints> patrol_points{};
    std::uint8_t patrol_count = 0;
    std::uint8_t patrol_index = 0;
    std::uint8_t fire_count = 0;
};

struct CombatInput {
    bool fire_primary = false;
    bool fire_secondary = false;
    glm::vec3 aim_dir{0.0f, 0.0f, -1.0f};
};

struct CombatStepEvents {
    float camera_shake = 0.0f;
    float damage_flash_triggered = 0.0f;
    bool hit_marker_triggered = false;
    bool player_killed_now = false;
    int enemies_killed_now = 0;
    int score_gained = 0;
};

/// Pure segment-sphere intersection test (exposed for unit tests and collision queries).
bool segment_intersects_sphere(glm::vec3 seg_a, glm::vec3 seg_b, glm::vec3 center, float radius);

/// Fixed-capacity zero-allocation combat simulation: player weapons, projectile pool, and enemy
/// FSM.
class CombatSim {
  public:
    static constexpr std::size_t kMaxEnemies = 64;
    static constexpr std::size_t kMaxProjectiles = 160;

    explicit CombatSim(WeaponTuning weapons = {}, EnemySpecTable specs = EnemySpecTable::defaults())
        : weapons_(weapons), specs_(specs) {
        clear();
    }

    void set_weapon_tuning(const WeaponTuning& weapons) {
        weapons_ = weapons;
    }
    void set_enemy_specs(const EnemySpecTable& specs) {
        specs_ = specs;
    }

    const WeaponTuning& weapons() const {
        return weapons_;
    }
    const EnemySpecTable& enemy_specs() const {
        return specs_;
    }

    void clear();
    void reset(const std::vector<EnemySpawnInput>& spawns, const TerrainField& terrain);
    bool spawn_runtime_enemy(EnemyType type, glm::vec2 xz, float agl_m,
                             const TerrainField& terrain);

    CombatStepEvents step(float dt, const CombatInput& input, HelicopterState& heli,
                          const TerrainField& terrain, ParticlePool& particles, Prng& rng);

    /// Computes crosshair-aligned aim direction from chase camera toward terrain or enemies.
    glm::vec3 compute_crosshair_aim_dir(const HelicopterState& heli, glm::vec3 cam_pos,
                                        glm::vec3 cam_target, const TerrainField& terrain) const;

    const std::array<EnemyEntity, kMaxEnemies>& enemies() const {
        return enemies_;
    }
    const std::array<Projectile, kMaxProjectiles>& projectiles() const {
        return projectiles_;
    }

    float player_hp() const {
        return player_hp_;
    }
    float player_max_hp() const {
        return weapons_.player_max_hp;
    }
    int mg_ammo() const {
        return mg_ammo_;
    }
    int mg_max_ammo() const {
        return weapons_.mg_max_ammo;
    }
    int missiles_ammo() const {
        return missiles_ammo_;
    }
    int missiles_max_ammo() const {
        return weapons_.missile_max_ammo;
    }
    int score() const {
        return score_;
    }
    int enemies_alive() const {
        return enemies_alive_;
    }
    int enemies_total() const {
        return enemies_total_;
    }
    int active_projectile_count() const;

    int lock_target_index() const {
        return lock_target_idx_;
    }
    float lock_progress() const {
        return lock_progress_;
    }
    bool lock_ready() const {
        return lock_target_idx_ >= 0 && lock_progress_ >= 1.0f;
    }
    float damage_flash_alpha() const {
        return damage_flash_alpha_;
    }
    float hit_marker_timer() const {
        return hit_marker_timer_;
    }

    void add_score(int points);
    void set_resources(float hp, int mg_ammo, int missiles_ammo);
    void fire_ally_tracer(glm::vec3 pos, glm::vec3 vel, float damage);
    void march_patrol_enemies_toward(glm::vec2 goal_xz, float dt, const TerrainField& terrain);

    glm::vec3 enemy_center(const EnemyEntity& e) const;

  private:
    void spawn_projectile(bool from_player, ProjectileKind kind, glm::vec3 pos, glm::vec3 vel,
                          float damage, float lifetime_s, int target_enemy_idx);
    void update_lock_on(float dt, glm::vec3 muzzle_pos, glm::vec3 aim_dir);
    void update_enemies(float dt, const HelicopterState& heli, const TerrainField& terrain,
                        ParticlePool& particles, Prng& rng);
    void update_projectiles(float dt, HelicopterState& heli, const TerrainField& terrain,
                            ParticlePool& particles, Prng& rng, CombatStepEvents& out_events);

    WeaponTuning weapons_{};
    EnemySpecTable specs_{};

    std::array<EnemyEntity, kMaxEnemies> enemies_{};
    std::array<Projectile, kMaxProjectiles> projectiles_{};
    std::size_t next_proj_slot_ = 0;

    float player_hp_ = 100.0f;
    int mg_ammo_ = 120;
    int missiles_ammo_ = 6;
    float mg_cooldown_s_ = 0.0f;
    float missile_cooldown_s_ = 0.0f;

    int lock_target_idx_ = -1;
    float lock_progress_ = 0.0f;
    float damage_flash_alpha_ = 0.0f;
    float hit_marker_timer_ = 0.0f;

    int score_ = 0;
    int enemies_alive_ = 0;
    int enemies_total_ = 0;
};

} // namespace h3d
