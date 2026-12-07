#include "render/text.hpp"

#include "content/asset_path.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>

namespace h3d {

namespace {

/// Decodes one UTF-8 codepoint and advances index; falls back to '?' on malformed bytes.
std::uint32_t next_utf8_codepoint(std::string_view text, std::size_t& idx) {
    const auto b0 = static_cast<unsigned char>(text[idx++]);
    if (b0 < 0x80U) {
        return b0;
    }
    if ((b0 & 0xE0U) == 0xC0U && idx < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[idx]);
        if ((b1 & 0xC0U) == 0x80U) {
            ++idx;
            return ((b0 & 0x1FU) << 6U) | (b1 & 0x3FU);
        }
    } else if ((b0 & 0xF0U) == 0xE0U && idx + 1 < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[idx]);
        const auto b2 = static_cast<unsigned char>(text[idx + 1]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            idx += 2;
            return ((b0 & 0x0FU) << 12U) | ((b1 & 0x3FU) << 6U) | (b2 & 0x3FU);
        }
    }
    return '?';
}

int glyph_index_for_codepoint(std::uint32_t cp) {
    if (cp >= 32U && cp <= 127U) {
        return static_cast<int>(cp - 32U);
    }
    if (cp >= 160U && cp <= 255U) {
        return static_cast<int>((cp - 160U) + 96U);
    }
    return '?' - 32;
}

} // namespace

BitmapFont::~BitmapFont() {
    shutdown();
}

Result<void> BitmapFont::init(const std::string& png_path, const std::string& json_path) {
    shutdown();

    auto json_res = read_text_file(json_path);
    if (json_res.is_err()) {
        return Result<void>::err(json_res.error().message);
    }

    const nlohmann::json meta = nlohmann::json::parse(json_res.value(), nullptr, false);
    if (meta.is_discarded() || !meta.is_object()) {
        return Result<void>::err("Invalid font JSON: " + json_path);
    }

    cell_w_ = meta.value("cell_w", 6);
    cell_h_ = meta.value("cell_h", 10);
    columns_ = std::max(1, meta.value("columns", 16));
    advance_ = meta.value("advance", cell_w_);
    line_height_ = meta.value("line_height", cell_h_);

    auto tex_res = Texture2D::from_png(png_path);
    if (tex_res.is_err()) {
        return Result<void>::err(tex_res.error().message);
    }
    texture_ = std::move(tex_res.value());

    constexpr std::uint8_t kWhitePixel[4] = {255, 255, 255, 255};
    white_tex_ = Texture2D::from_rgba(kWhitePixel, 1, 1);

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(UiVertex) * kMaxQuads * 6),
                 nullptr, GL_DYNAMIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UiVertex),
                          reinterpret_cast<const void*>(offsetof(UiVertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UiVertex),
                          reinterpret_cast<const void*>(offsetof(UiVertex, uv)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(UiVertex),
                          reinterpret_cast<const void*>(offsetof(UiVertex, color)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    rect_verts_.resize(kMaxQuads * 6);
    text_verts_.resize(kMaxQuads * 6);
    rect_vert_count_ = 0;
    text_vert_count_ = 0;

    initialized_ = true;
    return Result<void>::ok();
}

void BitmapFont::shutdown() {
    if (vbo_ != 0) {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_ != 0) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    texture_ = Texture2D{};
    white_tex_ = Texture2D{};
    rect_verts_.clear();
    text_verts_.clear();
    rect_vert_count_ = 0;
    text_vert_count_ = 0;
    initialized_ = false;
}

void BitmapFont::begin() {
    rect_vert_count_ = 0;
    text_vert_count_ = 0;
}

void BitmapFont::draw_rect(float x, float y, float w, float h, glm::vec4 color) {
    if (rect_vert_count_ + 6 > rect_verts_.size()) {
        return;
    }
    auto* v = &rect_verts_[rect_vert_count_];
    v[0] = {{x, y}, {0.0f, 0.0f}, color};
    v[1] = {{x + w, y}, {0.0f, 0.0f}, color};
    v[2] = {{x + w, y + h}, {0.0f, 0.0f}, color};
    v[3] = {{x, y}, {0.0f, 0.0f}, color};
    v[4] = {{x + w, y + h}, {0.0f, 0.0f}, color};
    v[5] = {{x, y + h}, {0.0f, 0.0f}, color};
    rect_vert_count_ += 6;
}

void BitmapFont::push_quad(float x, float y, float w, float h, float u0, float v0, float u1,
                           float v1, glm::vec4 color) {
    if (text_vert_count_ + 6 > text_verts_.size()) {
        return;
    }
    auto* v = &text_verts_[text_vert_count_];
    v[0] = {{x, y}, {u0, v0}, color};
    v[1] = {{x + w, y}, {u1, v0}, color};
    v[2] = {{x + w, y + h}, {u1, v1}, color};
    v[3] = {{x, y}, {u0, v0}, color};
    v[4] = {{x + w, y + h}, {u1, v1}, color};
    v[5] = {{x, y + h}, {u0, v1}, color};
    text_vert_count_ += 6;
}

void BitmapFont::draw_text(float x, float y, std::string_view utf8_text, glm::vec4 color) {
    if (!initialized_ || !texture_.valid()) {
        return;
    }

    const float tex_w = static_cast<float>(texture_.width());
    const float tex_h = static_cast<float>(texture_.height());
    float cursor_x = x;
    float cursor_y = y;

    std::size_t idx = 0;
    while (idx < utf8_text.size()) {
        const std::uint32_t cp = next_utf8_codepoint(utf8_text, idx);
        if (cp == '\n') {
            cursor_x = x;
            cursor_y += static_cast<float>(line_height_);
            continue;
        }
        const int cell = glyph_index_for_codepoint(cp);
        const int col = cell % columns_;
        const int row = cell / columns_;

        const float px0 = static_cast<float>(col * cell_w_);
        const float py0 = static_cast<float>(row * cell_h_);
        const float u0 = px0 / tex_w;
        const float v0 = py0 / tex_h;
        const float u1 = (px0 + static_cast<float>(cell_w_)) / tex_w;
        const float v1 = (py0 + static_cast<float>(cell_h_)) / tex_h;

        push_quad(cursor_x, cursor_y, static_cast<float>(cell_w_), static_cast<float>(cell_h_), u0,
                  v0, u1, v1, color);
        cursor_x += static_cast<float>(advance_);
    }
}

void BitmapFont::flush(const ShaderProgram& ui_shader, int screen_w, int screen_h,
                       int& out_draw_calls) {
    if (!initialized_ || (rect_vert_count_ == 0 && text_vert_count_ == 0)) {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    ui_shader.bind();
    ui_shader.set_vec2("u_screen_size",
                       glm::vec2(static_cast<float>(screen_w), static_cast<float>(screen_h)));
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);

    if (rect_vert_count_ > 0) {
        white_tex_.bind(GL_TEXTURE0);
        ui_shader.set_int("u_tex", 0);
        ui_shader.set_int("u_use_texture", 0);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        static_cast<GLsizeiptr>(rect_vert_count_ * sizeof(UiVertex)),
                        rect_verts_.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(rect_vert_count_));
        ++out_draw_calls;
    }

    if (text_vert_count_ > 0) {
        texture_.bind(GL_TEXTURE0);
        ui_shader.set_int("u_tex", 0);
        ui_shader.set_int("u_use_texture", 1);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        static_cast<GLsizeiptr>(text_vert_count_ * sizeof(UiVertex)),
                        text_verts_.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(text_vert_count_));
        ++out_draw_calls;
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

} // namespace h3d
