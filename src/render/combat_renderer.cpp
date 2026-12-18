#include "render/combat_renderer.hpp"

#include "render/mesh_gen.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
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

float lerp_angle(float a, float b, float t) {
    float diff = std::fmod(b - a, 360.0f);
    if (diff > 180.0f) {
        diff -= 360.0f;
    } else if (diff < -180.0f) {
        diff += 360.0f;
    }
    return a + diff * t;
}

} // namespace

CombatRenderer::~CombatRenderer() {
    shutdown();
}

Result<void> CombatRenderer::init(const std::string& atlas_png_path,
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

    const glm::vec4 uv_olive = atlas_meta_.uv_rect_named("enemy_olive");
    const glm::vec4 uv_sand = atlas_meta_.uv_rect_named("enemy_sand");
    const glm::vec4 uv_edark = atlas_meta_.uv_rect_named("enemy_dark");
    const glm::vec4 uv_dark = atlas_meta_.uv_rect_named("metal_dark");
    const glm::vec4 uv_light = atlas_meta_.uv_rect_named("metal_light");
    const glm::vec4 uv_rotor = atlas_meta_.uv_rect_named("rotor_blade");
    const glm::vec4 uv_red = atlas_meta_.uv_rect_named("light_red");

    const MeshData unit_box = mesh_gen::make_box({1.0f, 1.0f, 1.0f});
    const MeshData unit_cyl = mesh_gen::make_cylinder(1.0f, 1.0f, 1.0f, 8);
    const MeshData unit_cone = mesh_gen::make_cone(1.0f, 1.0f, 8);
    const MeshData unit_sphere = mesh_gen::make_sphere(1.0f, 8, 6);

    // 1. Turret pedestal base
    MeshData t_base;
    mesh_gen::append_transformed(t_base, unit_cyl,
                                 trs({0.0f, 0.55f, 0.0f}, {}, {1.25f, 1.1f, 1.25f}), uv_sand);
    mesh_gen::append_transformed(t_base, unit_cyl,
                                 trs({0.0f, 1.15f, 0.0f}, {}, {0.95f, 0.25f, 0.95f}), uv_dark);
    turret_base_mesh_ = Mesh::from_data(t_base);

    // Turret rotating head (pointing -Z)
    MeshData t_head;
    mesh_gen::append_transformed(t_head, unit_box,
                                 trs({0.0f, 0.35f, 0.0f}, {}, {1.25f, 0.72f, 1.35f}), uv_olive);
    mesh_gen::append_transformed(t_head, unit_box,
                                 trs({0.0f, 0.55f, -0.58f}, {}, {0.36f, 0.24f, 0.26f}), uv_red);
    for (float bx : {-0.26f, 0.26f}) {
        mesh_gen::append_transformed(
            t_head, unit_cyl, trs({bx, 0.34f, -1.25f}, {90.0f, 0.0f, 0.0f}, {0.10f, 1.45f, 0.10f}),
            uv_light);
    }
    turret_head_mesh_ = Mesh::from_data(t_head);

    // 2. AA Tank hull
    MeshData tank_hull;
    mesh_gen::append_transformed(tank_hull, unit_box,
                                 trs({0.0f, 0.62f, 0.0f}, {}, {2.35f, 0.78f, 3.60f}), uv_olive);
    for (float sx : {-1.25f, 1.25f}) {
        mesh_gen::append_transformed(tank_hull, unit_box,
                                     trs({sx, 0.42f, 0.0f}, {}, {0.42f, 0.72f, 3.80f}), uv_edark);
    }
    mesh_gen::append_transformed(
        tank_hull, unit_box, trs({0.0f, 0.92f, -1.55f}, {-22.0f, 0.0f, 0.0f}, {2.0f, 0.32f, 0.85f}),
        uv_sand);
    tank_hull_mesh_ = Mesh::from_data(tank_hull);

    // AA Tank rotating twin-gun turret
    MeshData tank_turret;
    mesh_gen::append_transformed(tank_turret, unit_box,
                                 trs({0.0f, 0.38f, 0.12f}, {}, {1.50f, 0.68f, 1.70f}), uv_sand);
    mesh_gen::append_transformed(tank_turret, unit_box,
                                 trs({0.0f, 0.85f, 0.55f}, {}, {0.85f, 0.35f, 0.18f}), uv_light);
    for (float bx : {-0.30f, 0.30f}) {
        mesh_gen::append_transformed(
            tank_turret, unit_cyl,
            trs({bx, 0.48f, -1.35f}, {78.0f, 0.0f, 0.0f}, {0.11f, 1.90f, 0.11f}), uv_dark);
    }
    mesh_gen::append_transformed(tank_turret, unit_box,
                                 trs({0.0f, 0.66f, -0.62f}, {}, {0.32f, 0.20f, 0.25f}), uv_red);
    tank_turret_mesh_ = Mesh::from_data(tank_turret);

    // 3. Drone body + rotor
    MeshData d_body;
    mesh_gen::append_transformed(d_body, unit_sphere,
                                 trs({0.0f, 0.0f, 0.0f}, {}, {0.70f, 0.45f, 0.92f}), uv_edark);
    mesh_gen::append_transformed(d_body, unit_box,
                                 trs({0.0f, 0.05f, -0.78f}, {}, {0.32f, 0.22f, 0.28f}), uv_red);
    mesh_gen::append_transformed(d_body, unit_box,
                                 trs({0.0f, 0.12f, 0.0f}, {}, {2.10f, 0.12f, 0.18f}), uv_dark);
    mesh_gen::append_transformed(d_body, unit_box,
                                 trs({0.0f, 0.12f, 0.0f}, {}, {0.18f, 0.12f, 1.85f}), uv_dark);
    mesh_gen::append_transformed(
        d_body, unit_cyl, trs({0.0f, -0.35f, -0.35f}, {90.0f, 0.0f, 0.0f}, {0.07f, 0.65f, 0.07f}),
        uv_light);
    drone_body_mesh_ = Mesh::from_data(d_body);

    MeshData d_rotor;
    mesh_gen::append_transformed(d_rotor, unit_box,
                                 trs({0.0f, 0.0f, 0.0f}, {}, {2.10f, 0.04f, 0.14f}), uv_rotor);
    mesh_gen::append_transformed(d_rotor, unit_box,
                                 trs({0.0f, 0.0f, 0.0f}, {}, {0.14f, 0.04f, 2.10f}), uv_rotor);
    drone_rotor_mesh_ = Mesh::from_data(d_rotor);

    // 3b. Enemy attack helicopter body + main rotor
    MeshData h_body;
    mesh_gen::append_transformed(h_body, unit_sphere,
                                 trs({0.0f, 0.25f, -0.30f}, {}, {0.92f, 0.78f, 1.75f}), uv_edark);
    mesh_gen::append_transformed(h_body, unit_sphere,
                                 trs({0.0f, 0.35f, -1.35f}, {}, {0.68f, 0.50f, 0.90f}), uv_red);
    mesh_gen::append_transformed(h_body, unit_box,
                                 trs({0.0f, 0.10f, -0.25f}, {}, {3.10f, 0.18f, 0.72f}), uv_olive);
    mesh_gen::append_transformed(
        h_body, unit_cyl, trs({0.0f, 0.38f, 2.20f}, {90.0f, 0.0f, 0.0f}, {0.26f, 2.95f, 0.26f}),
        uv_edark);
    mesh_gen::append_transformed(
        h_body, unit_box, trs({0.0f, 0.85f, 3.55f}, {-20.0f, 0.0f, 0.0f}, {0.14f, 0.85f, 0.52f}),
        uv_red);
    for (float sx : {-0.85f, 0.85f}) {
        mesh_gen::append_transformed(h_body, unit_box,
                                     trs({sx, -0.78f, -0.30f}, {}, {0.12f, 0.12f, 2.60f}), uv_dark);
    }
    mesh_gen::append_transformed(h_body, unit_cyl,
                                 trs({0.0f, 1.10f, -0.25f}, {}, {0.16f, 0.45f, 0.16f}), uv_dark);
    enemy_heli_body_mesh_ = Mesh::from_data(h_body);

    MeshData h_rotor;
    mesh_gen::append_transformed(h_rotor, unit_box,
                                 trs({0.0f, 0.0f, 0.0f}, {}, {5.20f, 0.05f, 0.24f}), uv_rotor);
    mesh_gen::append_transformed(h_rotor, unit_box,
                                 trs({0.0f, 0.0f, 0.0f}, {}, {0.24f, 0.05f, 5.20f}), uv_rotor);
    enemy_heli_rotor_mesh_ = Mesh::from_data(h_rotor);

    // 4. Flying missile pointing along -Z
    MeshData missile;
    mesh_gen::append_transformed(
        missile, unit_cyl, trs({0.0f, 0.0f, 0.0f}, {90.0f, 0.0f, 0.0f}, {0.13f, 1.25f, 0.13f}),
        uv_light);
    mesh_gen::append_transformed(
        missile, unit_cone, trs({0.0f, 0.0f, -0.78f}, {-90.0f, 0.0f, 0.0f}, {0.14f, 0.34f, 0.14f}),
        uv_red);
    mesh_gen::append_transformed(missile, unit_box,
                                 trs({0.0f, 0.0f, 0.45f}, {}, {0.42f, 0.04f, 0.26f}), uv_dark);
    mesh_gen::append_transformed(missile, unit_box,
                                 trs({0.0f, 0.0f, 0.45f}, {}, {0.04f, 0.42f, 0.26f}), uv_dark);
    missile_mesh_ = Mesh::from_data(missile);

    initialized_ = true;
    return Result<void>::ok();
}

