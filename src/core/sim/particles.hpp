#pragma once

#include "core/rng/prng.hpp"

#include <array>
#include <cstddef>
#include <glm/vec3.hpp>

namespace h3d {

enum class ParticleKind {
    Dust = 0,
    Explosion,
    Smoke,
    Muzzle,
    Spark,
};

struct Particle {
    bool active = false;
    ParticleKind kind = ParticleKind::Dust;
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    float age_s = 0.0f;
    float lifetime_s = 0.5f;
    float size_m = 1.0f;
};

/// Fixed-capacity deterministic particle pool (zero per-frame heap allocations).
class ParticlePool {
  public:
    static constexpr std::size_t kCapacity = 256;

    void clear();
    void step(float dt);

    void spawn(ParticleKind kind, glm::vec3 pos, glm::vec3 vel, float lifetime_s, float size_m);
    void emit_rotor_dust(glm::vec3 heli_pos, float rotor_rpm, float agl_m, float ground_y,
                         Prng& rng);
    void emit_crash_burst(glm::vec3 pos, Prng& rng);
    void emit_explosion(glm::vec3 pos, float scale, Prng& rng);
    void emit_muzzle_flash(glm::vec3 pos, glm::vec3 forward_vel, Prng& rng);
    void emit_hit_sparks(glm::vec3 pos, Prng& rng);
    void emit_missile_smoke(glm::vec3 pos, Prng& rng);
    void emit_flare_burst(glm::vec3 pos, glm::vec3 back_vel, Prng& rng);
    void emit_boost_trail(glm::vec3 pos, glm::vec3 back_vel, Prng& rng);

    const std::array<Particle, kCapacity>& items() const {
        return pool_;
    }
    std::size_t active_count() const;

  private:
    std::array<Particle, kCapacity> pool_{};
    std::size_t next_slot_ = 0;
    float dust_accum_ = 0.0f;
};

} // namespace h3d
