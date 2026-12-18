#pragma once

#include "content/atlas_loader.hpp"
#include "content/map_loader.hpp"
#include "core/result.hpp"
#include "render/gl_api.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/sprites.hpp"
#include "render/texture.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <string>
#include <vector>

namespace h3d {

/// Renders helipads + 3D structural props (houses, towers, crates, barrels) and billboard foliage.
class PropRenderer {
  public:
    static constexpr std::size_t kMaxBillboards = 512;

    PropRenderer() = default;
    ~PropRenderer();

    PropRenderer(const PropRenderer&) = delete;
    PropRenderer& operator=(const PropRenderer&) = delete;

    Result<void> init(const std::string& assets_dir);
    Result<void> build_from_map(const MapData& map, const std::string& assets_dir);
    void shutdown();

    void draw_3d(const ShaderProgram& cel_shader, int& out_draw_calls) const;
    void draw_billboards(const ShaderProgram& sprite_shader, const glm::mat4& view,
                         const glm::mat4& proj, const glm::vec3& cam_pos,
                         const glm::vec3& cam_right, const glm::vec3& fog_color, float fog_near,
                         float fog_far, int& out_draw_calls);

  private:
    struct BillboardItem {
        glm::vec3 base_pos{0.0f};
        glm::vec4 uv_rect{0.0f, 0.0f, 1.0f, 1.0f};
        float width_m = 2.0f;
        float height_m = 3.0f;
    };

    Texture2D world_atlas_tex_;
    Texture2D props_tex_;
    SpriteAtlas world_atlas_;
    SpriteAtlas props_atlas_;

    std::vector<Mesh> static_3d_meshes_;
    std::vector<BillboardItem> billboards_;
    std::vector<SpriteVertex> bb_verts_;
    GLuint bb_vao_ = 0;
    GLuint bb_vbo_ = 0;

    bool initialized_ = false;
};

} // namespace h3d
