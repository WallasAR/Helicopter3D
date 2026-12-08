#pragma once

#include "content/atlas_loader.hpp"
#include "content/map_loader.hpp"
#include "core/result.hpp"
#include "render/gl_api.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace h3d {

/// Gradient sky background + sun and drifting clouds from sprites/sky.png.
class SkyRenderer {
  public:
    SkyRenderer() = default;
    ~SkyRenderer();

    SkyRenderer(const SkyRenderer&) = delete;
    SkyRenderer& operator=(const SkyRenderer&) = delete;

    Result<void> init(const std::string& assets_dir);
    void configure_for_map(const MapData& map);
    void shutdown();

    void draw(const ShaderProgram& sky_shader, const ShaderProgram& sprite_shader,
              const glm::mat4& view, const glm::mat4& proj, const glm::vec3& cam_pos,
              float sim_time_s, const MapData& map, int& out_draw_calls);

  private:
    struct Cloud {
        std::string sprite;
        glm::vec3 base_pos{0.0f};
        float width_m = 20.0f;
        float height_m = 8.0f;
    };

    Texture2D sky_tex_;
    SpriteAtlas sky_atlas_;
    GLuint quad_vao_ = 0;
    GLuint quad_vbo_ = 0;
    GLuint bb_vao_ = 0;
    GLuint bb_vbo_ = 0;

    std::vector<Cloud> clouds_;
    std::vector<float> bb_verts_; // pos(3), uv(2), color(4) = 9 floats per vertex
    bool initialized_ = false;
};

} // namespace h3d
