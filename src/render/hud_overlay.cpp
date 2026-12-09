#include "render/hud_overlay.hpp"

#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace h3d {

namespace {

bool project_to_screen(glm::vec3 world_pos, const glm::mat4& vp, int screen_w, int screen_h,
                       glm::vec2& out_px) {
    const glm::vec4 clip = vp * glm::vec4(world_pos, 1.0f);
    if (clip.w <= 0.05f) {
        return false;
    }
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.z < -1.0f || ndc.z > 1.0f) {
        return false;
    }
    out_px.x = (ndc.x * 0.5f + 0.5f) * static_cast<float>(screen_w);
    out_px.y = (-ndc.y * 0.5f + 0.5f) * static_cast<float>(screen_h);
    return true;
}

} // namespace

HudOverlay::~HudOverlay() {
    shutdown();
}

Result<void> HudOverlay::init(const std::string& hud_png_path, const std::string& hud_json_path,
                              const std::string& vignette_png_path) {
    shutdown();

    auto atlas_res = SpriteAtlas::from_json_file(hud_json_path);
    if (atlas_res.is_err()) {
        return Result<void>::err(atlas_res.error().message);
    }
    hud_atlas_ = std::move(atlas_res.value());

    auto hud_res = Texture2D::from_png(hud_png_path);
    if (hud_res.is_err()) {
        return Result<void>::err(hud_res.error().message);
    }
    hud_tex_ = std::move(hud_res.value());

    auto vig_res = Texture2D::from_png(vignette_png_path);
    if (vig_res.is_err()) {
        return Result<void>::err(vig_res.error().message);
    }
    vignette_tex_ = std::move(vig_res.value());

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

    hud_verts_.resize(kMaxQuads * 6);
    vig_verts_.resize(6);
    hud_vert_count_ = 0;
    vig_vert_count_ = 0;
    initialized_ = true;
    return Result<void>::ok();
}

void HudOverlay::shutdown() {
    if (vbo_ != 0) {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_ != 0) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    hud_tex_ = Texture2D{};
    vignette_tex_ = Texture2D{};
    hud_verts_.clear();
    vig_verts_.clear();
    hud_vert_count_ = 0;
    vig_vert_count_ = 0;
    initialized_ = false;
}

void HudOverlay::push_quad(std::vector<UiVertex>& dst, std::size_t& count, float x, float y,
                           float w, float h, glm::vec4 uv_rect, glm::vec4 color) {
    if (count + 6 > dst.size()) {
        return;
    }
    const float rx = std::round(x);
    const float ry = std::round(y);
    auto* v = &dst[count];
    v[0] = {{rx, ry}, {uv_rect.x, uv_rect.y}, color};
    v[1] = {{rx + w, ry}, {uv_rect.z, uv_rect.y}, color};
    v[2] = {{rx + w, ry + h}, {uv_rect.z, uv_rect.w}, color};
    v[3] = {{rx, ry}, {uv_rect.x, uv_rect.y}, color};
    v[4] = {{rx + w, ry + h}, {uv_rect.z, uv_rect.w}, color};
    v[5] = {{rx, ry + h}, {uv_rect.x, uv_rect.w}, color};
    count += 6;
}