void CombatRenderer::shutdown() {
    turret_base_mesh_ = Mesh{};
    turret_head_mesh_ = Mesh{};
    tank_hull_mesh_ = Mesh{};
    tank_turret_mesh_ = Mesh{};
    drone_body_mesh_ = Mesh{};
    drone_rotor_mesh_ = Mesh{};
    enemy_heli_body_mesh_ = Mesh{};
    enemy_heli_rotor_mesh_ = Mesh{};
    missile_mesh_ = Mesh{};
    atlas_tex_ = Texture2D{};
    initialized_ = false;
}

void CombatRenderer::draw(const ShaderProgram& cel_shader, const CombatSim& combat,
                          const glm::vec3& cam_pos, const glm::vec3& base_ambient, float fog_far,
                          float alpha, int& out_draw_calls) const {
    if (!initialized_) {
        return;
    }

    const float t = std::clamp(alpha, 0.0f, 1.0f);
    const float max_dist2 = (fog_far + 28.0f) * (fog_far + 28.0f);

    atlas_tex_.bind(GL_TEXTURE0);
    cel_shader.set_int("u_tex", 0);
    cel_shader.set_int("u_use_texture", 1);
    cel_shader.set_vec3("u_rim_color", {1.0f, 0.35f, 0.25f});
    cel_shader.set_float("u_rim_strength", 0.45f);

    for (const auto& e : combat.enemies()) {
        if (!e.active || !e.alive) {
            continue;
        }
        const glm::vec3 pos = e.prev_pos + (e.pos - e.prev_pos) * t;
        const glm::vec3 diff = pos - cam_pos;
        if (glm::dot(diff, diff) > max_dist2) {
            continue;
        }

        const float yaw = lerp_angle(e.prev_yaw_deg, e.yaw_deg, t);
        if (e.hit_flash_s > 0.0f) {
            cel_shader.set_vec3("u_ambient_color", {1.35f, 0.72f, 0.65f});
        } else {
            cel_shader.set_vec3("u_ambient_color", base_ambient);
        }

        if (e.type == EnemyType::Turret) {
            cel_shader.set_mat4("u_model", trs(pos));
            turret_base_mesh_.draw();
            ++out_draw_calls;

            cel_shader.set_mat4("u_model", trs(pos + glm::vec3(0.0f, 1.3f, 0.0f),
                                               {e.turret_pitch_deg * 0.45f, -yaw, 0.0f}));
            turret_head_mesh_.draw();
            ++out_draw_calls;
        } else if (e.type == EnemyType::AaTank) {
            const glm::mat4 hull_xf = trs(pos, {0.0f, -yaw, 0.0f});
            cel_shader.set_mat4("u_model", hull_xf);
            tank_hull_mesh_.draw();
            ++out_draw_calls;

            cel_shader.set_mat4("u_model", trs(pos + glm::vec3(0.0f, 1.05f, 0.0f),
                                               {e.turret_pitch_deg * 0.35f, -yaw, 0.0f}));
            tank_turret_mesh_.draw();
            ++out_draw_calls;
        } else if (e.type == EnemyType::EnemyHeli) {
            const float bank_roll = std::sin(e.patrol_phase_s * 1.4f) * 8.0f;
            const glm::mat4 h_xf = trs(pos, {10.0f, -yaw, bank_roll});
            cel_shader.set_mat4("u_model", h_xf);
            enemy_heli_body_mesh_.draw();
            ++out_draw_calls;

            cel_shader.set_mat4(
                "u_model", trs(pos + glm::vec3(0.0f, 1.32f, -0.25f), {0.0f, e.rotor_deg, 0.0f}));
            enemy_heli_rotor_mesh_.draw();
            ++out_draw_calls;
        } else {
            // Drone
            cel_shader.set_mat4("u_model", trs(pos, {-8.0f, -yaw, 0.0f}));
            drone_body_mesh_.draw();
            ++out_draw_calls;

            cel_shader.set_mat4("u_model",
                                trs(pos + glm::vec3(0.0f, 0.38f, 0.0f), {0.0f, e.rotor_deg, 0.0f}));
            drone_rotor_mesh_.draw();
            ++out_draw_calls;
        }
    }

    // Draw airborne missiles
    cel_shader.set_vec3("u_ambient_color", base_ambient);
    for (const auto& pr : combat.projectiles()) {
        if (!pr.active || pr.kind != ProjectileKind::Missile) {
            continue;
        }
        const glm::vec3 pos = pr.prev_pos + (pr.pos - pr.prev_pos) * t;
        const float vlen = glm::length(pr.vel);
        float yaw_deg = 0.0f;
        float pitch_deg = 0.0f;
        if (vlen > 0.1f) {
            const glm::vec3 d = pr.vel / vlen;
            yaw_deg = glm::degrees(std::atan2(d.x, -d.z));
            pitch_deg = glm::degrees(std::asin(std::clamp(d.y, -1.0f, 1.0f)));
        }
        cel_shader.set_mat4("u_model", trs(pos, {pitch_deg, -yaw_deg, 0.0f}));
        missile_mesh_.draw();
        ++out_draw_calls;
    }

    cel_shader.set_float("u_rim_strength", 0.0f);
}

