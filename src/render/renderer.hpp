#pragma once

#include "core/math/types.hpp"
#include "core/result.hpp"
#include "render/camera.hpp"
#include "render/fbo.hpp"
#include "render/gl_api.hpp"
#include "render/heli_model.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/sprites.hpp"
#include "render/text.hpp"
#include "render/texture.hpp"

namespace h3d {

/// Phase 2 offscreen 320x180 cel-shaded renderer with helicopter, chase camera, shadow, and dust.
class Renderer {
  public:
    Renderer() = default;
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    Result<void> init();
    void shutdown();

    void render(const FrameSnapshot& snapshot, int drawable_width, int drawable_height);
    int last_draw_calls() const {
        return last_draw_calls_;
    }

  private:
    ShaderProgram cel_shader_;
    ShaderProgram sprite_shader_;
    ShaderProgram blit_shader_;
    ShaderProgram ui_shader_;

    Framebuffer offscreen_fbo_;
    BitmapFont debug_font_;
    SpriteBatch sprite_batch_;
    HeliModel heli_model_;
    Texture2D white_tex_;
    Camera camera_;

    Mesh ground_mesh_;
    Mesh pad_mesh_;
    Mesh box_mesh_;
    Mesh cylinder_mesh_;
    Mesh cone_mesh_;

    GLuint blit_vao_ = 0;
    GLuint blit_vbo_ = 0;

    int last_draw_calls_ = 0;
    bool initialized_ = false;
};

} // namespace h3d
