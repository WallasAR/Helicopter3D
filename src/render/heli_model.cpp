#include "render/heli_model.hpp"

#include "render/mesh_gen.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/scalar_constants.hpp>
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

Result<void> HeliModel::init(const std::string& atlas_png_path, const std::string& atlas_json_path,
                             const std::string& skin_name) {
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

    const glm::vec4 uv_glass = atlas_meta_.uv_rect_named("glass");
    const glm::vec4 uv_dark = atlas_meta_.uv_rect_named("metal_dark");
    const glm::vec4 uv_light = atlas_meta_.uv_rect_named("metal_light");
    const glm::vec4 uv_rotor = atlas_meta_.uv_rect_named("rotor_blade");
    const glm::vec4 uv_rubber = atlas_meta_.uv_rect_named("rubber");
    const glm::vec4 uv_red = atlas_meta_.uv_rect_named("light_red");
    const glm::vec4 uv_green = atlas_meta_.uv_rect_named("light_green");
    const glm::vec4 uv_white = atlas_meta_.uv_rect_named("light_white");

    // Static non-skin parts (cockpit glass, skids, gun, pylons, 4 missiles, nav lights)
    MeshData parts;
    const MeshData unit_box = mesh_gen::make_box({1.0f, 1.0f, 1.0f});
    const MeshData unit_sphere = mesh_gen::make_sphere(1.0f, 10, 8);
    const MeshData unit_cyl = mesh_gen::make_cylinder(1.0f, 1.0f, 1.0f, 8);
    const MeshData unit_cone = mesh_gen::make_cone(1.0f, 1.0f, 8);

    // Cockpit canopy dome + inner backing
    mesh_gen::append_transformed(
        parts, unit_sphere, trs({0.0f, 0.28f, -1.10f}, {0.0f, 0.0f, 0.0f}, {0.72f, 0.56f, 0.90f}),
        uv_dark);
    mesh_gen::append_transformed(
        parts, unit_sphere, trs({0.0f, 0.34f, -1.24f}, {0.0f, 0.0f, 0.0f}, {0.68f, 0.50f, 0.86f}),
        uv_glass);

    // Main rotor mast & hub
    mesh_gen::append_transformed(
        parts, unit_cyl, trs({0.0f, 1.08f, -0.25f}, {0.0f, 0.0f, 0.0f}, {0.14f, 0.42f, 0.14f}),
        uv_dark);

    // Landing skids (rails + 4 struts)
    for (float side : {-0.76f, 0.76f}) {
        mesh_gen::append_transformed(
            parts, unit_box, trs({side, -0.84f, -0.35f}, {}, {0.10f, 0.10f, 2.70f}), uv_rubber);
        mesh_gen::append_transformed(parts, unit_box,
                                     trs({side * 0.85f, -0.48f, -1.00f},
                                         {-16.0f, 0.0f, side * 14.0f}, {0.08f, 0.74f, 0.08f}),
                                     uv_dark);
        mesh_gen::append_transformed(
            parts, unit_box,
            trs({side * 0.85f, -0.48f, 0.32f}, {16.0f, 0.0f, side * 14.0f}, {0.08f, 0.74f, 0.08f}),
            uv_dark);
    }

    // Nose machine gun (mount + twin barrels)
    mesh_gen::append_transformed(parts, unit_box,
                                 trs({0.0f, -0.32f, -1.62f}, {}, {0.28f, 0.14f, 0.34f}), uv_dark);
    for (float gx : {-0.055f, 0.055f}) {
        mesh_gen::append_transformed(
            parts, unit_cyl,
            trs({gx, -0.32f, -1.98f}, {90.0f, 0.0f, 0.0f}, {0.035f, 0.52f, 0.035f}), uv_light);
    }

    // Side weapon pylons + 4 missiles (2 per side)
    mesh_gen::append_transformed(parts, unit_box,
                                 trs({0.0f, -0.05f, -0.35f}, {}, {2.70f, 0.10f, 0.36f}), uv_dark);
    for (float mx : {-1.26f, -1.00f, 1.00f, 1.26f}) {
        mesh_gen::append_transformed(
            parts, unit_cyl,
            trs({mx, -0.20f, -0.32f}, {90.0f, 0.0f, 0.0f}, {0.075f, 0.90f, 0.075f}), uv_light);
        mesh_gen::append_transformed(
            parts, unit_cone,
            trs({mx, -0.20f, -0.88f}, {-90.0f, 0.0f, 0.0f}, {0.078f, 0.24f, 0.078f}), uv_red);
    }

    // Navigation lights (port red, starboard green, tail white)
    mesh_gen::append_transformed(parts, unit_box,
                                 trs({-1.36f, -0.02f, -0.35f}, {}, {0.10f, 0.10f, 0.10f}), uv_red);
    mesh_gen::append_transformed(parts, unit_box,
                                 trs({1.36f, -0.02f, -0.35f}, {}, {0.10f, 0.10f, 0.10f}), uv_green);
    mesh_gen::append_transformed(parts, unit_box,
                                 trs({0.0f, 1.06f, 3.60f}, {}, {0.10f, 0.10f, 0.10f}), uv_white);

    parts_mesh_ = Mesh::from_data(parts);

    // Main rotor (hub + 4 orthogonal blades spanning ~5.0 m)
    MeshData main_rotor;
    mesh_gen::append_transformed(main_rotor, unit_cyl,
                                 trs({0.0f, 0.0f, 0.0f}, {}, {0.22f, 0.16f, 0.22f}), uv_dark);
    for (float yaw : {0.0f, 90.0f, 180.0f, 270.0f}) {
        const float rad = glm::radians(yaw);
        const glm::vec3 pos(std::sin(rad) * 1.32f, 0.02f, std::cos(rad) * 1.32f);
        mesh_gen::append_transformed(main_rotor, unit_box,
                                     trs(pos, {0.0f, yaw, 0.0f}, {0.20f, 0.04f, 2.40f}), uv_rotor);
    }
    main_rotor_mesh_ = Mesh::from_data(main_rotor);

    // Tail rotor (hub + 2 crossed blades centered at origin; placed at tail fin in draw())
    MeshData tail_rotor;
    mesh_gen::append_transformed(
        tail_rotor, unit_cyl, trs({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}, {0.09f, 0.14f, 0.09f}),
        uv_dark);
    mesh_gen::append_transformed(tail_rotor, unit_box,
                                 trs({0.05f, 0.0f, 0.0f}, {}, {0.03f, 0.90f, 0.10f}), uv_rotor);
    mesh_gen::append_transformed(tail_rotor, unit_box,
                                 trs({0.05f, 0.0f, 0.0f}, {}, {0.03f, 0.10f, 0.90f}), uv_rotor);
    tail_rotor_mesh_ = Mesh::from_data(tail_rotor);

    initialized_ = true;
    return set_skin(skin_name);
}

