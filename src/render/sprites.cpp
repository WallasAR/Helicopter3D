#include "render/sprites.hpp"

#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace h3d {

SpriteBatch::~SpriteBatch() {
    shutdown();
}

Result<void> SpriteBatch::init(const std::string& png_path, const std::string& json_path) {
    shutdown();

    auto atlas_res = SpriteAtlas::from_json_file(json_path);
    if (atlas_res.is_err()) {
        return Result<void>::err(atlas_res.error().message);
    }
    atlas_ = std::move(atlas_res.value());

    auto tex_res = Texture2D::from_png(png_path);
    if (tex_res.is_err()) {
        return Result<void>::err(tex_res.error().message);
    }
    tex_ = std::move(tex_res.value());

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(SpriteVertex) * kMaxQuads * 6),
                 nullptr, GL_DYNAMIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex),
                          reinterpret_cast<const void*>(offsetof(SpriteVertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex),
                          reinterpret_cast<const void*>(offsetof(SpriteVertex, uv)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex),
                          reinterpret_cast<const void*>(offsetof(SpriteVertex, color)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    verts_.resize(kMaxQuads * 6);
    vert_count_ = 0;
    initialized_ = true;
    return Result<void>::ok();
}

void SpriteBatch::shutdown() {
    if (vbo_ != 0) {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_ != 0) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    tex_ = Texture2D{};
    verts_.clear();
    vert_count_ = 0;
    initialized_ = false;
}

void SpriteBatch::begin() {
    vert_count_ = 0;
}

void SpriteBatch::push_quad(glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3,
                            glm::vec4 uv_rect, glm::vec4 color) {
    if (vert_count_ + 6 > verts_.size()) {
        return;
    }
    auto* v = &verts_[vert_count_];
    v[0] = {p0, {uv_rect.x, uv_rect.w}, color};
    v[1] = {p1, {uv_rect.z, uv_rect.w}, color};
    v[2] = {p2, {uv_rect.z, uv_rect.y}, color};
    v[3] = {p0, {uv_rect.x, uv_rect.w}, color};
    v[4] = {p2, {uv_rect.z, uv_rect.y}, color};
    v[5] = {p3, {uv_rect.x, uv_rect.y}, color};
    vert_count_ += 6;
}

void SpriteBatch::draw_blob_shadow(glm::vec3 ground_pos, float agl_m, float yaw_deg) {
    if (!initialized_) {
        return;
    }
    const float scale = std::clamp(1.0f - agl_m * 0.015f, 0.45f, 1.0f);
    const float alpha = std::clamp(0.85f - agl_m * 0.014f, 0.25f, 0.85f);
    const float half_w = 1.6f * scale;
    const float half_l = 2.6f * scale;

    const float rad = glm::radians(yaw_deg);
    const glm::vec3 fwd(std::sin(rad), 0.0f, -std::cos(rad));
    const glm::vec3 right(std::cos(rad), 0.0f, std::sin(rad));

    const glm::vec3 c = ground_pos + glm::vec3(0.0f, 0.04f, 0.0f);
    const glm::vec3 p0 = c - right * half_w + fwd * half_l;
    const glm::vec3 p1 = c + right * half_w + fwd * half_l;
    const glm::vec3 p2 = c + right * half_w - fwd * half_l;
    const glm::vec3 p3 = c - right * half_w - fwd * half_l;

    const glm::vec4 uv = atlas_.uv_rect_named("blob_shadow");
    push_quad(p0, p1, p2, p3, uv, {1.0f, 1.0f, 1.0f, alpha});
}

void SpriteBatch::draw_particles(const ParticlePool& pool, const glm::vec3& cam_right,
                                 const glm::vec3& cam_up) {
    if (!initialized_) {
        return;
    }
    for (const auto& p : pool.items()) {
        if (!p.active) {
            continue;
        }
        const char* anim_name = "dust";
        if (p.kind == ParticleKind::Explosion) {
            anim_name = "explosion";
        } else if (p.kind == ParticleKind::Smoke) {
            anim_name = "smoke";
        }
        const SpriteAnim* anim = atlas_.find_anim(anim_name);
        if (anim == nullptr || anim->frames.empty()) {
            continue;
        }
        const float progress = std::clamp(p.age_s / std::max(0.001f, p.lifetime_s), 0.0f, 0.999f);
        const std::size_t frame_idx =
            std::min(anim->frames.size() - 1,
                     static_cast<std::size_t>(progress * static_cast<float>(anim->frames.size())));
        const glm::vec4 uv = atlas_.uv_rect(anim->frames[frame_idx]);

        const float hs = p.size_m * 0.5f;
        const glm::vec3 r = cam_right * hs;
        const glm::vec3 u = cam_up * hs;
        const glm::vec4 col(1.0f, 1.0f, 1.0f, 1.0f - progress * 0.45f);
        push_quad(p.pos - r - u, p.pos + r - u, p.pos + r + u, p.pos - r + u, uv, col);
    }
}

void SpriteBatch::flush(const ShaderProgram& sprite_shader, const glm::mat4& view,
                        const glm::mat4& proj, const glm::vec3& fog_color, float fog_near,
                        float fog_far, int& out_draw_calls) {
    if (!initialized_ || vert_count_ == 0) {
        return;
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    sprite_shader.bind();
    tex_.bind(GL_TEXTURE0);
    sprite_shader.set_int("u_tex", 0);
    sprite_shader.set_mat4("u_view", view);
    sprite_shader.set_mat4("u_proj", proj);
    sprite_shader.set_vec3("u_fog_color", fog_color);
    sprite_shader.set_float("u_fog_near", fog_near);
    sprite_shader.set_float("u_fog_far", fog_far);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(vert_count_ * sizeof(SpriteVertex)),
                    verts_.data());
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vert_count_));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    ++out_draw_calls;
}

} // namespace h3d
