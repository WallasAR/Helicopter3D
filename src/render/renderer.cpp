#include "render/renderer.hpp"

#include "content/asset_path.hpp"
#include "core/math/viewport.hpp"
#include "core/meta/profile.hpp"
#include "core/mission/mission.hpp"
#include "core/mission/survivor.hpp"
#include "core/mission/tower_defense.hpp"
#include "core/world/helipad.hpp"
#include "game/strings.hpp"

#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include <cmath>
#include <cstdio>

namespace h3d {

namespace {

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

    auto sky_res =
        ShaderProgram::from_files(asset_path("shaders/sky.vert"), asset_path("shaders/sky.frag"));
    if (sky_res.is_err()) {
        shutdown();
        return Result<void>::err(sky_res.error().message);
    }
    sky_shader_ = std::move(sky_res.value());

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

    auto combat_res = combat_renderer_.init(asset_path("textures/vehicle_atlas.png"),
                                            asset_path("textures/vehicle_atlas.json"));
    if (combat_res.is_err()) {
        shutdown();
        return combat_res;
    }

    auto miss_res = mission_renderer_.init(asset_path("textures/vehicle_atlas.png"),
                                           asset_path("textures/vehicle_atlas.json"));
    if (miss_res.is_err()) {
        shutdown();
        return miss_res;
    }

    auto menu_res = menu_renderer_.init(
        asset_path("ui/hud/hud.png"), asset_path("ui/hud/hud.json"), asset_path("ui/menu/logo.png"),
        asset_path("ui/menu/heli_skins.png"), asset_path("ui/menu/heli_skins.json"));
    if (menu_res.is_err()) {
        shutdown();
        return menu_res;
    }

    auto hud_res = hud_overlay_.init(
        asset_path("ui/hud/hud.png"), asset_path("ui/hud/hud.json"),
        asset_path("ui/hud/damage_vignette.png"), asset_path("ui/hud/compass.png"),
        asset_path("ui/hud/touch.png"), asset_path("ui/hud/touch.json"));
    if (hud_res.is_err()) {
        shutdown();
        return hud_res;
    }

    const std::string& root = assets_root();
    auto ter_res = terrain_renderer_.init(root);
    if (ter_res.is_err()) {
        shutdown();
        return ter_res;
    }

    auto sky_init = sky_renderer_.init(root);
    if (sky_init.is_err()) {
        shutdown();
        return sky_init;
    }

    auto prop_init = prop_renderer_.init(root);
    if (prop_init.is_err()) {
        shutdown();
        return prop_init;
    }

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
    camera_.far_plane = 350.0f;