Result<void> HeliModel::set_skin(const std::string& skin_name) {
    if (!initialized_) {
        return Result<void>::err("HeliModel not initialized");
    }
    const AtlasRect* rect = atlas_meta_.find_rect(skin_name);
    if (rect == nullptr) {
        return Result<void>::err("Unknown helicopter skin: " + skin_name);
    }
    const glm::vec4 uv_body = atlas_meta_.uv_rect(*rect);

    MeshData body;
    const MeshData unit_box = mesh_gen::make_box({1.0f, 1.0f, 1.0f});
    const MeshData unit_sphere = mesh_gen::make_sphere(1.0f, 10, 8);
    const MeshData tail_cyl = mesh_gen::make_cylinder(0.28f, 0.14f, 2.85f, 8);

    // Main fuselage (~3.1 m core)
    mesh_gen::append_transformed(body, unit_sphere,
                                 trs({0.0f, 0.22f, -0.35f}, {}, {0.86f, 0.72f, 1.50f}), uv_body);
    // Engine cowling
    mesh_gen::append_transformed(body, unit_box,
                                 trs({0.0f, 0.78f, -0.25f}, {}, {0.72f, 0.36f, 1.35f}), uv_body);
    // Tail boom (~2.85 m extending to z=+3.5)
    mesh_gen::append_transformed(body, tail_cyl, trs({0.0f, 0.32f, 2.10f}, {90.0f, 0.0f, 0.0f}),
                                 uv_body);
    // Vertical tail fin + horizontal stabilizer
    mesh_gen::append_transformed(
        body, unit_box, trs({0.0f, 0.68f, 3.35f}, {-22.0f, 0.0f, 0.0f}, {0.12f, 0.76f, 0.48f}),
        uv_body);
    mesh_gen::append_transformed(body, unit_box,
                                 trs({0.0f, 0.34f, 2.85f}, {}, {1.25f, 0.08f, 0.34f}), uv_body);

    body_mesh_ = Mesh::from_data(body);
    return Result<void>::ok();
}

void HeliModel::shutdown() {
    body_mesh_ = Mesh{};
    parts_mesh_ = Mesh{};
    main_rotor_mesh_ = Mesh{};
    tail_rotor_mesh_ = Mesh{};
    atlas_tex_ = Texture2D{};
    initialized_ = false;
}

void HeliModel::draw(const ShaderProgram& cel_shader, const HelicopterState& state,
                     int& out_draw_calls) const {
    if (!initialized_) {
        return;
    }

    // Helicopter root transform: world position -> compass heading (-yaw) -> pitch -> roll
    glm::mat4 root(1.0f);
    root = glm::translate(root, state.pos);
    root = glm::rotate(root, glm::radians(-state.yaw_deg), {0.0f, 1.0f, 0.0f});
    root = glm::rotate(root, glm::radians(state.pitch_deg), {1.0f, 0.0f, 0.0f});
    root = glm::rotate(root, glm::radians(state.roll_deg), {0.0f, 0.0f, 1.0f});

    atlas_tex_.bind(GL_TEXTURE0);
    cel_shader.set_int("u_tex", 0);
    cel_shader.set_int("u_use_texture", 1);
    cel_shader.set_vec3("u_rim_color", {0.95f, 0.98f, 1.0f});
    cel_shader.set_float("u_rim_strength", 0.55f);

    cel_shader.set_mat4("u_model", root);
    body_mesh_.draw();
    ++out_draw_calls;

    cel_shader.set_mat4("u_model", root);
    parts_mesh_.draw();
    ++out_draw_calls;

    const glm::mat4 main_xf = glm::rotate(glm::translate(root, {0.0f, 1.32f, -0.25f}),
                                          glm::radians(state.main_rotor_deg), {0.0f, 1.0f, 0.0f});
    cel_shader.set_mat4("u_model", main_xf);
    main_rotor_mesh_.draw();
    ++out_draw_calls;

    const glm::mat4 tail_xf = glm::rotate(glm::translate(root, {0.14f, 0.72f, 3.40f}),
                                          glm::radians(state.tail_rotor_deg), {1.0f, 0.0f, 0.0f});
    cel_shader.set_mat4("u_model", tail_xf);
    tail_rotor_mesh_.draw();
    ++out_draw_calls;

    cel_shader.set_float("u_rim_strength", 0.0f);
}

} // namespace h3d
