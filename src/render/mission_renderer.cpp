#include "render/mission_renderer.hpp"

#include "render/mesh_gen.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include <cmath>

namespace h3d {

namespace {

glm::mat4 trs(glm::vec3 t, glm::vec3 rot_deg = glm::vec3(0.0f), glm::vec3 s = glm::vec3(1.0f)) {
    glm::mat4 m(1.0f);
    m = glm::translate(m, t);
    if (rot_deg.y != 0.0f) {
        m = glm::rotate(m, glm::radians(rot_deg.y), {0.0f, 1.0f, 0.0f});
    }
    if (rot_deg.x != 0.0f) {
        m = glm::rotate(m, glm::radians(rot_deg.x), {1.0f, 0.0f, 0.0f});
    }
    if (rot_deg.z != 0.0f) {
        m = glm::rotate(m, glm::radians(rot_deg.z), {0.0f, 0.0f, 1.0f});
    }
    if (s != glm::vec3(1.0f)) {
        m = glm::scale(m, s);
    }
    return m;
}

} // namespace

MissionRenderer::~MissionRenderer() {
    shutdown();
}

Result<void> MissionRenderer::init(const std::string& atlas_png_path,
                                   const std::string& atlas_json_path) {
    shutdown();

    auto meta_res = SpriteAtlas::from_json_file(atlas_json_path);
    if (meta_res.is_err()) {
        return Result<void>::err(meta_res.error().message);
    }
    atlas_meta_ = std::move(meta_res.value());

    auto tex_res = Texture2D::from_png(atlas_png_path);
    if (tex_res.is_err()) {
        return Result<void>::err(tex_res.error().message);
    }
    atlas_tex_ = std::move(tex_res.value());

    const glm::vec4 uv_green = atlas_meta_.uv_rect_named("light_green");
    const glm::vec4 uv_rescue = atlas_meta_.uv_rect_named("skin_rescue");
    const glm::vec4 uv_red = atlas_meta_.uv_rect_named("light_red");
    const glm::vec4 uv_dark = atlas_meta_.uv_rect_named("metal_dark");
    const glm::vec4 uv_white = atlas_meta_.uv_rect_named("light_white");

    const MeshData unit_box = mesh_gen::make_box({1.0f, 1.0f, 1.0f});
    const MeshData unit_sphere = mesh_gen::make_sphere(1.0f, 8, 6);

    // 1. Octagonal checkpoint ring in XY plane (unit radius ~1.0)
    MeshData ring;
    constexpr int kSegments = 10;
    for (int i = 0; i < kSegments; ++i) {
        const float deg = static_cast<float>(i) * (360.0f / static_cast<float>(kSegments));
        const float rad = glm::radians(deg);
        const glm::vec3 p(std::cos(rad), std::sin(rad), 0.0f);
        mesh_gen::append_transformed(ring, unit_box,
                                     trs(p, {0.0f, 0.0f, deg}, {0.14f, 0.72f, 0.22f}), uv_green);
    }
    ring_mesh_ = Mesh::from_data(ring);

    // 2. Rescue survivor figure standing on ground with waving orange sleeves
    MeshData surv;
    mesh_gen::append_transformed(surv, unit_box,
                                 trs({-0.18f, 0.40f, 0.0f}, {}, {0.22f, 0.80f, 0.22f}), uv_dark);
    mesh_gen::append_transformed(surv, unit_box,
                                 trs({0.18f, 0.40f, 0.0f}, {}, {0.22f, 0.80f, 0.22f}), uv_dark);
    mesh_gen::append_transformed(surv, unit_box,
                                 trs({0.0f, 1.15f, 0.0f}, {}, {0.58f, 0.78f, 0.32f}), uv_rescue);
    mesh_gen::append_transformed(surv, unit_sphere,
                                 trs({0.0f, 1.75f, 0.0f}, {}, {0.24f, 0.26f, 0.24f}), uv_white);
    mesh_gen::append_transformed(
        surv, unit_box, trs({-0.46f, 1.55f, 0.0f}, {0.0f, 0.0f, 35.0f}, {0.20f, 0.75f, 0.20f}),
        uv_rescue);
    mesh_gen::append_transformed(
        surv, unit_box, trs({0.46f, 1.55f, 0.0f}, {0.0f, 0.0f, -35.0f}, {0.20f, 0.75f, 0.20f}),
        uv_rescue);
    survivor_mesh_ = Mesh::from_data(surv);

    // Floating rescue beacon diamond above survivor
    MeshData beacon;
    mesh_gen::append_transformed(
        beacon, unit_box, trs({0.0f, 0.0f, 0.0f}, {45.0f, 45.0f, 0.0f}, {0.42f, 0.42f, 0.42f}),
        uv_red);
    beacon_mesh_ = Mesh::from_data(beacon);

    initialized_ = true;
    return Result<void>::ok();
}

void MissionRenderer::shutdown() {
    ring_mesh_ = Mesh{};
    survivor_mesh_ = Mesh{};
    beacon_mesh_ = Mesh{};
    atlas_tex_ = Texture2D{};
    initialized_ = false;
}

void MissionRenderer::draw(const ShaderProgram& cel_shader, const MissionSystem& mission,
                           const glm::vec3& cam_pos, const glm::vec3& base_ambient, float fog_far,
                           float sim_time_s, int& out_draw_calls) const {
    if (!initialized_) {
        return;
    }

    const float max_dist2 = (fog_far + 35.0f) * (fog_far + 35.0f);
    atlas_tex_.bind(GL_TEXTURE0);
    cel_shader.set_int("u_tex", 0);
    cel_shader.set_int("u_use_texture", 1);

    // 1. Checkpoints (draw next active ring brightly + next 2 ahead subtly)
    const int next_cp = mission.next_checkpoint_index();
    const auto& cps = mission.checkpoints();
    for (std::size_t i = 0; i < mission.checkpoint_count(); ++i) {
        const CheckpointEntity& cp = cps[i];
        if (!cp.active || cp.passed) {
            continue;
        }
        if (static_cast<int>(i) > next_cp + 2) {
            continue;
        }
        const glm::vec3 diff = cp.pos - cam_pos;
        if (glm::dot(diff, diff) > max_dist2) {
            continue;
        }

        const bool is_current = (static_cast<int>(i) == next_cp);
        float yaw_deg = 0.0f;
        if (i + 1 < mission.checkpoint_count()) {
            const glm::vec3 d = cps[i + 1].pos - cp.pos;
            yaw_deg = glm::degrees(std::atan2(d.x, -d.z));
        }

        const float pulse = is_current ? (1.0f + 0.08f * std::sin(sim_time_s * 5.0f)) : 0.72f;
        const float r = cp.radius_m * 0.45f * pulse;
        cel_shader.set_vec3("u_ambient_color",
                            is_current ? glm::vec3(1.25f, 1.35f, 0.55f) : base_ambient * 0.85f);
        cel_shader.set_mat4(
            "u_model",
            trs(cp.pos, {0.0f, -yaw_deg, sim_time_s * (is_current ? 28.0f : 12.0f)}, {r, r, r}));
        ring_mesh_.draw();
        ++out_draw_calls;
    }

    // 2. Unrescued survivors + pulsing flare beacon
    for (std::size_t i = 0; i < mission.survivor_count(); ++i) {
        const SurvivorEntity& s = mission.survivors()[i];
        if (!s.active || s.rescued) {
            continue;
        }
        const glm::vec3 diff = s.pos - cam_pos;
        if (glm::dot(diff, diff) > max_dist2) {
            continue;
        }

        cel_shader.set_vec3("u_ambient_color", base_ambient);
        cel_shader.set_mat4("u_model",
                            trs(s.pos, {0.0f, sim_time_s * 35.0f, 0.0f}, {1.2f, 1.2f, 1.2f}));
        survivor_mesh_.draw();
        ++out_draw_calls;

        const float bob = std::sin(sim_time_s * 4.0f + static_cast<float>(i)) * 0.45f;
        cel_shader.set_vec3("u_ambient_color", {1.35f, 0.85f, 0.35f});
        cel_shader.set_mat4("u_model",
                            trs(s.pos + glm::vec3(0.0f, 3.4f + bob, 0.0f),
                                {0.0f, sim_time_s * 120.0f, 0.0f}, {1.35f, 1.35f, 1.35f}));
        beacon_mesh_.draw();
        ++out_draw_calls;
    }

    cel_shader.set_vec3("u_ambient_color", base_ambient);
}

} // namespace h3d
