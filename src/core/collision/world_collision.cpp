#include "core/collision/world_collision.hpp"

#include <algorithm>
#include <cmath>

namespace h3d {

CollisionOutcome resolve_world_collision(HelicopterSim& sim, const TerrainField& terrain,
                                         const std::vector<PropCollider>& colliders,
                                         float soft_margin_m, float heli_radius_m) {
    CollisionOutcome outcome{};
    if (terrain.empty()) {
        return outcome;
    }

    HelicopterState& st = sim.mutable_state();
    const float w = terrain.width_m();
    const float d = terrain.depth_m();

    // Soft boundary check & hard map edge clamp
    const float hard_pad = std::max(2.0f, heli_radius_m);
    if (st.pos.x < soft_margin_m || st.pos.x > w - soft_margin_m || st.pos.z < soft_margin_m ||
        st.pos.z > d - soft_margin_m) {
        outcome.near_boundary = true;
    }

    if (st.pos.x < hard_pad) {
        st.pos.x = hard_pad;
        if (st.vel.x < 0.0f) {
            st.vel.x = 0.0f;
        }
    } else if (st.pos.x > w - hard_pad) {
        st.pos.x = w - hard_pad;
        if (st.vel.x > 0.0f) {
            st.vel.x = 0.0f;
        }
    }

    if (st.pos.z < hard_pad) {
        st.pos.z = hard_pad;
        if (st.vel.z < 0.0f) {
            st.vel.z = 0.0f;
        }
    } else if (st.pos.z > d - hard_pad) {
        st.pos.z = d - hard_pad;
        if (st.vel.z > 0.0f) {
            st.vel.z = 0.0f;
        }
    }

    // Cylinder-vs-sphere collision against props
    for (const auto& prop : colliders) {
        const float dx = st.pos.x - prop.pos.x;
        const float dz = st.pos.z - prop.pos.z;
        const float min_dist = heli_radius_m + prop.radius_m;
        const float dist_sq = dx * dx + dz * dz;
        if (dist_sq >= min_dist * min_dist) {
            continue;
        }

        const float heli_bottom = st.pos.y - sim.tuning().skid_height_m;
        const float heli_top = st.pos.y + 1.4f;
        const float prop_top = prop.pos.y + prop.height_m;
        if (heli_bottom >= prop_top || heli_top <= prop.pos.y) {
            continue;
        }

        outcome.hit_prop = true;
        const float horiz_speed = std::hypot(st.vel.x, st.vel.z);
        const float dist = std::sqrt(std::max(1e-6f, dist_sq));
        const float nx = (dist > 1e-4f) ? (dx / dist) : 1.0f;
        const float nz = (dist > 1e-4f) ? (dz / dist) : 0.0f;

        // If descending onto top of prop, push up slightly; otherwise push radially out.
        if (heli_bottom > prop_top - 0.7f && st.vel.y <= 0.5f) {
            st.pos.y = prop_top + sim.tuning().skid_height_m;
            if (st.vel.y < 0.0f) {
                st.vel.y = 0.0f;
            }
        } else {
            const float push = min_dist - dist;
            st.pos.x += nx * push;
            st.pos.z += nz * push;
            const float vn = st.vel.x * nx + st.vel.z * nz;
            if (vn < 0.0f) {
                st.vel.x -= 1.3f * vn * nx;
                st.vel.z -= 1.3f * vn * nz;
            }
        }

        if (horiz_speed > 11.5f && st.engine != EngineState::Crashed) {
            st.engine = EngineState::Crashed;
            st.rotor_rpm = 0.0f;
            st.vel = glm::vec3(0.0f);
            st.crash_just_triggered = true;
            outcome.hard_crash = true;
        }
    }

    // Re-evaluate terrain floor after prop push-out
    const float ground_y = terrain.height_at(st.pos.x, st.pos.z, true);
    const float rest_y = ground_y + sim.tuning().skid_height_m;
    if (st.pos.y < rest_y) {
        st.pos.y = rest_y;
        if (st.vel.y < 0.0f) {
            st.vel.y = 0.0f;
        }
    }
    st.agl_m = std::max(0.0f, st.pos.y - rest_y);
    st.grounded = st.agl_m <= 0.15f && std::abs(st.vel.y) < 1.5f;

    return outcome;
}

} // namespace h3d
