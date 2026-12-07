#pragma once

#include "core/result.hpp"
#include "render/gl_api.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

#include <array>
#include <cstddef>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <string_view>

namespace h3d {

struct UiVertex {
    glm::vec2 pos{0.0f};
    glm::vec2 uv{0.0f};
    glm::vec4 color{1.0f};
};

/// Zero-allocation bitmap font & solid-rect UI batch rendered at internal 320x180 resolution.
class BitmapFont {
  public:
    static constexpr std::size_t kMaxQuads = 512;

    BitmapFont() = default;
    ~BitmapFont();

    BitmapFont(const BitmapFont&) = delete;
    BitmapFont& operator=(const BitmapFont&) = delete;

    Result<void> init(const std::string& png_path, const std::string& json_path);
    void shutdown();

    void begin();
    void draw_rect(float x, float y, float w, float h, glm::vec4 color);
    void draw_text(float x, float y, std::string_view utf8_text, glm::vec4 color = glm::vec4(1.0f));
    void flush(const ShaderProgram& ui_shader, int screen_w, int screen_h, int& out_draw_calls);

  private:
    void push_quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                   glm::vec4 color);

    Texture2D texture_;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;

    int cell_w_ = 6;
    int cell_h_ = 10;
    int columns_ = 16;
    int advance_ = 6;
    int line_height_ = 10;

    std::array<UiVertex, kMaxQuads * 6> rect_verts_{};
    std::size_t rect_vert_count_ = 0;

    std::array<UiVertex, kMaxQuads * 6> text_verts_{};
    std::size_t text_vert_count_ = 0;

    bool initialized_ = false;
};

} // namespace h3d
