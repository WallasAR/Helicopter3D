#pragma once

#include "content/atlas_loader.hpp"
#include "core/combat/combat.hpp"
#include "core/mission/tower_defense.hpp"
#include "core/result.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

#include <glm/vec3.hpp>
#include <string>

namespace h3d {

/// Renders active enemies (turret, AA tank, drone) and flying missiles using prebuilt low-poly
/// meshes.
class CombatRenderer {
  public:
    CombatRenderer() = default;
    ~CombatRenderer();

    CombatRenderer(const CombatRenderer&) = delete;
    CombatRenderer& operator=(const CombatRenderer&) = delete;

    Result<void> init(const std::string& atlas_png_path, const std::string& atlas_json_path);
    void shutdown();

    void draw(const ShaderProgram& cel_shader, const CombatSim& combat, const glm::vec3& cam_pos,
              const glm::vec3& base_ambient, float fog_far, float alpha, int& out_draw_calls) const;
    void draw_friendly_turrets(const ShaderProgram& cel_shader, const TowerDefenseDirector& td,
                               const glm::vec3& base_ambient, int& out_draw_calls) const;

  private:
    Texture2D atlas_tex_;
    SpriteAtlas atlas_meta_;

    Mesh turret_base_mesh_;
    Mesh turret_head_mesh_;
    Mesh tank_hull_mesh_;
    Mesh tank_turret_mesh_;
    Mesh drone_body_mesh_;
    Mesh drone_rotor_mesh_;
    Mesh enemy_heli_body_mesh_;
    Mesh enemy_heli_rotor_mesh_;
    Mesh missile_mesh_;

    bool initialized_ = false;
};

} // namespace h3d
