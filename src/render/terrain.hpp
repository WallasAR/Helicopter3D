#pragma once

#include "content/map_loader.hpp"
#include "core/result.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace h3d {

/// Chunked (32x32 cells) heightmap terrain renderer with frustum and fog-range culling.
class TerrainRenderer {
  public:
    static constexpr int kChunkSize = 32;

    Result<void> init(const std::string& assets_dir);
    Result<void> build_from_map(const MapData& map, const std::string& assets_dir);
    void shutdown();

    void draw(const ShaderProgram& cel_shader, const glm::mat4& view, const glm::mat4& proj,
              const glm::vec3& cam_pos, float fog_far, int& out_draw_calls) const;

    int total_chunks() const {
        return static_cast<int>(chunks_.size());
    }
    int last_visible_chunks() const {
        return last_visible_chunks_;
    }

  private:
    struct Chunk {
        Mesh mesh;
        glm::vec3 min_bound{0.0f};
        glm::vec3 max_bound{0.0f};
    };

    Texture2D world_atlas_tex_;
    std::vector<Chunk> chunks_;
    mutable int last_visible_chunks_ = 0;
    bool initialized_ = false;
};

} // namespace h3d
