#include "render/renderer.hpp"

#include "content/asset_path.hpp"
#include "core/math/viewport.hpp"
#include "game/strings.hpp"
#include "render/mesh_gen.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include <cmath>
#include <cstdio>

namespace h3d {

namespace {

glm::vec3 hex_rgb(std::uint32_t rgb) {
    const float r = static_cast<float>((rgb >> 16U) & 0xFFU) / 255.0f;
    const float g = static_cast<float>((rgb >> 8U) & 0xFFU) / 255.0f;
    const float b = static_cast<float>(rgb & 0xFFU) / 255.0f;
    return {r, g, b};
}

const char* engine_label(EngineState state) {
    switch (state) {
    case EngineState::Off:
        return strings::kEngineOff;
    case EngineState::Spooling:
        return strings::kEngineSpool;
    case EngineState::On:
        return strings::kEngineOn;
    case EngineState::Falling:
        return strings::kEngineFalling;
    case EngineState::Crashed:
        return strings::kEngineCrashed;
    }
    return strings::kEngineOff;
}

} // namespace

Renderer::~Renderer() {
    shutdown();
}

Result<void> Renderer::init() {
    if (initialized_) {
        return Result<void>::ok();
    }

    auto cel_res =
        ShaderProgram::from_files(asset_path("shaders/cel.vert"), asset_path("shaders/cel.frag"));
    if (cel_res.is_err()) {
        return Result<void>::err(cel_res.error().message);
    }
    cel_shader_ = std::move(cel_res.value());

    auto spr_res = ShaderProgram::from_files(asset_path("shaders/sprite.vert"),
                                             asset_path("shaders/sprite.frag"));
    if (spr_res.is_err()) {
        shutdown();
        return Result<void>::err(spr_res.error().message);
    }
    sprite_shader_ = std::move(spr_res.value());

    auto blit_res =
        ShaderProgram::from_files(asset_path("shaders/blit.vert"), asset_path("shaders/blit.frag"));
    if (blit_res.is_err()) {
        shutdown();
        return Result<void>::err(blit_res.error().message);
    }
    blit_shader_ = std::move(blit_res.value());

    auto ui_res =
        ShaderProgram::from_files(asset_path("shaders/ui.vert"), asset_path("shaders/ui.frag"));
    if (ui_res.is_err()) {
        shutdown();
        return Result<void>::err(ui_res.error().message);
    }
    ui_shader_ = std::move(ui_res.value());

    auto fbo_res = offscreen_fbo_.create(kInternalWidth, kInternalHeight);
    if (fbo_res.is_err()) {
        shutdown();
        return fbo_res;
    }

    auto font_res = debug_font_.init(asset_path("fonts/font.png"), asset_path("fonts/font.json"));
    if (font_res.is_err()) {
        shutdown();
        return font_res;
    }

    auto spr_batch_res = sprite_batch_.init(asset_path("sprites/particles.png"),
                                            asset_path("sprites/particles.json"));
    if (spr_batch_res.is_err()) {
        shutdown();
        return spr_batch_res;
    }

    auto heli_res = heli_model_.init(asset_path("textures/vehicle_atlas.png"),
                                     asset_path("textures/vehicle_atlas.json"), "skin_green");
    if (heli_res.is_err()) {
        shutdown();
        return heli_res;
    }

    constexpr std::uint8_t kWhitePixel[4] = {255, 255, 255, 255};
    white_tex_ = Texture2D::from_rgba(kWhitePixel, 1, 1);

    ground_mesh_ =
        Mesh::from_data(mesh_gen::make_plane(160.0f, 160.0f, 16, 16, hex_rgb(0x3b7a35U)));
    pad_mesh_ = Mesh::from_data(mesh_gen::make_box({10.0f, 0.08f, 10.0f}, hex_rgb(0x55596eU)));
    box_mesh_ = Mesh::from_data(mesh_gen::make_box({2.8f, 5.0f, 2.8f}, hex_rgb(0xe65a2eU)));
    cylinder_mesh_ =
        Mesh::from_data(mesh_gen::make_cylinder(1.5f, 1.5f, 6.0f, 10, hex_rgb(0x3f8fd1U)));
    cone_mesh_ = Mesh::from_data(mesh_gen::make_cone(2.2f, 4.5f, 10, hex_rgb(0xffd84aU)));

    constexpr float kBlitQuad[] = {
        -1.0f, -1.0f, 0.0f, 0.0f, 1.0f, -1.0f, 1.0f, 0.0f, 1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f, 1.0f, 1.0f,  1.0f, 1.0f, -1.0f, 1.0f, 0.0f, 1.0f,
    };

    glGenVertexArrays(1, &blit_vao_);
    glGenBuffers(1, &blit_vbo_);
    glBindVertexArray(blit_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, blit_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kBlitQuad), kBlitQuad, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<const void*>(2 * sizeof(float)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    camera_.fov_deg = 54.0f;
    camera_.near_plane = 0.25f;
    camera_.far_plane = 160.0f;

    initialized_ = true;
    return Result<void>::ok();
}

void Renderer::shutdown() {
    if (blit_vbo_ != 0) {
        glDeleteBuffers(1, &blit_vbo_);
        blit_vbo_ = 0;
    }
    if (blit_vao_ != 0) {
        glDeleteVertexArrays(1, &blit_vao_);
        blit_vao_ = 0;
    }
    ground_mesh_ = Mesh{};
    pad_mesh_ = Mesh{};
    box_mesh_ = Mesh{};
    cylinder_mesh_ = Mesh{};
    cone_mesh_ = Mesh{};
    heli_model_.shutdown();
    sprite_batch_.shutdown();
    white_tex_ = Texture2D{};
    debug_font_.shutdown();
    offscreen_fbo_.destroy();
    ui_shader_ = ShaderProgram{};
    blit_shader_ = ShaderProgram{};
    sprite_shader_ = ShaderProgram{};
    cel_shader_ = ShaderProgram{};
    initialized_ = false;
}

void Renderer::render(const FrameSnapshot& snapshot, int drawable_width, int drawable_height) {
    if (!initialized_ || drawable_width <= 0 || drawable_height <= 0) {
        return;
    }

    int draws = 0;

    // 1. Render 3D scene into 320x180 offscreen FBO
    offscreen_fbo_.bind();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    const glm::vec3 fog_color = hex_rgb(0x8fd0f0U);
    glClearColor(fog_color.r, fog_color.g, fog_color.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    camera_.position = snapshot.cam_pos;
    camera_.target = snapshot.cam_target;

    const float aspect = static_cast<float>(kInternalWidth) / static_cast<float>(kInternalHeight);
    const glm::mat4 view = camera_.view_matrix();
    const glm::mat4 proj = camera_.projection_matrix(aspect);

    constexpr float kFogNear = 28.0f;
    constexpr float kFogFar = 95.0f;

    cel_shader_.bind();
    white_tex_.bind(GL_TEXTURE0);
    cel_shader_.set_int("u_tex", 0);
    cel_shader_.set_mat4("u_view", view);
    cel_shader_.set_mat4("u_proj", proj);
    cel_shader_.set_vec3("u_light_dir", glm::vec3(-0.45f, -0.80f, -0.40f));
    cel_shader_.set_vec3("u_light_color", hex_rgb(0xf4f4f0U));
    cel_shader_.set_vec3("u_ambient_color", hex_rgb(0x353a4dU));
    cel_shader_.set_vec3("u_fog_color", fog_color);
    cel_shader_.set_float("u_fog_near", kFogNear);
    cel_shader_.set_float("u_fog_far", kFogFar);
    cel_shader_.set_int("u_use_texture", 0);

    auto draw_mesh = [&](const Mesh& mesh, const glm::mat4& model) {
        cel_shader_.set_mat4("u_model", model);
        mesh.draw();
        ++draws;
    };

    draw_mesh(ground_mesh_, glm::mat4(1.0f));
    draw_mesh(pad_mesh_, glm::translate(glm::mat4(1.0f), {0.0f, 0.04f, 0.0f}));

    // Airfield reference landmarks for flight orientation and parallax
    draw_mesh(box_mesh_, glm::translate(glm::mat4(1.0f), {-16.0f, 2.5f, -20.0f}));
    draw_mesh(cylinder_mesh_, glm::translate(glm::mat4(1.0f), {18.0f, 3.0f, -24.0f}));
    draw_mesh(cone_mesh_, glm::translate(glm::mat4(1.0f), {0.0f, 2.25f, -38.0f}));
    draw_mesh(box_mesh_, glm::translate(glm::mat4(1.0f), {26.0f, 2.5f, 14.0f}));
    draw_mesh(cylinder_mesh_, glm::translate(glm::mat4(1.0f), {-28.0f, 3.0f, 18.0f}));

    // Helicopter (uses vehicle_atlas.png)
    heli_model_.draw(cel_shader_, snapshot.heli, draws);

    // 2. Ground blob shadow & particle billboards (rotor dust / crash explosion)
    const glm::vec3 cam_fwd = glm::normalize(camera_.target - camera_.position);
    const glm::vec3 cam_right = glm::normalize(glm::cross(cam_fwd, camera_.up));
    const glm::vec3 cam_up = glm::cross(cam_right, cam_fwd);

    sprite_batch_.begin();
    sprite_batch_.draw_blob_shadow({snapshot.heli.pos.x, 0.04f, snapshot.heli.pos.z},
                                   snapshot.heli.agl_m, snapshot.heli.yaw_deg);
    if (snapshot.particles != nullptr) {
        sprite_batch_.draw_particles(*snapshot.particles, cam_right, cam_up);
    }
    sprite_batch_.flush(sprite_shader_, view, proj, fog_color, kFogNear, kFogFar, draws);

    // 3. Pixel-crisp debug telemetry overlay at 320x180 inside the FBO
    glDisable(GL_CULL_FACE);
    if (snapshot.show_debug_overlay) {
        debug_font_.begin();
        debug_font_.draw_rect(4.0f, 4.0f, 168.0f, 34.0f, {0.06f, 0.07f, 0.13f, 0.80f});

        char line1[48];
        char line2[48];
        char line3[48];
        const float horiz_spd = std::hypot(snapshot.heli.vel.x, snapshot.heli.vel.z);
        const int rpm_pct = static_cast<int>(snapshot.heli.rotor_rpm * 100.0f + 0.5f);

        std::snprintf(line1, sizeof(line1), "FPS:%3d DRAWS:%2d",
                      static_cast<int>(snapshot.fps + 0.5f), last_draw_calls_);
        std::snprintf(line2, sizeof(line2), "MOT:%-7s RPM:%3d%%",
                      engine_label(snapshot.heli.engine), rpm_pct);
        std::snprintf(line3, sizeof(line3), "ALT:%4.1fM  VEL:%4.1f", snapshot.heli.agl_m,
                      horiz_spd);

        debug_font_.draw_text(8.0f, 6.0f, line1, {0.96f, 0.96f, 0.94f, 1.0f});
        debug_font_.draw_text(8.0f, 16.0f, line2, {1.00f, 0.85f, 0.29f, 1.0f});
        debug_font_.draw_text(8.0f, 26.0f, line3, {0.56f, 0.82f, 0.94f, 1.0f});

        if (snapshot.heli.engine == EngineState::Off ||
            snapshot.heli.engine == EngineState::Crashed) {
            const char* hint = (snapshot.heli.engine == EngineState::Crashed)
                                   ? strings::kHintCrashed
                                   : strings::kHintStart;
            debug_font_.draw_rect(4.0f, 164.0f, 198.0f, 12.0f, {0.06f, 0.07f, 0.13f, 0.80f});
            debug_font_.draw_text(8.0f, 165.0f, hint, {1.00f, 0.85f, 0.29f, 1.0f});
        }

        debug_font_.flush(ui_shader_, kInternalWidth, kInternalHeight, draws);
    }

    // 4. Blit 320x180 FBO to default framebuffer with GL_NEAREST integer scaling & black bars
    Framebuffer::bind_default();
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, drawable_width, drawable_height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    const ViewportRect vp =
        compute_integer_viewport(drawable_width, drawable_height, kInternalWidth, kInternalHeight);
    glViewport(vp.x, vp.y, vp.width, vp.height);

    blit_shader_.bind();
    offscreen_fbo_.bind_color_texture(GL_TEXTURE0);
    blit_shader_.set_int("u_tex", 0);

    glBindVertexArray(blit_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    ++draws;

    last_draw_calls_ = draws;
}

} // namespace h3d
