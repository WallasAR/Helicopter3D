#pragma once

#include "content/atlas_loader.hpp"
#include "core/combat/combat.hpp"
#include "core/result.hpp"
#include "core/sim/particles.hpp"
#include "render/gl_api.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <string>
#include <vector>

namespace h3d {

struct SpriteVertex {
    glm::vec3 pos{0.0f};
    glm::vec2 uv{0.0f};
    glm::vec4 color{1.0f};
};

/// Zero-allocation 3D quad batch for ground shadows, particle billboards, and projectile tracers.
class SpriteBatch {
  public:
    static constexpr std::size_t kMaxQuads = 512;

    SpriteBatch() = default;
    ~SpriteBatch();

    SpriteBatch(const SpriteBatch&) = delete;
    SpriteBatch& operator=(const SpriteBatch&) = delete;

    Result<void> init(const std::string& png_path, const std::string& json_path);
    void shutdown();

    void begin();
    void draw_blob_shadow(glm::vec3 ground_pos, float agl_m, float yaw_deg);
    void draw_particles(const ParticlePool& pool, const glm::vec3& cam_right,
                        const glm::vec3& cam_up);
    void draw_projectile_tracers(const CombatSim& combat, const glm::vec3& cam_pos, float alpha);

    void flush(const ShaderProgram& sprite_shader, const glm::mat4& view, const glm::mat4& proj,
               const glm::vec3& fog_color, float fog_near, float fog_far, int& out_draw_calls);

  private:
    void push_quad(glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3, glm::vec4 uv_rect,
                   glm::vec4 color);

    Texture2D tex_;
    SpriteAtlas atlas_;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    std::vector<SpriteVertex> verts_;
    std::size_t vert_count_ = 0;
    bool initialized_ = false;
};

} // namespace h3d
