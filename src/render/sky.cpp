#include "render/sky.hpp"

#include "core/rng/prng.hpp"

#include <cmath>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

namespace h3d {

SkyRenderer::~SkyRenderer() {
    shutdown();
}

Result<void> SkyRenderer::init(const std::string& assets_dir) {
    shutdown();

    auto atlas_res = SpriteAtlas::from_json_file(assets_dir + "/sprites/sky.json");
    if (atlas_res.is_err()) {
        return Result<void>::err(atlas_res.error().message);
    }
    sky_atlas_ = std::move(atlas_res.value());

    auto tex_res = Texture2D::from_png(assets_dir + "/sprites/sky.png");
    if (tex_res.is_err()) {
        return Result<void>::err(tex_res.error().message);
    }
    sky_tex_ = std::move(tex_res.value());

    constexpr float kSkyQuad[] = {-1.0f, -1.0f, 1.0f, -1.0f, 1.0f,  1.0f,
                                  -1.0f, -1.0f, 1.0f, 1.0f,  -1.0f, 1.0f};
    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kSkyQuad), kSkyQuad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    // Pre-allocated dynamic VBO for up to 32 sky billboards (sun + clouds)
    constexpr std::size_t kMaxSkyQuads = 32;
    bb_verts_.resize(kMaxSkyQuads * 6 * 9);
    glGenVertexArrays(1, &bb_vao_);
    glGenBuffers(1, &bb_vbo_);
    glBindVertexArray(bb_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, bb_vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bb_verts_.size() * sizeof(float)),
                 nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 9 * sizeof(float),
                          reinterpret_cast<const void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 9 * sizeof(float),
                          reinterpret_cast<const void*>(5 * sizeof(float)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    initialized_ = true;
    return Result<void>::ok();
}

void SkyRenderer::configure_for_map(const MapData& map) {
    clouds_.clear();
    if (map.cloud_count <= 0 || map.cloud_types.empty()) {
        return;
    }

    Prng rng(4242ULL);
    const int count = std::min(map.cloud_count, 30);
    const float map_w = map.terrain.width_m();
    const float map_d = map.terrain.depth_m();

    for (int i = 0; i < count; ++i) {
        const std::string& type =
            map.cloud_types[static_cast<std::size_t>(i) % map.cloud_types.size()];
        const AtlasRect* r = sky_atlas_.find_rect(type);
        const float w = r ? static_cast<float>(r->w) * 0.45f : 20.0f;
        const float h = r ? static_cast<float>(r->h) * 0.45f : 8.0f;

        Cloud c;
        c.sprite = type;
        c.base_pos = {rng.range_float(0.0f, map_w),
                      map.cloud_altitude_m + rng.range_float(-4.0f, 6.0f),
                      rng.range_float(0.0f, map_d)};
        c.width_m = w;
        c.height_m = h;
        clouds_.push_back(std::move(c));
    }
}

void SkyRenderer::shutdown() {
    if (bb_vbo_ != 0) {
        glDeleteBuffers(1, &bb_vbo_);
        bb_vbo_ = 0;
    }
    if (bb_vao_ != 0) {
        glDeleteVertexArrays(1, &bb_vao_);
        bb_vao_ = 0;
    }
    if (quad_vbo_ != 0) {
        glDeleteBuffers(1, &quad_vbo_);
        quad_vbo_ = 0;
    }
    if (quad_vao_ != 0) {
        glDeleteVertexArrays(1, &quad_vao_);
        quad_vao_ = 0;
    }
    clouds_.clear();
    bb_verts_.clear();
    sky_tex_ = Texture2D{};
    initialized_ = false;
}

void SkyRenderer::draw(const ShaderProgram& sky_shader, const ShaderProgram& sprite_shader,
                       const glm::mat4& view, const glm::mat4& proj, const glm::vec3& cam_pos,
                       float sim_time_s, const MapData& map, int& out_draw_calls) {
    if (!initialized_) {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    sky_shader.bind();
    sky_shader.set_mat4("u_inv_vp", glm::inverse(proj * view));
    sky_shader.set_vec3("u_sky_zenith", map.sky_zenith);
    sky_shader.set_vec3("u_sky_horizon", map.sky_horizon);
    sky_shader.set_vec3("u_fog_color", map.fog_color);

    glBindVertexArray(quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    ++out_draw_calls;

    // Draw sun and drifting clouds
    const glm::vec3 cam_right(view[0][0], view[1][0], view[2][0]);
    const glm::vec3 cam_up(view[0][1], view[1][1], view[2][1]);

    std::size_t float_idx = 0;
    auto push_bb = [&](const glm::vec3& center, float hw, float hh, glm::vec4 uv) {
        if (float_idx + 54 > bb_verts_.size()) {
            return;
        }
        const glm::vec3 p[4] = {
            center - cam_right * hw - cam_up * hh,
            center + cam_right * hw - cam_up * hh,
            center + cam_right * hw + cam_up * hh,
            center - cam_right * hw + cam_up * hh,
        };
        const float uvs[4][2] = {
            {uv.x, uv.w},
            {uv.z, uv.w},
            {uv.z, uv.y},
            {uv.x, uv.y},
        };
        const int order[6] = {0, 1, 2, 0, 2, 3};
        for (int k = 0; k < 6; ++k) {
            const int vi = order[k];
            bb_verts_[float_idx++] = p[vi].x;
            bb_verts_[float_idx++] = p[vi].y;
            bb_verts_[float_idx++] = p[vi].z;
            bb_verts_[float_idx++] = uvs[vi][0];
            bb_verts_[float_idx++] = uvs[vi][1];
            bb_verts_[float_idx++] = 1.0f;
            bb_verts_[float_idx++] = 1.0f;
            bb_verts_[float_idx++] = 1.0f;
            bb_verts_[float_idx++] = 1.0f;
        }
    };

    const glm::vec3 sun_pos = cam_pos - glm::normalize(map.sun_dir) * 140.0f;
    push_bb(sun_pos, 9.0f, 9.0f, sky_atlas_.uv_rect_named(map.sun_sprite));

    const float map_w = std::max(1.0f, map.terrain.width_m());
    const float map_d = std::max(1.0f, map.terrain.depth_m());
    for (const auto& c : clouds_) {
        float x = std::fmod(c.base_pos.x + map.cloud_wind.x * sim_time_s, map_w);
        float z = std::fmod(c.base_pos.z + map.cloud_wind.y * sim_time_s, map_d);
        if (x < 0.0f) {
            x += map_w;
        }
        if (z < 0.0f) {
            z += map_d;
        }
        push_bb({x, c.base_pos.y, z}, c.width_m * 0.5f, c.height_m * 0.5f,
                sky_atlas_.uv_rect_named(c.sprite));
    }

    if (float_idx > 0) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        sprite_shader.bind();
        sky_tex_.bind(GL_TEXTURE0);
        sprite_shader.set_int("u_tex", 0);
        sprite_shader.set_mat4("u_view", view);
        sprite_shader.set_mat4("u_proj", proj);
        sprite_shader.set_vec3("u_fog_color", map.fog_color);
        sprite_shader.set_float("u_fog_near", 220.0f);
        sprite_shader.set_float("u_fog_far", 400.0f);

        glBindVertexArray(bb_vao_);
        glBindBuffer(GL_ARRAY_BUFFER, bb_vbo_);
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(float_idx * sizeof(float)),
                        bb_verts_.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(float_idx / 9));
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisable(GL_BLEND);
        ++out_draw_calls;
    }

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

} // namespace h3d
