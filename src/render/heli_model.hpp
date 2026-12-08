#pragma once

#include "content/atlas_loader.hpp"
#include "core/flight/helicopter.hpp"
#include "core/result.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

#include <string>

namespace h3d {

/// Low-poly helicopter model built from legacy proportions and mapped to vehicle_atlas.
class HeliModel {
  public:
    Result<void> init(const std::string& atlas_png_path, const std::string& atlas_json_path,
                      const std::string& skin_name = "skin_green");
    Result<void> set_skin(const std::string& skin_name);
    void shutdown();

    void draw(const ShaderProgram& cel_shader, const HelicopterState& state,
              int& out_draw_calls) const;

  private:
    Texture2D atlas_tex_;
    SpriteAtlas atlas_meta_;

    Mesh body_mesh_;
    Mesh parts_mesh_;
    Mesh main_rotor_mesh_;
    Mesh tail_rotor_mesh_;

    bool initialized_ = false;
};

} // namespace h3d
