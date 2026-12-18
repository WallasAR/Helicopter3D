#include "core/sim/particles.hpp"

#include <algorithm>
#include <cmath>

namespace h3d {

void ParticlePool::clear() {
    for (auto& p : pool_) {
        p.active = false;
    }
    next_slot_ = 0;
    dust_accum_ = 0.0f;
}

void ParticlePool::spawn(ParticleKind kind, glm::vec3 pos, glm::vec3 vel, float lifetime_s,
                         float size_m) {
    for (std::size_t i = 0; i < kCapacity; ++i) {
        const std::size_t idx = (next_slot_ + i) % kCapacity;
        if (!pool_[idx].active) {
            pool_[idx] = Particle{true, kind, pos, vel, 0.0f, lifetime_s, size_m};
            next_slot_ = (idx + 1) % kCapacity;
            return;
        }
    }
    // Pool full: overwrite oldest rotating slot without allocating.
    pool_[next_slot_] = Particle{true, kind, pos, vel, 0.0f, lifetime_s, size_m};
    next_slot_ = (next_slot_ + 1) % kCapacity;
}

void ParticlePool::step(float dt) {
    for (auto& p : pool_) {
        if (!p.active) {
            continue;
        }
        p.age_s += dt;
        if (p.age_s >= p.lifetime_s) {
            p.active = false;
            continue;
        }
        p.pos += p.vel * dt;
        if (p.kind == ParticleKind::Dust) {
            p.vel.x *= std::max(0.0f, 1.0f - 2.5f * dt);
            p.vel.z *= std::max(0.0f, 1.0f - 2.5f * dt);
            p.size_m += 1.4f * dt;
        } else if (p.kind == ParticleKind::Smoke) {
            p.vel.y += 1.2f * dt;
            p.size_m += 1.8f * dt;
        } else if (p.kind == ParticleKind::Spark) {
            p.vel.y -= 9.8f * dt;
        }
    }
}

void ParticlePool::emit_rotor_dust(glm::vec3 heli_pos, float rotor_rpm, float agl_m, float ground_y,
                                   Prng& rng) {
    if (rotor_rpm < 0.35f || agl_m > 4.5f) {
        dust_accum_ = 0.0f;
        return;
    }

    const float proximity = 1.0f - (agl_m / 4.5f);
    const float spawn_rate_hz = (8.0f + 22.0f * proximity) * rotor_rpm;
    dust_accum_ += spawn_rate_hz * (1.0f / 60.0f);

    while (dust_accum_ >= 1.0f) {
        dust_accum_ -= 1.0f;
        const float angle = rng.range_float(0.0f, 6.2831853f);
        const float radius = rng.range_float(0.9f, 2.2f);
        const float speed = rng.range_float(2.4f, 4.6f) * rotor_rpm;
        const glm::vec3 offset(std::cos(angle) * radius, 0.25f, std::sin(angle) * radius);
        const glm::vec3 vel(std::cos(angle) * speed, rng.range_float(0.4f, 1.1f),
                            std::sin(angle) * speed);
        spawn(ParticleKind::Dust,
              {heli_pos.x + offset.x, ground_y + offset.y, heli_pos.z + offset.z}, vel,
              rng.range_float(0.35f, 0.55f), rng.range_float(0.55f, 0.9f));
    }
}

void ParticlePool::emit_crash_burst(glm::vec3 pos, Prng& rng) {
    emit_explosion(pos, 1.15f, rng);
}

void ParticlePool::emit_explosion(glm::vec3 pos, float scale, Prng& rng) {
    const int blast_count = scale > 0.9f ? 10 : 6;
    for (int i = 0; i < blast_count; ++i) {
        const float angle = rng.range_float(0.0f, 6.2831853f);
        const float speed = rng.range_float(1.2f, 5.0f) * scale;
        spawn(
            ParticleKind::Explosion,
            pos + glm::vec3(rng.range_float(-0.6f, 0.6f) * scale,
                            rng.range_float(0.1f, 0.9f) * scale,
                            rng.range_float(-0.6f, 0.6f) * scale),
            {std::cos(angle) * speed, rng.range_float(1.2f, 4.2f) * scale, std::sin(angle) * speed},
            rng.range_float(0.40f, 0.70f), rng.range_float(1.5f, 2.5f) * scale);
    }
    const int smoke_count = scale > 0.9f ? 8 : 5;
    for (int i = 0; i < smoke_count; ++i) {
        const float angle = rng.range_float(0.0f, 6.2831853f);
        const float speed = rng.range_float(0.4f, 2.0f) * scale;
        spawn(
            ParticleKind::Smoke,
            pos + glm::vec3(rng.range_float(-0.4f, 0.4f) * scale, 0.5f * scale,
                            rng.range_float(-0.4f, 0.4f) * scale),
            {std::cos(angle) * speed, rng.range_float(1.5f, 3.0f) * scale, std::sin(angle) * speed},
            rng.range_float(0.85f, 1.45f), rng.range_float(1.1f, 1.9f) * scale);
    }
}

void ParticlePool::emit_muzzle_flash(glm::vec3 pos, glm::vec3 forward_vel, Prng& rng) {
    spawn(ParticleKind::Muzzle, pos, forward_vel * 0.15f, rng.range_float(0.07f, 0.11f),
          rng.range_float(0.65f, 0.95f));
}

void ParticlePool::emit_hit_sparks(glm::vec3 pos, Prng& rng) {
    for (int i = 0; i < 4; ++i) {
        const float angle = rng.range_float(0.0f, 6.2831853f);
        const float speed = rng.range_float(2.5f, 6.5f);
        spawn(ParticleKind::Spark, pos,
              {std::cos(angle) * speed, rng.range_float(1.5f, 5.0f), std::sin(angle) * speed},
              rng.range_float(0.18f, 0.34f), rng.range_float(0.28f, 0.45f));
    }
}

void ParticlePool::emit_missile_smoke(glm::vec3 pos, Prng& rng) {
    const glm::vec3 jitter(rng.range_float(-0.3f, 0.3f), rng.range_float(-0.2f, 0.3f),
                           rng.range_float(-0.3f, 0.3f));
    spawn(ParticleKind::Smoke, pos, jitter, rng.range_float(0.45f, 0.70f),
          rng.range_float(0.65f, 1.05f));
}

void ParticlePool::emit_flare_burst(glm::vec3 pos, glm::vec3 back_vel, Prng& rng) {
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 scatter(rng.range_float(-3.5f, 3.5f), rng.range_float(-1.5f, 2.5f),
                                rng.range_float(-3.5f, 3.5f));
        spawn(ParticleKind::Explosion, pos, back_vel + scatter, rng.range_float(0.55f, 0.95f),
              rng.range_float(0.75f, 1.25f));
        spawn(ParticleKind::Spark, pos, back_vel + scatter * 1.3f, rng.range_float(0.40f, 0.75f),
              rng.range_float(0.35f, 0.55f));
    }
}

void ParticlePool::emit_boost_trail(glm::vec3 pos, glm::vec3 back_vel, Prng& rng) {
    const glm::vec3 jitter(rng.range_float(-0.6f, 0.6f), rng.range_float(-0.4f, 0.4f),
                           rng.range_float(-0.6f, 0.6f));
    spawn(ParticleKind::Muzzle, pos, back_vel + jitter, rng.range_float(0.10f, 0.16f),
          rng.range_float(0.55f, 0.85f));
}

std::size_t ParticlePool::active_count() const {
    std::size_t count = 0;
    for (const auto& p : pool_) {
        if (p.active) {
            ++count;
        }
    }
    return count;
}

} // namespace h3d
