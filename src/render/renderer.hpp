#pragma once

#include "core/math/types.hpp"
#include "core/result.hpp"
#include "render/gl_api.hpp"
#include "render/shader.hpp"

namespace h3d {

/// Phase 0 shader-based renderer (VAO + VBO, zero fixed-function GL).
class Renderer {
  public:
    Renderer() = default;
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    Result<void> init();
    void shutdown();

    void render(const FrameSnapshot& snapshot, int drawable_width, int drawable_height);

  private:
    ShaderProgram triangle_shader_;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    bool initialized_ = false;
};

} // namespace h3d
