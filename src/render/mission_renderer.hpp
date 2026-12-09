#pragma once

#include "content/atlas_loader.hpp"
#include "core/mission/mission.hpp"
#include "core/result.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

#include <glm/vec3.hpp>
#include <string>

namespace h3d {

/// Renders active 3D checkpoint rings and stranded rescue survivors using prebuilt cel-shaded
/// meshes.
class MissionRenderer {
  public:
    MissionRenderer() = default;
    ~MissionRenderer();

    MissionRenderer(const MissionRenderer&) = delete;
    MissionRenderer& operator=(const MissionRenderer&) = delete;

    Result<void> init(const std::string& atlas_png_path, const std::string& atlas_json_path);
    void shutdown();

    void draw(const ShaderProgram& cel_shader, const MissionSystem& mission,
              const glm::vec3& cam_pos, const glm::vec3& base_ambient, float fog_far,
              float sim_time_s, int& out_draw_calls) const;

  private:
    Texture2D atlas_tex_;
    SpriteAtlas atlas_meta_;

    Mesh ring_mesh_;
    Mesh survivor_mesh_;
    Mesh beacon_mesh_;
    bool initialized_ = false;
};

} // namespace h3d
