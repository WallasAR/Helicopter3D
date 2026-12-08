#pragma once

#include "core/collision/world_collision.hpp"
#include "core/result.hpp"
#include "core/world/terrain.hpp"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace h3d {

struct HelipadDef {
    std::string id;
    glm::vec2 pos{0.0f};
    float radius_m = 8.0f;
    bool refuel = true;
    bool rearm = true;
    bool repair = true;
};

struct PropDef {
    std::string type;
    glm::vec2 pos{0.0f};
    float yaw_deg = 0.0f;
};

struct EnemySpawnDef {
    std::string id;
    std::string type;
    glm::vec2 pos{0.0f};
    float agl_m = 0.0f;
    std::vector<glm::vec2> patrol;
};

struct CheckpointDef {
    glm::vec2 pos{0.0f};
    float agl_m = 10.0f;
    float radius_m = 9.0f;
};

struct ObjectiveDef {
    std::string id;
    std::string type;
    std::string enemy_type;
    std::string pad;
    int count = 0;
    float par_time_s = 0.0f;
    bool required = true;
    int score = 0;
    std::vector<std::string> after;
};

struct MapMedals {
    int gold = 4000;
    int silver = 2500;
    int bronze = 1200;
};

struct MapData {
    std::string id;
    std::string name;
    std::string terrain_atlas = "textures/world_atlas.json";

    glm::vec3 sky_zenith{0.25f, 0.56f, 0.82f};
    glm::vec3 sky_horizon{0.56f, 0.82f, 0.94f};
    std::string sun_sprite = "sun";
    glm::vec3 sun_dir{-0.45f, -0.80f, -0.40f};

    glm::vec3 fog_color{0.79f, 0.80f, 0.85f};
    float fog_near = 70.0f;
    float fog_far = 190.0f;

    glm::vec3 light_dir{-0.45f, -0.80f, -0.40f};
    glm::vec3 light_color{0.96f, 0.96f, 0.94f};
    glm::vec3 light_ambient{0.54f, 0.56f, 0.64f};

    int cloud_count = 0;
    std::vector<std::string> cloud_types;
    float cloud_altitude_m = 90.0f;
    glm::vec2 cloud_wind{1.0f, 0.2f};

    std::string ambient_loop;
    float ambient_volume = 0.35f;

    float soft_margin_m = 14.0f;
    float max_altitude_m = 60.0f;
    int time_limit_s = 600;

    glm::vec2 spawn_pos{50.0f, 50.0f};
    float spawn_yaw_deg = 90.0f;
    std::string spawn_pad;

    std::vector<HelipadDef> helipads;
    std::vector<PropDef> props;
    std::vector<EnemySpawnDef> enemies;
    std::vector<CheckpointDef> checkpoints;
    std::vector<glm::vec2> survivors;
    std::vector<ObjectiveDef> objectives;
    MapMedals medals;

    TerrainField terrain;
    std::vector<PropCollider> prop_colliders;
};

/// Loads and validates a map folder against assets metadata, producing `field: message` errors.
Result<MapData> load_map_from_dir(const std::string& map_dir, const std::string& assets_dir);

/// Lists valid map folder IDs sorted alphabetically under `<assets_dir>/maps`.
std::vector<std::string> discover_maps(const std::string& assets_dir);

} // namespace h3d