void CombatRenderer::draw_friendly_turrets(const ShaderProgram& cel_shader,
                                           const TowerDefenseDirector& td,
                                           const glm::vec3& base_ambient,
                                           int& out_draw_calls) const {
    if (!initialized_) {
        return;
    }

    atlas_tex_.bind(GL_TEXTURE0);
    cel_shader.set_int("u_tex", 0);
    cel_shader.set_int("u_use_texture", 1);
    cel_shader.set_vec3("u_ambient_color", base_ambient);

    for (const auto& t : td.turrets()) {
        if (!t.built) {
            cel_shader.set_vec3("u_rim_color", {0.45f, 0.72f, 0.85f});
            cel_shader.set_float("u_rim_strength", 0.20f);
            cel_shader.set_mat4("u_model", trs(t.pos, {}, {0.85f, 0.35f, 0.85f}));
            turret_base_mesh_.draw();
            ++out_draw_calls;
            continue;
        }
        cel_shader.set_vec3("u_rim_color", {0.25f, 0.85f, 1.00f});
        cel_shader.set_float("u_rim_strength", 0.65f);

        const float scale = 1.0f + 0.12f * static_cast<float>(t.level - 1);
        cel_shader.set_mat4("u_model", trs(t.pos, {}, {scale, scale, scale}));
        turret_base_mesh_.draw();
        ++out_draw_calls;

        cel_shader.set_mat4("u_model",
                            trs(t.pos + glm::vec3(0.0f, 1.3f * scale, 0.0f),
                                {t.pitch_deg * 0.45f, -t.yaw_deg, 0.0f}, {scale, scale, scale}));
        turret_head_mesh_.draw();
        ++out_draw_calls;
    }

    cel_shader.set_float("u_rim_strength", 0.0f);
}

} // namespace h3d
