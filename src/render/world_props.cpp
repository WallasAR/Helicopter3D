#include "render/world_props.hpp"

#include "render/mesh_gen.hpp"

#include <glm/ext/matrix_transform.hpp>

namespace h3d {

namespace {

glm::mat4 trs_yaw(glm::vec3 pos, float yaw_deg, glm::vec3 scale) {
    glm::mat4 m(1.0f);
    m = glm::translate(m, pos);
    if (yaw_deg != 0.0f) {
        m = glm::rotate(m, glm::radians(-yaw_deg), {0.0f, 1.0f, 0.0f});
    }
    if (scale != glm::vec3(1.0f)) {
        m = glm::scale(m, scale);
    }
    return m;
}

void prop_billboard_scale(const std::string& type, float& out_w, float& out_h) {
    if (type == "pine") {
        out_w = 4.2f;
        out_h = 5.8f;
    } else if (type == "round_tree") {
        out_w = 4.4f;
        out_h = 5.2f;
    } else if (type == "palm") {
        out_w = 4.8f;
        out_h = 6.2f;
    } else if (type == "bush") {
        out_w = 2.2f;
        out_h = 1.6f;
    } else if (type == "rock") {
        out_w = 2.4f;
        out_h = 1.8f;
    } else if (type == "cactus") {
        out_w = 1.8f;
        out_h = 3.4f;
    } else {
        out_w = 2.5f;
        out_h = 2.5f;
    }
}

} // namespace

PropRenderer::~PropRenderer() {
    shutdown();
}

Result<void> PropRenderer::init(const std::string& assets_dir) {
    shutdown();

    auto wa_res = SpriteAtlas::from_json_file(assets_dir + "/textures/world_atlas.json");
    if (wa_res.is_err()) {
        return Result<void>::err(wa_res.error().message);
    }
    world_atlas_ = std::move(wa_res.value());

    auto pa_res = SpriteAtlas::from_json_file(assets_dir + "/sprites/props.json");
    if (pa_res.is_err()) {
        return Result<void>::err(pa_res.error().message);
    }
    props_atlas_ = std::move(pa_res.value());

    auto wt_res = Texture2D::from_png(assets_dir + "/textures/world_atlas.png");
    if (wt_res.is_err()) {
        return Result<void>::err(wt_res.error().message);
    }
    world_atlas_tex_ = std::move(wt_res.value());

    auto pt_res = Texture2D::from_png(assets_dir + "/sprites/props.png");
    if (pt_res.is_err()) {
        return Result<void>::err(pt_res.error().message);
    }
    props_tex_ = std::move(pt_res.value());

    bb_verts_.resize(kMaxBillboards * 6);
    glGenVertexArrays(1, &bb_vao_);
    glGenBuffers(1, &bb_vbo_);
    glBindVertexArray(bb_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, bb_vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bb_verts_.size() * sizeof(SpriteVertex)),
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

    initialized_ = true;
    return Result<void>::ok();
}

Result<void> PropRenderer::build_from_map(const MapData& map, const std::string& assets_dir) {
    if (!initialized_) {
        auto res = init(assets_dir);
        if (res.is_err()) {
            return res;
        }
    }

    billboards_.clear();
    static_3d_meshes_.clear();
    MeshData static_3d;
    auto flush_batch = [&]() {
        if (!static_3d.vertices.empty()) {
            static_3d_meshes_.push_back(Mesh::from_data(static_3d));
            static_3d.vertices.clear();
            static_3d.indices.clear();
        }
    };

    const MeshData unit_box = mesh_gen::make_box({1.0f, 1.0f, 1.0f});
    const MeshData unit_cyl = mesh_gen::make_cylinder(1.0f, 1.0f, 1.0f, 6);
    const MeshData unit_cone = mesh_gen::make_cone(1.0f, 1.0f, 6);
    const MeshData unit_sphere = mesh_gen::make_sphere(1.0f, 7, 5);
    const MeshData unit_cactus_cyl =
        mesh_gen::make_cylinder(1.0f, 1.0f, 1.0f, 6, {0.42f, 0.72f, 0.34f});

    const glm::vec4 uv_helipad = world_atlas_.uv_rect_named("helipad", 0.5f);
    const glm::vec4 uv_hazard = world_atlas_.uv_rect_named("hazard", 0.5f);
    const glm::vec4 uv_brick = world_atlas_.uv_rect_named("brick", 0.5f);
    const glm::vec4 uv_roof = world_atlas_.uv_rect_named("roof", 0.5f);
    const glm::vec4 uv_metal = world_atlas_.uv_rect_named("metal_plate", 0.5f);
    const glm::vec4 uv_rust = world_atlas_.uv_rect_named("metal_rust", 0.5f);
    const glm::vec4 uv_crate = world_atlas_.uv_rect_named("crate", 0.5f);
    const glm::vec4 uv_bark = world_atlas_.uv_rect_named("bark", 0.5f);
    const glm::vec4 uv_leaves = world_atlas_.uv_rect_named("leaves", 0.5f);
    const glm::vec4 uv_rock = world_atlas_.uv_rect_named("rock", 0.5f);
    const glm::vec4 uv_rock_dark = world_atlas_.uv_rect_named("rock_dark", 0.5f);
    const glm::vec4 uv_grass = world_atlas_.uv_rect_named("grass_a", 0.5f);

    // Helipad landing slabs
    for (const auto& hp : map.helipads) {
        const float gy = map.terrain.height_at(hp.pos.x, hp.pos.y, true);
        const float outer = hp.radius_m * 1.4f;
        const float inner = hp.radius_m * 1.15f;
        mesh_gen::append_transformed(
            static_3d, unit_box,
            trs_yaw({hp.pos.x, gy + 0.04f, hp.pos.y}, 0.0f, {outer, 0.14f, outer}), uv_hazard);
        mesh_gen::append_transformed(
            static_3d, unit_box,
            trs_yaw({hp.pos.x, gy + 0.09f, hp.pos.y}, 0.0f, {inner, 0.12f, inner}), uv_helipad);
    }

    // Map props: 3D structures vs billboard foliage
    for (const auto& p : map.props) {
        const float gy = map.terrain.height_at(p.pos.x, p.pos.y, true);
        if (p.type == "house") {
            mesh_gen::append_transformed(
                static_3d, unit_box,
                trs_yaw({p.pos.x, gy + 1.4f, p.pos.y}, p.yaw_deg, {4.0f, 2.8f, 3.4f}), uv_brick);
            mesh_gen::append_transformed(
                static_3d, unit_box,
                trs_yaw({p.pos.x, gy + 3.2f, p.pos.y}, p.yaw_deg, {4.4f, 0.8f, 3.8f}), uv_roof);
        } else if (p.type == "tower") {
            mesh_gen::append_transformed(
                static_3d, unit_box,
                trs_yaw({p.pos.x, gy + 3.0f, p.pos.y}, p.yaw_deg, {1.2f, 6.0f, 1.2f}), uv_metal);
            mesh_gen::append_transformed(
                static_3d, unit_box,
                trs_yaw({p.pos.x, gy + 6.6f, p.pos.y}, p.yaw_deg, {2.4f, 1.4f, 2.4f}), uv_roof);
        } else if (p.type == "crate") {
            mesh_gen::append_transformed(
                static_3d, unit_box,
                trs_yaw({p.pos.x, gy + 0.65f, p.pos.y}, p.yaw_deg, {1.3f, 1.3f, 1.3f}), uv_crate);
        } else if (p.type == "barrel") {
            mesh_gen::append_transformed(
                static_3d, unit_cyl,
                trs_yaw({p.pos.x, gy + 0.65f, p.pos.y}, p.yaw_deg, {0.48f, 1.3f, 0.48f}), uv_rust);
        } else if (p.type == "pine") {
            mesh_gen::append_transformed(
                static_3d, unit_cyl,
                trs_yaw({p.pos.x, gy + 1.1f, p.pos.y}, p.yaw_deg, {0.26f, 2.2f, 0.26f}), uv_bark);
            mesh_gen::append_transformed(
                static_3d, unit_cone,
                trs_yaw({p.pos.x, gy + 2.8f, p.pos.y}, p.yaw_deg, {1.75f, 3.0f, 1.75f}), uv_leaves);
            mesh_gen::append_transformed(
                static_3d, unit_cone,
                trs_yaw({p.pos.x, gy + 4.35f, p.pos.y}, p.yaw_deg + 30.0f, {1.25f, 2.5f, 1.25f}),
                uv_leaves);
        } else if (p.type == "round_tree") {
            mesh_gen::append_transformed(
                static_3d, unit_cyl,
                trs_yaw({p.pos.x, gy + 1.2f, p.pos.y}, p.yaw_deg, {0.28f, 2.4f, 0.28f}), uv_bark);
            mesh_gen::append_transformed(
                static_3d, unit_sphere,
                trs_yaw({p.pos.x, gy + 3.0f, p.pos.y}, p.yaw_deg, {1.55f, 1.35f, 1.55f}),
                uv_leaves);
            mesh_gen::append_transformed(static_3d, unit_sphere,
                                         trs_yaw({p.pos.x + 0.45f, gy + 3.9f, p.pos.y - 0.25f},
                                                 p.yaw_deg, {1.10f, 1.05f, 1.10f}),
                                         uv_leaves);
        } else if (p.type == "palm") {
            mesh_gen::append_transformed(
                static_3d, unit_cyl,
                trs_yaw({p.pos.x, gy + 2.15f, p.pos.y}, p.yaw_deg, {0.22f, 4.4f, 0.22f}), uv_bark);
            for (int f = 0; f < 4; ++f) {
                const float ang = p.yaw_deg + static_cast<float>(f) * 90.0f;
                const float rad = glm::radians(ang);
                mesh_gen::append_transformed(static_3d, unit_box,
                                             trs_yaw({p.pos.x + std::sin(rad) * 1.1f, gy + 4.35f,
                                                      p.pos.y + std::cos(rad) * 1.1f},
                                                     ang, {0.48f, 0.14f, 2.2f}),
                                             uv_leaves);
            }
        } else if (p.type == "bush") {
            mesh_gen::append_transformed(
                static_3d, unit_sphere,
                trs_yaw({p.pos.x, gy + 0.45f, p.pos.y}, p.yaw_deg, {1.05f, 0.78f, 1.05f}),
                uv_leaves);
            mesh_gen::append_transformed(static_3d, unit_sphere,
                                         trs_yaw({p.pos.x + 0.45f, gy + 0.35f, p.pos.y + 0.25f},
                                                 p.yaw_deg, {0.72f, 0.60f, 0.72f}),
                                         uv_leaves);
        } else if (p.type == "cactus") {
            mesh_gen::append_transformed(
                static_3d, unit_cactus_cyl,
                trs_yaw({p.pos.x, gy + 1.45f, p.pos.y}, p.yaw_deg, {0.26f, 2.9f, 0.26f}), uv_grass);
            const float rad = glm::radians(p.yaw_deg);
            const float cx = std::cos(rad);
            const float sx = -std::sin(rad);
            mesh_gen::append_transformed(
                static_3d, unit_cactus_cyl,
                trs_yaw({p.pos.x + cx * 0.48f, gy + 1.75f, p.pos.y + sx * 0.48f}, p.yaw_deg,
                        {0.18f, 1.15f, 0.18f}),
                uv_grass);
            mesh_gen::append_transformed(
                static_3d, unit_cactus_cyl,
                trs_yaw({p.pos.x - cx * 0.45f, gy + 1.45f, p.pos.y - sx * 0.45f}, p.yaw_deg,
                        {0.18f, 0.95f, 0.18f}),
                uv_grass);
        } else {
            // "rock" and fallback props
            mesh_gen::append_transformed(
                static_3d, unit_sphere,
                trs_yaw({p.pos.x, gy + 0.45f, p.pos.y}, p.yaw_deg, {1.45f, 0.92f, 1.20f}), uv_rock);
            mesh_gen::append_transformed(static_3d, unit_sphere,
                                         trs_yaw({p.pos.x + 0.55f, gy + 0.30f, p.pos.y - 0.35f},
                                                 p.yaw_deg + 45.0f, {0.85f, 0.62f, 0.80f}),
                                         uv_rock_dark);
        }

        if (static_3d.vertices.size() >= 48000) {
            flush_batch();
        }
    }

    flush_batch();
    return Result<void>::ok();
}

void PropRenderer::shutdown() {
    if (bb_vbo_ != 0) {
        glDeleteBuffers(1, &bb_vbo_);
        bb_vbo_ = 0;
    }
    if (bb_vao_ != 0) {
        glDeleteVertexArrays(1, &bb_vao_);
        bb_vao_ = 0;
    }
    static_3d_meshes_.clear();
    world_atlas_tex_ = Texture2D{};
    props_tex_ = Texture2D{};
    billboards_.clear();
    bb_verts_.clear();
    initialized_ = false;
}

void PropRenderer::draw_3d(const ShaderProgram& cel_shader, int& out_draw_calls) const {
    if (!initialized_ || static_3d_meshes_.empty()) {
        return;
    }
    world_atlas_tex_.bind(GL_TEXTURE0);
    cel_shader.set_int("u_tex", 0);
    cel_shader.set_int("u_use_texture", 1);
    cel_shader.set_mat4("u_model", glm::mat4(1.0f));
    for (const auto& mesh : static_3d_meshes_) {
        if (mesh.valid()) {
            mesh.draw();
            ++out_draw_calls;
        }
    }
}

void PropRenderer::draw_billboards(const ShaderProgram& sprite_shader, const glm::mat4& view,
                                   const glm::mat4& proj, const glm::vec3& cam_pos,
                                   const glm::vec3& cam_right, const glm::vec3& fog_color,
                                   float fog_near, float fog_far, int& out_draw_calls) {
    if (!initialized_ || billboards_.empty()) {
        return;
    }

    const float max_dist_sq = (fog_far + 20.0f) * (fog_far + 20.0f);
    std::size_t vert_idx = 0;
    const glm::vec4 white(1.0f);

    for (const auto& bb : billboards_) {
        if (vert_idx + 6 > bb_verts_.size()) {
            break;
        }
        const float dx = bb.base_pos.x - cam_pos.x;
        const float dz = bb.base_pos.z - cam_pos.z;
        if (dx * dx + dz * dz > max_dist_sq) {
            continue;
        }

        const float hw = bb.width_m * 0.5f;
        const glm::vec3 r = cam_right * hw;
        const glm::vec3 up(0.0f, bb.height_m, 0.0f);

        const glm::vec3 p0 = bb.base_pos - r;
        const glm::vec3 p1 = bb.base_pos + r;
        const glm::vec3 p2 = bb.base_pos + r + up;
        const glm::vec3 p3 = bb.base_pos - r + up;

        const glm::vec4& uv = bb.uv_rect;
        bb_verts_[vert_idx++] = {p0, {uv.x, uv.w}, white};
        bb_verts_[vert_idx++] = {p1, {uv.z, uv.w}, white};
        bb_verts_[vert_idx++] = {p2, {uv.z, uv.y}, white};
        bb_verts_[vert_idx++] = {p0, {uv.x, uv.w}, white};
        bb_verts_[vert_idx++] = {p2, {uv.z, uv.y}, white};
        bb_verts_[vert_idx++] = {p3, {uv.x, uv.y}, white};
    }

    if (vert_idx == 0) {
        return;
    }

    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    sprite_shader.bind();
    props_tex_.bind(GL_TEXTURE0);
    sprite_shader.set_int("u_tex", 0);
    sprite_shader.set_mat4("u_view", view);
    sprite_shader.set_mat4("u_proj", proj);
    sprite_shader.set_vec3("u_fog_color", fog_color);
    sprite_shader.set_float("u_fog_near", fog_near);
    sprite_shader.set_float("u_fog_far", fog_far);

    glBindVertexArray(bb_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, bb_vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(vert_idx * sizeof(SpriteVertex)),
                    bb_verts_.data());
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vert_idx));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    ++out_draw_calls;
}

} // namespace h3d
