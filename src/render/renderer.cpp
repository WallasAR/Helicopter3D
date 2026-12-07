#include "render/renderer.hpp"

#include "content/asset_path.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>

namespace h3d {

Renderer::~Renderer() {
    shutdown();
}

Result<void> Renderer::init() {
    if (initialized_) {
        return Result<void>::ok();
    }

    auto shader_res = ShaderProgram::from_files(asset_path("shaders/triangle.vert"),
                                                asset_path("shaders/triangle.frag"));
    if (shader_res.is_err()) {
        return Result<void>::err(shader_res.error().message);
    }
    triangle_shader_ = std::move(shader_res.value());

    // Triangle with palette-inspired RGB vertices (x, y, r, g, b).
    constexpr float kVertices[] = {
        0.0f,   0.58f,  1.00f, 0.85f, 0.29f, // top: yellow (#ffd84a)
        -0.55f, -0.42f, 0.25f, 0.56f, 0.82f, // bottom-left: sky blue (#3f8fd1)
        0.55f,  -0.42f, 0.90f, 0.35f, 0.18f, // bottom-right: orange-red (#e65a2e)
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kVertices), kVertices, GL_STATIC_DRAW);

    // Position attribute (location = 0)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);

    // Color attribute (location = 1)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          reinterpret_cast<const void*>(2 * sizeof(float)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    initialized_ = true;
    return Result<void>::ok();
}

void Renderer::shutdown() {
    if (vbo_ != 0) {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_ != 0) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    triangle_shader_ = ShaderProgram{};
    initialized_ = false;
}

void Renderer::render(const FrameSnapshot& snapshot, int drawable_width, int drawable_height) {
    if (!initialized_ || drawable_width <= 0 || drawable_height <= 0) {
        return;
    }

    glViewport(0, 0, drawable_width, drawable_height);
    // Night background (#1f2233) from palette.json
    glClearColor(0.122f, 0.133f, 0.200f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const float aspect = static_cast<float>(drawable_width) / static_cast<float>(drawable_height);
    const glm::mat4 proj = glm::ortho(-aspect, aspect, -1.0f, 1.0f, -1.0f, 1.0f);
    const glm::mat4 model =
        glm::rotate(glm::mat4(1.0f), snapshot.triangle_angle_rad, glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::mat4 mvp = proj * model;

    triangle_shader_.bind();
    triangle_shader_.set_mat4("u_mvp", mvp);

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

} // namespace h3d
