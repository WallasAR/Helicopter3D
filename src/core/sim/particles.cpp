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
    for (int i = 0; i < 12; ++i) {
        const float angle = rng.range_float(0.0f, 6.2831853f);
        const float speed = rng.range_float(1.5f, 5.5f);
        spawn(ParticleKind::Explosion,
              pos + glm::vec3(rng.range_float(-0.7f, 0.7f), rng.range_float(0.2f, 1.2f),
                              rng.range_float(-0.7f, 0.7f)),
              {std::cos(angle) * speed, rng.range_float(1.5f, 4.5f), std::sin(angle) * speed},
              rng.range_float(0.45f, 0.75f), rng.range_float(1.6f, 2.6f));
    }
    for (int i = 0; i < 10; ++i) {
        const float angle = rng.range_float(0.0f, 6.2831853f);
        const float speed = rng.range_float(0.5f, 2.2f);
        spawn(ParticleKind::Smoke,
              pos + glm::vec3(rng.range_float(-0.5f, 0.5f), 0.6f, rng.range_float(-0.5f, 0.5f)),
              {std::cos(angle) * speed, rng.range_float(1.8f, 3.4f), std::sin(angle) * speed},
              rng.range_float(0.9f, 1.6f), rng.range_float(1.2f, 2.0f));
    }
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