void HudOverlay::draw(const ShaderProgram& ui_shader, const CombatSim& combat,
                      const HelicopterState& heli, float fuel_capacity, glm::vec3 aim_dir,
                      const glm::mat4& view_proj, int screen_w, int screen_h, float alpha,
                      int& out_draw_calls) {
    if (!initialized_) {
        return;
    }

    hud_vert_count_ = 0;
    vig_vert_count_ = 0;

    // 1. Damage flash vignette
    if (combat.damage_flash_alpha() > 0.01f) {
        const float a = std::clamp(combat.damage_flash_alpha(), 0.0f, 1.0f) * 0.78f;
        push_quad(vig_verts_, vig_vert_count_, 0.0f, 0.0f, static_cast<float>(screen_w),
                  static_cast<float>(screen_h), {0.0f, 0.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, a});
    }

    // 2. Crosshair aligned with actual weapon aim direction
    if (combat.player_hp() > 0.0f && heli.engine != EngineState::Crashed) {
        const float yaw_rad = glm::radians(heli.yaw_deg);
        const glm::vec3 heli_fwd(std::sin(yaw_rad), 0.0f, -std::cos(yaw_rad));
        const glm::vec3 muzzle = heli.pos + heli_fwd * 1.6f + glm::vec3(0.0f, -0.35f, 0.0f);
        glm::vec2 reticle_px(static_cast<float>(screen_w) * 0.5f,
                             static_cast<float>(screen_h) * 0.5f);
        if (project_to_screen(muzzle + aim_dir * 48.0f, view_proj, screen_w, screen_h,
                              reticle_px)) {
            reticle_px.x = std::clamp(reticle_px.x, 12.0f, static_cast<float>(screen_w) - 12.0f);
            reticle_px.y = std::clamp(reticle_px.y, 12.0f, static_cast<float>(screen_h) - 12.0f);
        }
        const char* cross_name = (combat.hit_marker_timer() > 0.0f) ? "crosshair_hit" : "crosshair";
        if (const AtlasRect* cr = hud_atlas_.find_rect(cross_name)) {
            const float cw = static_cast<float>(cr->w);
            const float ch = static_cast<float>(cr->h);
            push_quad(hud_verts_, hud_vert_count_, reticle_px.x - cw * 0.5f,
                      reticle_px.y - ch * 0.5f, cw, ch, hud_atlas_.uv_rect(*cr),
                      {1.0f, 1.0f, 1.0f, 0.92f});
        }
    }

    // 3. Missile lock-on reticle projected onto locked enemy
    const int lock_idx = combat.lock_target_index();
    if (lock_idx >= 0 && lock_idx < static_cast<int>(CombatSim::kMaxEnemies)) {
        const auto& target = combat.enemies()[static_cast<std::size_t>(lock_idx)];
        if (target.active && target.alive) {
            const float t = std::clamp(alpha, 0.0f, 1.0f);
            const glm::vec3 interp_pos = target.prev_pos + (target.pos - target.prev_pos) * t;
            const glm::vec3 center =
                interp_pos +
                glm::vec3(0.0f, combat.enemy_specs().get(target.type).hit_height_m * 0.5f, 0.0f);
            glm::vec2 lock_px{};
            if (project_to_screen(center, view_proj, screen_w, screen_h, lock_px)) {
                const bool ready = combat.lock_ready();
                const char* lock_name = ready ? "lock_locked" : "lock_searching";
                if (const AtlasRect* lr = hud_atlas_.find_rect(lock_name)) {
                    const float lw = static_cast<float>(lr->w);
                    const float lh = static_cast<float>(lr->h);
                    const glm::vec4 col = ready ? glm::vec4(1.0f, 0.25f, 0.25f, 1.0f)
                                                : glm::vec4(1.0f, 0.85f, 0.30f,
                                                            0.55f + combat.lock_progress() * 0.4f);
                    push_quad(hud_verts_, hud_vert_count_, lock_px.x - lw * 0.5f,
                              lock_px.y - lh * 0.5f, lw, lh, hud_atlas_.uv_rect(*lr), col);
                }
            }
        }
    }

    // 4. Bottom-left Fuel, Health & MG Ammo bars + Missile icon
    const float fuel_frac = std::clamp(heli.fuel / std::max(1.0f, fuel_capacity), 0.0f, 1.0f);
    const float hp_frac =
        std::clamp(combat.player_hp() / std::max(1.0f, combat.player_max_hp()), 0.0f, 1.0f);
    const float ammo_frac = std::clamp(static_cast<float>(combat.mg_ammo()) /
                                           static_cast<float>(std::max(1, combat.mg_max_ammo())),
                                       0.0f, 1.0f);

    const AtlasRect* bar_frame = hud_atlas_.find_rect("bar_frame");
    const AtlasRect* fuel_fill =
        hud_atlas_.find_rect(fuel_frac <= 0.20f ? "bar_fill_danger" : "bar_fill_fuel");
    const AtlasRect* hp_fill =
        hud_atlas_.find_rect(hp_frac <= 0.30f ? "bar_fill_danger" : "bar_fill_health");
    const AtlasRect* ammo_fill = hud_atlas_.find_rect("bar_fill_ammo");
    const AtlasRect* icon_fuel = hud_atlas_.find_rect("icon_fuel");
    const AtlasRect* icon_hp = hud_atlas_.find_rect("icon_health");
    const AtlasRect* icon_ammo = hud_atlas_.find_rect("icon_ammo");
    const AtlasRect* icon_msl = hud_atlas_.find_rect("icon_missile");

    if (bar_frame && fuel_fill && icon_fuel) {
        const float y_fuel = 114.0f;
        push_quad(hud_verts_, hud_vert_count_, 5.0f, y_fuel - 2.0f,
                  static_cast<float>(icon_fuel->w), static_cast<float>(icon_fuel->h),
                  hud_atlas_.uv_rect(*icon_fuel), glm::vec4(1.0f));
        push_quad(hud_verts_, hud_vert_count_, 19.0f, y_fuel, static_cast<float>(bar_frame->w),
                  static_cast<float>(bar_frame->h), hud_atlas_.uv_rect(*bar_frame),
                  glm::vec4(1.0f));
        if (fuel_frac > 0.0f) {
            AtlasRect crop = *fuel_fill;
            crop.w = std::max(
                1, static_cast<int>(std::round(static_cast<float>(fuel_fill->w) * fuel_frac)));
            push_quad(hud_verts_, hud_vert_count_, 20.0f, y_fuel + 2.0f, static_cast<float>(crop.w),
                      static_cast<float>(crop.h), hud_atlas_.uv_rect(crop, 0.0f), glm::vec4(1.0f));
        }
    }

    if (bar_frame && hp_fill && icon_hp) {
        const float y_hp = 126.0f;
        push_quad(hud_verts_, hud_vert_count_, 5.0f, y_hp, static_cast<float>(icon_hp->w),
                  static_cast<float>(icon_hp->h), hud_atlas_.uv_rect(*icon_hp), glm::vec4(1.0f));
        push_quad(hud_verts_, hud_vert_count_, 19.0f, y_hp, static_cast<float>(bar_frame->w),
                  static_cast<float>(bar_frame->h), hud_atlas_.uv_rect(*bar_frame),
                  glm::vec4(1.0f));
        if (hp_frac > 0.0f) {
            AtlasRect crop = *hp_fill;
            crop.w =
                std::max(1, static_cast<int>(std::round(static_cast<float>(hp_fill->w) * hp_frac)));
            push_quad(hud_verts_, hud_vert_count_, 20.0f, y_hp + 2.0f, static_cast<float>(crop.w),
                      static_cast<float>(crop.h), hud_atlas_.uv_rect(crop, 0.0f), glm::vec4(1.0f));
        }
    }

    if (bar_frame && ammo_fill && icon_ammo) {
        const float y_mg = 138.0f;
        push_quad(hud_verts_, hud_vert_count_, 5.0f, y_mg - 2.0f, static_cast<float>(icon_ammo->w),
                  static_cast<float>(icon_ammo->h), hud_atlas_.uv_rect(*icon_ammo),
                  glm::vec4(1.0f));
        push_quad(hud_verts_, hud_vert_count_, 19.0f, y_mg, static_cast<float>(bar_frame->w),
                  static_cast<float>(bar_frame->h), hud_atlas_.uv_rect(*bar_frame),
                  glm::vec4(1.0f));
        if (ammo_frac > 0.0f) {
            AtlasRect crop = *ammo_fill;
            crop.w = std::max(
                1, static_cast<int>(std::round(static_cast<float>(ammo_fill->w) * ammo_frac)));
            push_quad(hud_verts_, hud_vert_count_, 20.0f, y_mg + 2.0f, static_cast<float>(crop.w),
                      static_cast<float>(crop.h), hud_atlas_.uv_rect(crop, 0.0f), glm::vec4(1.0f));
        }
    }

    if (icon_msl) {
        const float y_msl = 150.0f;
        for (int i = 0; i < combat.missiles_ammo(); ++i) {
            push_quad(hud_verts_, hud_vert_count_, 5.0f + static_cast<float>(i) * 14.0f, y_msl,
                      static_cast<float>(icon_msl->w) * 0.72f,
                      static_cast<float>(icon_msl->h) * 0.72f, hud_atlas_.uv_rect(*icon_msl),
                      glm::vec4(1.0f));
        }
    }

    if (vig_vert_count_ == 0 && hud_vert_count_ == 0) {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    ui_shader.bind();
    ui_shader.set_vec2("u_screen_size",
                       glm::vec2(static_cast<float>(screen_w), static_cast<float>(screen_h)));
    ui_shader.set_int("u_use_texture", 1);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);

    if (vig_vert_count_ > 0) {
        vignette_tex_.bind(GL_TEXTURE0);
        ui_shader.set_int("u_tex", 0);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        static_cast<GLsizeiptr>(vig_vert_count_ * sizeof(UiVertex)),
                        vig_verts_.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vig_vert_count_));
        ++out_draw_calls;
    }

    if (hud_vert_count_ > 0) {
        hud_tex_.bind(GL_TEXTURE0);
        ui_shader.set_int("u_tex", 0);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        static_cast<GLsizeiptr>(hud_vert_count_ * sizeof(UiVertex)),
                        hud_verts_.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(hud_vert_count_));
        ++out_draw_calls;
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

} // namespace h3d