    initialized_ = true;
    return Result<void>::ok();
}

Result<void> Renderer::set_map(const MapData& map) {
    if (!initialized_) {
        return Result<void>::err("Renderer not initialized");
    }
    const std::string& root = assets_root();
    auto ter_res = terrain_renderer_.build_from_map(map, root);
    if (ter_res.is_err()) {
        return ter_res;
    }
    auto prop_res = prop_renderer_.build_from_map(map, root);
    if (prop_res.is_err()) {
        return prop_res;
    }
    sky_renderer_.configure_for_map(map);
    return Result<void>::ok();
}

Result<void> Renderer::set_heli_skin(const std::string& skin_name) {
    if (!initialized_) {
        return Result<void>::err("Renderer not initialized");
    }
    return heli_model_.set_skin(skin_name);
}

void Renderer::set_map_catalog(std::vector<MapCatalogEntry> catalog) {
    map_catalog_ = std::move(catalog);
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
    prop_renderer_.shutdown();
    sky_renderer_.shutdown();
    terrain_renderer_.shutdown();
    hud_overlay_.shutdown();
    menu_renderer_.shutdown();
    mission_renderer_.shutdown();
    combat_renderer_.shutdown();
    heli_model_.shutdown();
    sprite_batch_.shutdown();
    debug_font_.shutdown();
    offscreen_fbo_.destroy();
    ui_shader_ = ShaderProgram{};
    blit_shader_ = ShaderProgram{};
    sky_shader_ = ShaderProgram{};
    sprite_shader_ = ShaderProgram{};
    cel_shader_ = ShaderProgram{};
    initialized_ = false;
}

void Renderer::render(const FrameSnapshot& snapshot, int drawable_width, int drawable_height) {
    if (!initialized_ || drawable_width <= 0 || drawable_height <= 0 || snapshot.map == nullptr) {
        return;
    }

    const MapData& map = *snapshot.map;
    int draws = 0;

    // 1. Render 3D scene into 320x180 offscreen FBO
    offscreen_fbo_.bind();
    glClearColor(map.sky_horizon.r, map.sky_horizon.g, map.sky_horizon.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    camera_.position = snapshot.cam_pos;
    camera_.target = snapshot.cam_target;

    const float aspect = static_cast<float>(kInternalWidth) / static_cast<float>(kInternalHeight);
    const glm::mat4 view = camera_.view_matrix();
    const glm::mat4 proj = camera_.projection_matrix(aspect);

    // Sky gradient + sun + clouds
    sky_renderer_.draw(sky_shader_, sprite_shader_, view, proj, camera_.position,
                       snapshot.sim_time_s, map, draws);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    cel_shader_.bind();
    cel_shader_.set_mat4("u_view", view);
    cel_shader_.set_mat4("u_proj", proj);
    cel_shader_.set_vec3("u_light_dir", map.light_dir);
    cel_shader_.set_vec3("u_light_color", map.light_color);
    cel_shader_.set_vec3("u_ambient_color", map.light_ambient);
    cel_shader_.set_vec3("u_fog_color", map.fog_color);
    cel_shader_.set_float("u_fog_near", map.fog_near);
    cel_shader_.set_float("u_fog_far", map.fog_far);
    cel_shader_.set_vec3("u_cam_pos", camera_.position);
    cel_shader_.set_vec3("u_rim_color", {0.0f, 0.0f, 0.0f});
    cel_shader_.set_float("u_rim_strength", 0.0f);

    terrain_renderer_.draw(cel_shader_, view, proj, camera_.position, map.fog_far, draws);
    prop_renderer_.draw_3d(cel_shader_, draws);
    heli_model_.draw(cel_shader_, snapshot.heli, draws);
    if (snapshot.combat != nullptr) {
        combat_renderer_.draw(cel_shader_, *snapshot.combat, camera_.position, map.light_ambient,
                              map.fog_far, snapshot.interpolation_alpha, draws);
    }
    if (snapshot.tower_defense != nullptr) {
        combat_renderer_.draw_friendly_turrets(cel_shader_, *snapshot.tower_defense,
                                               map.light_ambient, draws);
    }
    if (snapshot.mission != nullptr) {
        mission_renderer_.draw(cel_shader_, *snapshot.mission, camera_.position, map.light_ambient,
                               map.fog_far, snapshot.sim_time_s, draws);
    }

    const glm::vec3 cam_fwd = glm::normalize(camera_.target - camera_.position);
    const glm::vec3 cam_right = glm::normalize(glm::cross(cam_fwd, camera_.up));
    const glm::vec3 cam_up = glm::cross(cam_right, cam_fwd);

    // Foliage billboards (trees, cacti, palms, bushes, rocks)
    prop_renderer_.draw_billboards(sprite_shader_, view, proj, camera_.position, cam_right,
                                   map.fog_color, map.fog_near, map.fog_far, draws);

    // Ground blob shadow, projectile tracers & particle billboards
    sprite_batch_.begin();
    sprite_batch_.draw_blob_shadow(
        {snapshot.heli.pos.x, snapshot.ground_y_under_heli, snapshot.heli.pos.z},
        snapshot.heli.agl_m, snapshot.heli.yaw_deg);
    if (snapshot.combat != nullptr) {
        sprite_batch_.draw_projectile_tracers(*snapshot.combat, camera_.position,
                                              snapshot.interpolation_alpha);
    }
    if (snapshot.particles != nullptr) {
        sprite_batch_.draw_particles(*snapshot.particles, cam_right, cam_up);
    }
    sprite_batch_.flush(sprite_shader_, view, proj, map.fog_color, map.fog_near, map.fog_far,
                        draws);

    // 2. Pixel-crisp UI (Menu screens OR active HUD + mission/debug telemetry)
    if (snapshot.ui.screen != GameScreen::Playing && snapshot.profile != nullptr &&
        snapshot.mission != nullptr) {
        glDisable(GL_CULL_FACE);
        menu_renderer_.draw(ui_shader_, debug_font_, snapshot.ui, *snapshot.profile, map_catalog_,
                            map, *snapshot.mission, kInternalWidth, kInternalHeight, draws);
    } else {
        if (snapshot.combat != nullptr) {
            hud_overlay_.draw(ui_shader_, snapshot, proj * view, kInternalWidth, kInternalHeight,
                              draws);
        }

        glDisable(GL_CULL_FACE);
        debug_font_.begin();
        const float horiz_spd = std::hypot(snapshot.heli.vel.x, snapshot.heli.vel.z);
        if (!snapshot.show_debug_overlay) {
            char fbuf[128];
            std::snprintf(fbuf, sizeof(fbuf), "ALT:%4.1fM V:%4.1f", snapshot.heli.agl_m, horiz_spd);
            debug_font_.draw_rect(4.0f, 4.0f, 94.0f, 14.0f, {0.06f, 0.07f, 0.13f, 0.78f});
            debug_font_.draw_text(6.0f, 6.0f, fbuf, {0.56f, 0.82f, 0.94f, 1.0f});
        }
        if (snapshot.combat != nullptr) {
            if (snapshot.ui.mode == GameMode::Survivor && snapshot.survivor != nullptr) {
                const auto& sv = *snapshot.survivor;
                const int el_s = static_cast<int>(sv.elapsed_s());
                char s1[64];
                char s2[64];
                char s3[64];
                std::snprintf(s1, sizeof(s1), "ONDA:%2d  %02d:%02d", sv.wave(), el_s / 60,
                              el_s % 60);
                std::snprintf(s2, sizeof(s2), "ABT:%3d NV:%2d", sv.kills(), sv.level());
                std::snprintf(s3, sizeof(s3), "XP:%2d/%2d P:%d", sv.xp(), sv.xp_to_next(),
                              snapshot.combat->score());
                debug_font_.draw_rect(222.0f, 4.0f, 94.0f, 34.0f, {0.06f, 0.07f, 0.13f, 0.80f});
                debug_font_.draw_text(226.0f, 6.0f, s1, {1.00f, 0.56f, 0.42f, 1.0f});
                debug_font_.draw_text(226.0f, 16.0f, s2, {0.56f, 0.92f, 0.62f, 1.0f});
                debug_font_.draw_text(226.0f, 26.0f, s3, {1.00f, 0.85f, 0.29f, 1.0f});
            } else if (snapshot.ui.mode == GameMode::TowerDefense &&
                       snapshot.tower_defense != nullptr) {
                const auto& td = *snapshot.tower_defense;
                char t1[64];
                char t2[64];
                char t3[64];
                std::snprintf(t1, sizeof(t1), "BASE:%3d/%3d", static_cast<int>(td.base_hp() + 0.5f),
                              static_cast<int>(td.base_max_hp()));
                std::snprintf(t2, sizeof(t2), "ONDA:%d/5 ALV:%d", td.wave(),
                              snapshot.combat->enemies_alive());
                std::snprintf(t3, sizeof(t3), "SUC:%3d TOR:%d/6", td.scrap(),
                              td.built_turret_count());
                debug_font_.draw_rect(222.0f, 4.0f, 94.0f, 34.0f, {0.06f, 0.07f, 0.13f, 0.80f});
                debug_font_.draw_text(226.0f, 6.0f, t1, {0.42f, 0.90f, 1.00f, 1.0f});
                debug_font_.draw_text(226.0f, 16.0f, t2, {1.00f, 0.56f, 0.42f, 1.0f});
                debug_font_.draw_text(226.0f, 26.0f, t3, {1.00f, 0.85f, 0.29f, 1.0f});

                const int cost = td.next_action_cost({snapshot.heli.pos.x, snapshot.heli.pos.z});
                char build_buf[64];
                if (cost > 0) {
                    std::snprintf(build_buf, sizeof(build_buf), "[T]TORRE:%d", cost);
                } else {
                    std::snprintf(build_buf, sizeof(build_buf), "TORRES MAX");
                }
                const bool can_afford = (cost > 0 && td.scrap() >= cost);
                debug_font_.draw_rect(94.0f, 134.0f, 82.0f, 11.0f, {0.06f, 0.07f, 0.13f, 0.80f});
                debug_font_.draw_text(97.0f, 136.0f, build_buf,
                                      can_afford ? glm::vec4(0.45f, 0.92f, 1.00f, 1.0f)
                                                 : glm::vec4(0.62f, 0.65f, 0.72f, 1.0f));
            } else {
                const int score = (snapshot.mission != nullptr) ? snapshot.mission->total_score()
                                                                : snapshot.combat->score();
                const int combo =
                    (snapshot.mission != nullptr) ? snapshot.mission->combo_multiplier() : 1;
                const int rem_s = (snapshot.mission != nullptr)
                                      ? static_cast<int>(std::ceil(snapshot.mission->remaining_s()))
                                      : 0;
                const int mm = rem_s / 60;
                const int ss = rem_s % 60;

                char combat_line1[64];
                char combat_line2[64];
                char combat_line3[64];
                std::snprintf(combat_line1, sizeof(combat_line1), "ALV:%2d/%2d %02d:%02d",
                              snapshot.combat->enemies_alive(), snapshot.combat->enemies_total(),
                              mm, ss);
                if (combo > 1) {
                    std::snprintf(combat_line2, sizeof(combat_line2), "PTS:%5d  x%d", score, combo);
                } else {
                    std::snprintf(combat_line2, sizeof(combat_line2), "PTS:%5d", score);
                }
                debug_font_.draw_rect(222.0f, 4.0f, 94.0f, 34.0f, {0.06f, 0.07f, 0.13f, 0.80f});
                debug_font_.draw_text(226.0f, 6.0f, combat_line1, {1.00f, 0.56f, 0.42f, 1.0f});
                debug_font_.draw_text(226.0f, 16.0f, combat_line2, {1.00f, 0.85f, 0.29f, 1.0f});

                if (snapshot.mission != nullptr) {
                    if (const ObjectiveState* obj = snapshot.mission->primary_active_objective()) {
                        if (obj->kind == ObjectiveKind::Destroy) {
                            std::snprintf(combat_line3, sizeof(combat_line3), "AA:%d/%d",
                                          obj->current_count, obj->target_count);
                        } else if (obj->kind == ObjectiveKind::Land) {
                            std::snprintf(combat_line3, sizeof(combat_line3), "POUSAR PAD");
                        } else if (obj->kind == ObjectiveKind::Checkpoints) {
                            std::snprintf(combat_line3, sizeof(combat_line3), "ANEIS:%d/%d",
                                          obj->current_count, obj->target_count);
                        } else if (obj->kind == ObjectiveKind::Rescue) {
                            std::snprintf(combat_line3, sizeof(combat_line3), "RESG:%d/%d",
                                          obj->current_count, obj->target_count);
                        } else {
                            std::snprintf(combat_line3, sizeof(combat_line3), "ENTREGAR");
                        }
                        debug_font_.draw_text(226.0f, 26.0f, combat_line3,
                                              {0.56f, 0.92f, 0.62f, 1.0f});
                    }

                    glm::vec3 obj_pos{};
                    if (snapshot.mission->active_target_position(*snapshot.combat, obj_pos)) {
                        const int dist_m =
                            static_cast<int>(std::hypot(obj_pos.x - snapshot.heli.pos.x,
                                                        obj_pos.z - snapshot.heli.pos.z) +
                                             0.5f);
                        char dbuf[32];
                        std::snprintf(dbuf, sizeof(dbuf), "%3dM", dist_m);
                        debug_font_.draw_text(148.0f, 39.0f, dbuf, {1.00f, 0.90f, 0.42f, 1.0f});
                    }
                }
            }
        }

        // Fuel / helipad / perfect landing status banner
        {
            char banner[64] = {};
            glm::vec4 banner_col{1.0f, 0.85f, 0.29f, 1.0f};
            if (snapshot.heli.fuel <= 0.0f && snapshot.heli.engine != EngineState::Crashed) {
                std::snprintf(banner, sizeof(banner), "%s", strings::kNoFuel);
                banner_col = {1.00f, 0.30f, 0.25f, 1.0f};
            } else if (snapshot.helipads != nullptr &&
                       snapshot.helipads->perfect_banner_timer() > 0.0f) {
                std::snprintf(banner, sizeof(banner), "%s", strings::kPerfectLanding);
                banner_col = {1.00f, 0.85f, 0.29f, 1.0f};
            } else if (snapshot.helipads != nullptr && snapshot.helipads->is_servicing()) {
                const int pct =
                    static_cast<int>(snapshot.helipads->service_progress() * 100.0f + 0.5f);
                std::snprintf(banner, sizeof(banner), "%s %d%%", strings::kPadServicing, pct);
                banner_col = {0.42f, 0.92f, 0.56f, 1.0f};
            } else if (snapshot.helipads != nullptr &&
                       snapshot.helipads->service_done_timer() > 0.0f) {
                std::snprintf(banner, sizeof(banner), "%s", strings::kPadReady);
                banner_col = {0.42f, 0.92f, 0.56f, 1.0f};
            } else if (snapshot.heli.fuel <= snapshot.fuel_capacity * 0.20f &&
                       snapshot.heli.engine != EngineState::Crashed) {
                std::snprintf(banner, sizeof(banner), "%s", strings::kLowFuel);
                banner_col = {1.00f, 0.62f, 0.22f, 1.0f};
            }

            if (banner[0] != '\0') {
                int len = 0;
                while (banner[len] != '\0') {
                    ++len;
                }
                const float bw = static_cast<float>(len * 6 + 8);
                const float bx = std::round((static_cast<float>(kInternalWidth) - bw) * 0.5f);
                debug_font_.draw_rect(bx, 52.0f, bw, 12.0f, {0.06f, 0.07f, 0.13f, 0.85f});
                debug_font_.draw_text(bx + 4.0f, 53.0f, banner, banner_col);
            }
        }

        // Ability readiness pills ([B] Boost, [F] Flares) beside lower-left gauges
        {
            char ab_buf[40];
            if (snapshot.heli.boost_remaining_s > 0.0f) {
                std::snprintf(ab_buf, sizeof(ab_buf), "BST:ATIV!");
            } else if (snapshot.heli.boost_cooldown_s > 0.0f) {
                std::snprintf(ab_buf, sizeof(ab_buf), "BST:%ds",
                              static_cast<int>(std::ceil(snapshot.heli.boost_cooldown_s)));
            } else {
                std::snprintf(ab_buf, sizeof(ab_buf), "[B]BST:OK");
            }
            const glm::vec4 bst_col = (snapshot.heli.boost_remaining_s > 0.0f)
                                          ? glm::vec4(1.00f, 0.85f, 0.25f, 1.0f)
                                          : ((snapshot.heli.boost_cooldown_s > 0.0f)
                                                 ? glm::vec4(0.62f, 0.65f, 0.72f, 1.0f)
                                                 : glm::vec4(0.45f, 0.92f, 0.95f, 1.0f));
            debug_font_.draw_rect(94.0f, 148.0f, 60.0f, 11.0f, {0.06f, 0.07f, 0.13f, 0.78f});
            debug_font_.draw_text(97.0f, 150.0f, ab_buf, bst_col);

            if (snapshot.heli.flare_active_s > 0.0f) {
                std::snprintf(ab_buf, sizeof(ab_buf), "FLR:ATIV!");
            } else if (snapshot.heli.flare_cooldown_s > 0.0f) {
                std::snprintf(ab_buf, sizeof(ab_buf), "FLR:%ds",
                              static_cast<int>(std::ceil(snapshot.heli.flare_cooldown_s)));
            } else {
                std::snprintf(ab_buf, sizeof(ab_buf), "[F]FLR:OK");
            }
            const glm::vec4 flr_col = (snapshot.heli.flare_active_s > 0.0f)
                                          ? glm::vec4(1.00f, 0.85f, 0.25f, 1.0f)
                                          : ((snapshot.heli.flare_cooldown_s > 0.0f)
                                                 ? glm::vec4(0.62f, 0.65f, 0.72f, 1.0f)
                                                 : glm::vec4(1.00f, 0.72f, 0.35f, 1.0f));
            debug_font_.draw_rect(158.0f, 148.0f, 60.0f, 11.0f, {0.06f, 0.07f, 0.13f, 0.78f});
            debug_font_.draw_text(161.0f, 150.0f, ab_buf, flr_col);
        }

        if (snapshot.show_debug_overlay) {
            debug_font_.draw_rect(4.0f, 4.0f, 94.0f, 44.0f, {0.06f, 0.07f, 0.13f, 0.80f});

            char line1[64];
            char line2[64];
            char line3[128];
            char line4[128];
            const int rpm_pct = static_cast<int>(snapshot.heli.rotor_rpm * 100.0f + 0.5f);

            std::snprintf(line1, sizeof(line1), "FPS:%3d DRW:%2d",
                          static_cast<int>(snapshot.fps + 0.5f), last_draw_calls_);
            std::snprintf(line2, sizeof(line2), "MOT:%-6s%3d%%", engine_label(snapshot.heli.engine),
                          rpm_pct);
            std::snprintf(line3, sizeof(line3), "ALT:%4.1f V:%4.1f", snapshot.heli.agl_m,
                          horiz_spd);
            std::snprintf(line4, sizeof(line4), "%-14s", map.id.c_str());

            debug_font_.draw_text(6.0f, 6.0f, line1, {0.96f, 0.96f, 0.94f, 1.0f});
            debug_font_.draw_text(6.0f, 16.0f, line2, {1.00f, 0.85f, 0.29f, 1.0f});
            debug_font_.draw_text(6.0f, 26.0f, line3, {0.56f, 0.82f, 0.94f, 1.0f});
            debug_font_.draw_text(6.0f, 36.0f, line4, {0.64f, 0.82f, 0.35f, 1.0f});

            if (!snapshot.show_touch_controls && (snapshot.heli.engine == EngineState::Off ||
                                                  snapshot.heli.engine == EngineState::Crashed)) {
                const char* hint = (snapshot.heli.engine == EngineState::Crashed)
                                       ? strings::kHintCrashed
                                       : strings::kHintStart;
                debug_font_.draw_rect(4.0f, 164.0f, 206.0f, 12.0f, {0.06f, 0.07f, 0.13f, 0.80f});
                debug_font_.draw_text(8.0f, 165.0f, hint, {1.00f, 0.85f, 0.29f, 1.0f});
            }
        }

        if (snapshot.survivor != nullptr && snapshot.survivor->has_pending_draft()) {
            debug_font_.draw_rect(0.0f, 0.0f, static_cast<float>(kInternalWidth),
                                  static_cast<float>(kInternalHeight),
                                  {0.03f, 0.04f, 0.09f, 0.72f});
            debug_font_.draw_text(52.0f, 34.0f, "SUBIU DE NIVEL! ESCOLHA [1 / 2 / 3]",
                                  {1.00f, 0.88f, 0.30f, 1.0f});
            const auto& choices = snapshot.survivor->draft_choices();
            for (int i = 0; i < 3; ++i) {
                const UiRect r = MenuRenderer::survivor_draft_card_rect(i);
                const bool hov = snapshot.ui.ui_mouse_active &&
                                 r.contains(snapshot.ui.ui_mouse_x, snapshot.ui.ui_mouse_y);
                debug_font_.draw_rect(r.x, r.y, r.w, r.h,
                                      hov ? glm::vec4(0.18f, 0.25f, 0.42f, 0.96f)
                                          : glm::vec4(0.09f, 0.12f, 0.22f, 0.94f));
                debug_font_.draw_rect(r.x, r.y, r.w, 12.0f,
                                      hov ? glm::vec4(1.00f, 0.78f, 0.25f, 0.95f)
                                          : glm::vec4(0.26f, 0.42f, 0.68f, 0.95f));
                char key_lbl[32];
                std::snprintf(key_lbl, sizeof(key_lbl), "OPCAO [%d]", i + 1);
                debug_font_.draw_text(r.x + 18.0f, r.y + 2.0f, key_lbl,
                                      hov ? glm::vec4(0.05f, 0.06f, 0.10f, 1.0f)
                                          : glm::vec4(0.96f, 0.98f, 1.00f, 1.0f));
                debug_font_.draw_text(r.x + 4.0f, r.y + 22.0f,
                                      SurvivorDirector::upgrade_title(choices[i]),
                                      {1.00f, 0.88f, 0.35f, 1.0f});
                debug_font_.draw_text(r.x + 4.0f, r.y + 42.0f,
                                      SurvivorDirector::upgrade_desc(choices[i]),
                                      {0.78f, 0.90f, 0.96f, 1.0f});
            }
        }

        if (snapshot.show_touch_controls) {
            debug_font_.draw_text(239.0f, 144.0f, "M", {1.0f, 1.0f, 1.0f, 0.9f});
            debug_font_.draw_text(239.0f, 116.0f, "R", {1.0f, 1.0f, 1.0f, 0.9f});
            debug_font_.draw_text(277.0f, 94.0f, "I", {1.0f, 1.0f, 1.0f, 0.9f});
            debug_font_.draw_text(301.0f, 48.0f, "P", {1.0f, 1.0f, 1.0f, 0.9f});
        }
        debug_font_.flush(ui_shader_, kInternalWidth, kInternalHeight, draws);
    }

    // 3. Blit 320x180 FBO to default framebuffer with GL_NEAREST integer scaling & black bars
    Framebuffer::bind_default();
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, drawable_width, drawable_height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    const ViewportRect vp =
        compute_integer_viewport(drawable_width, drawable_height, kInternalWidth, kInternalHeight,
                                 snapshot.max_render_scale);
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
