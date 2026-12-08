#pragma once

#include "core/flight/helicopter.hpp"
#include "core/world/terrain.hpp"

#include <glm/vec3.hpp>
#include <vector>

namespace h3d {

struct PropCollider {
    glm::vec3 pos{0.0f};
    float radius_m = 1.0f;
    float height_m = 3.0f;
};

struct CollisionOutcome {
    bool hit_prop = false;
    bool hard_crash = false;
    bool near_boundary = false;
};

/// Resolves helicopter collisions against map bounds, terrain elevation, and solid props.
CollisionOutcome resolve_world_collision(HelicopterSim& sim, const TerrainField& terrain,
                                         const std::vector<PropCollider>& colliders,
                                         float soft_margin_m, float heli_radius_m = 1.6f);

} // namespace h3d
