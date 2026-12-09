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
                              const std::string& vignette_png_path,
                              const std::string& compass_png_path,
                              const std::string& touch_png_path,
                              const std::string& touch_json_path) {
    shutdown();

    auto atlas_res = SpriteAtlas::from_json_file(hud_json_path);
    if (atlas_res.is_err()) {
        return Result<void>::err(atlas_res.error().message);
    }
    hud_atlas_ = std::move(atlas_res.value());

    auto touch_atlas_res = SpriteAtlas::from_json_file(touch_json_path);
    if (touch_atlas_res.is_err()) {
        return Result<void>::err(touch_atlas_res.error().message);
    }
    touch_atlas_ = std::move(touch_atlas_res.value());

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

    auto cmp_res = Texture2D::from_png(compass_png_path, true, false);
    if (cmp_res.is_err()) {
        return Result<void>::err(cmp_res.error().message);
    }
    compass_tex_ = std::move(cmp_res.value());

    auto tch_res = Texture2D::from_png(touch_png_path);
    if (tch_res.is_err()) {
        return Result<void>::err(tch_res.error().message);
    }
    touch_tex_ = std::move(tch_res.value());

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
    compass_verts_.resize(6);
    touch_verts_.resize(64 * 6);
    hud_vert_count_ = 0;
    vig_vert_count_ = 0;
    compass_vert_count_ = 0;
    touch_vert_count_ = 0;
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
    compass_tex_ = Texture2D{};
    touch_tex_ = Texture2D{};
    hud_verts_.clear();
    vig_verts_.clear();
    compass_verts_.clear();
    touch_verts_.clear();
    hud_vert_count_ = 0;
    vig_vert_count_ = 0;
    compass_vert_count_ = 0;
    touch_vert_count_ = 0;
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

void HudOverlay::push_rotated_quad(std::vector<UiVertex>& dst, std::size_t& count, float cx,
                                   float cy, float w, float h, float angle_rad, glm::vec4 uv_rect,
                                   glm::vec4 color) {
    if (count + 6 > dst.size()) {
        return;
    }
    const float c = std::cos(angle_rad);
    const float s = std::sin(angle_rad);
    const float hw = w * 0.5f;
    const float hh = h * 0.5f;

    auto rot = [&](float lx, float ly) -> glm::vec2 {
        return {cx + lx * c - ly * s, cy + lx * s + ly * c};
    };

    const glm::vec2 p0 = rot(-hw, -hh);
    const glm::vec2 p1 = rot(hw, -hh);
    const glm::vec2 p2 = rot(hw, hh);
    const glm::vec2 p3 = rot(-hw, hh);

    auto* v = &dst[count];
    v[0] = {p0, {uv_rect.x, uv_rect.y}, color};
    v[1] = {p1, {uv_rect.z, uv_rect.y}, color};
    v[2] = {p2, {uv_rect.z, uv_rect.w}, color};
    v[3] = {p0, {uv_rect.x, uv_rect.y}, color};
    v[4] = {p2, {uv_rect.z, uv_rect.w}, color};
    v[5] = {p3, {uv_rect.x, uv_rect.w}, color};
    count += 6;
}

void HudOverlay::draw(const ShaderProgram& ui_shader, const FrameSnapshot& snapshot,
                      const glm::mat4& view_proj, int screen_w, int screen_h, int& out_draw_calls) {
    if (!initialized_ || snapshot.combat == nullptr) {
        return;
    }

    const CombatSim& combat = *snapshot.combat;
    const HelicopterState& heli = snapshot.heli;

    hud_vert_count_ = 0;
    vig_vert_count_ = 0;
    compass_vert_count_ = 0;
    touch_vert_count_ = 0;

    // 1. Damage flash vignette
    if (combat.damage_flash_alpha() > 0.01f) {
        const float a = std::clamp(combat.damage_flash_alpha(), 0.0f, 1.0f) * 0.78f;
        push_quad(vig_verts_, vig_vert_count_, 0.0f, 0.0f, static_cast<float>(screen_w),
                  static_cast<float>(screen_h), {0.0f, 0.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, a});
    }

    // 2. Top-center sliding compass (120 px window centered on heli yaw_deg)
    {
        const float u_center = heli.yaw_deg / 360.0f;
        const float u_half = (120.0f * 0.5f) / 360.0f;
        push_quad(compass_verts_, compass_vert_count_, 100.0f, 4.0f, 120.0f, 14.0f,
                  {u_center - u_half, 0.0f, u_center + u_half, 1.0f}, {1.0f, 1.0f, 1.0f, 0.92f});
    }

    // 3. Crosshair aligned with actual weapon aim direction
    if (combat.player_hp() > 0.0f && heli.engine != EngineState::Crashed) {
        const float yaw_rad = glm::radians(heli.yaw_deg);
        const glm::vec3 heli_fwd(std::sin(yaw_rad), 0.0f, -std::cos(yaw_rad));
        const glm::vec3 muzzle = heli.pos + heli_fwd * 1.6f + glm::vec3(0.0f, -0.35f, 0.0f);
        glm::vec2 reticle_px(static_cast<float>(screen_w) * 0.5f,
                             static_cast<float>(screen_h) * 0.5f);
        if (project_to_screen(muzzle + snapshot.aim_dir * 48.0f, view_proj, screen_w, screen_h,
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

    // 4. Missile lock-on reticle projected onto locked enemy
    const int lock_idx = combat.lock_target_index();
    if (lock_idx >= 0 && lock_idx < static_cast<int>(CombatSim::kMaxEnemies)) {
        const auto& target = combat.enemies()[static_cast<std::size_t>(lock_idx)];
        if (target.active && target.alive) {
            const float t = std::clamp(snapshot.interpolation_alpha, 0.0f, 1.0f);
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

    // 5. Objective arrow under compass pointing toward active objective
    if (snapshot.mission != nullptr) {
        glm::vec3 obj_pos{};
        if (snapshot.mission->active_target_position(combat, obj_pos)) {
            const float dx = obj_pos.x - heli.pos.x;
            const float dz = obj_pos.z - heli.pos.z;
            const float target_yaw = std::atan2(dx, -dz);
            const float rel_angle = target_yaw - glm::radians(heli.yaw_deg);
            const bool urgent =
                (combat.player_hp() <= 30.0f || heli.fuel <= snapshot.fuel_capacity * 0.2f);
            const char* arr_name = urgent ? "objective_arrow_danger" : "objective_arrow";
            if (const AtlasRect* ar = hud_atlas_.find_rect(arr_name)) {
                push_rotated_quad(hud_verts_, hud_vert_count_, 160.0f, 30.0f,
                                  static_cast<float>(ar->w), static_cast<float>(ar->h), rel_angle,
                                  hud_atlas_.uv_rect(*ar), glm::vec4(1.0f));
            }
        }
    }

    // 6. Radar minimap (bottom-right on desktop, top-left under telemetry if touch is visible)
    if (const AtlasRect* rf = hud_atlas_.find_rect("radar_frame")) {
        const float rx = snapshot.show_touch_controls ? 4.0f : 252.0f;
        const float ry = snapshot.show_touch_controls ? 36.0f : 112.0f;
        const float rcx = rx + 32.0f;
        const float rcy = ry + 32.0f;
        push_quad(hud_verts_, hud_vert_count_, rx, ry, static_cast<float>(rf->w),
                  static_cast<float>(rf->h), hud_atlas_.uv_rect(*rf), {1.0f, 1.0f, 1.0f, 0.88f});

        const float rad = glm::radians(heli.yaw_deg);
        const glm::vec2 fwd(std::sin(rad), -std::cos(rad));
        const glm::vec2 right(std::cos(rad), std::sin(rad));
        constexpr float kRadarRangeM = 120.0f;
        constexpr float kRadarRadiusPx = 27.0f;

        auto to_radar = [&](float wx, float wz) -> glm::vec2 {
            const glm::vec2 d(wx - heli.pos.x, wz - heli.pos.z);
            glm::vec2 px((d.x * right.x + d.y * right.y) / kRadarRangeM * kRadarRadiusPx,
                         -(d.x * fwd.x + d.y * fwd.y) / kRadarRangeM * kRadarRadiusPx);
            const float plen = std::hypot(px.x, px.y);
            if (plen > kRadarRadiusPx) {
                px *= (kRadarRadiusPx / plen);
            }
            return {rcx + px.x, rcy + px.y};
        };

        if (snapshot.map != nullptr) {
            if (const AtlasRect* bp = hud_atlas_.find_rect("blip_pad")) {
                for (const auto& pad : snapshot.map->helipads) {
                    const glm::vec2 p = to_radar(pad.pos.x, pad.pos.y);
                    push_quad(hud_verts_, hud_vert_count_, p.x - 1.5f, p.y - 1.5f, 3.0f, 3.0f,
                              hud_atlas_.uv_rect(*bp), glm::vec4(1.0f));
                }
            }
        }
        if (const AtlasRect* be = hud_atlas_.find_rect("blip_enemy")) {
            for (const auto& e : combat.enemies()) {
                if (!e.active || !e.alive) {
                    continue;
                }
                const glm::vec2 p = to_radar(e.pos.x, e.pos.z);
                push_quad(hud_verts_, hud_vert_count_, p.x - 1.5f, p.y - 1.5f, 3.0f, 3.0f,
                          hud_atlas_.uv_rect(*be), glm::vec4(1.0f));
            }
        }
        if (snapshot.mission != nullptr) {
            glm::vec3 obj_pos{};
            if (snapshot.mission->active_target_position(combat, obj_pos)) {
                if (const AtlasRect* bo = hud_atlas_.find_rect("blip_objective")) {
                    const glm::vec2 p = to_radar(obj_pos.x, obj_pos.z);
                    push_quad(hud_verts_, hud_vert_count_, p.x - 1.5f, p.y - 1.5f, 3.0f, 3.0f,
                              hud_atlas_.uv_rect(*bo), glm::vec4(1.0f));
                }
            }
        }
        if (const AtlasRect* bpl = hud_atlas_.find_rect("blip_player")) {
            push_quad(hud_verts_, hud_vert_count_, rcx - 3.5f, rcy - 3.5f, 7.0f, 7.0f,
                      hud_atlas_.uv_rect(*bpl), glm::vec4(1.0f));
        }
    }

    // 7. Bottom-left Fuel, Health & MG Ammo bars + Missile icons
    const float fuel_frac =
        std::clamp(heli.fuel / std::max(1.0f, snapshot.fuel_capacity), 0.0f, 1.0f);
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

    // 8. Virtual Touch Controls overlay
    if (snapshot.show_touch_controls) {
        const AtlasRect* jbase = touch_atlas_.find_rect("joystick_base");
        const AtlasRect* jknob = touch_atlas_.find_rect("joystick_knob");
        const AtlasRect* btn_n = touch_atlas_.find_rect("btn_round");
        const AtlasRect* btn_p = touch_atlas_.find_rect("btn_round_pressed");
        if (jbase && jknob) {
            const float br = 44.0f;
            const float kr = 20.0f;
            const glm::vec2 lc(40.0f, 138.0f);
            const glm::vec2 rc(280.0f, 138.0f);
            push_quad(touch_verts_, touch_vert_count_, lc.x - br * 0.5f, lc.y - br * 0.5f, br, br,
                      touch_atlas_.uv_rect(*jbase), {1.0f, 1.0f, 1.0f, 0.55f});
            push_quad(touch_verts_, touch_vert_count_,
                      lc.x + snapshot.touch_left_knob.x * 22.0f - kr * 0.5f,
                      lc.y + snapshot.touch_left_knob.y * 22.0f - kr * 0.5f, kr, kr,
                      touch_atlas_.uv_rect(*jknob), {1.0f, 1.0f, 1.0f, 0.80f});

            push_quad(touch_verts_, touch_vert_count_, rc.x - br * 0.5f, rc.y - br * 0.5f, br, br,
                      touch_atlas_.uv_rect(*jbase), {1.0f, 1.0f, 1.0f, 0.55f});
            push_quad(touch_verts_, touch_vert_count_,
                      rc.x + snapshot.touch_right_knob.x * 22.0f - kr * 0.5f,
                      rc.y + snapshot.touch_right_knob.y * 22.0f - kr * 0.5f, kr, kr,
                      touch_atlas_.uv_rect(*jknob), {1.0f, 1.0f, 1.0f, 0.80f});
        }
        if (btn_n && btn_p) {
            auto draw_tbtn = [&](float cx, float cy, bool pressed, glm::vec4 tint) {
                const AtlasRect* b = pressed ? btn_p : btn_n;
                push_quad(touch_verts_, touch_vert_count_, cx - 11.0f, cy - 11.0f, 22.0f, 22.0f,
                          touch_atlas_.uv_rect(*b), tint);
            };
            draw_tbtn(242.0f, 148.0f, snapshot.touch_fire_pressed, {1.0f, 0.85f, 0.35f, 0.72f});
            draw_tbtn(242.0f, 120.0f, snapshot.touch_missile_pressed, {1.0f, 0.45f, 0.35f, 0.72f});
            draw_tbtn(280.0f, 98.0f, snapshot.touch_engine_pressed, {0.45f, 0.92f, 0.52f, 0.72f});
            draw_tbtn(304.0f, 52.0f, snapshot.touch_pause_pressed, {0.75f, 0.85f, 0.95f, 0.72f});
        }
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

    auto flush_tex = [&](const Texture2D& tex, const std::vector<UiVertex>& verts,
                         std::size_t vcount) {
        if (vcount == 0 || !tex.valid()) {
            return;
        }
        tex.bind(GL_TEXTURE0);
        ui_shader.set_int("u_tex", 0);
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(vcount * sizeof(UiVertex)),
                        verts.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vcount));
        ++out_draw_calls;
    };

    flush_tex(vignette_tex_, vig_verts_, vig_vert_count_);
    flush_tex(compass_tex_, compass_verts_, compass_vert_count_);
    flush_tex(hud_tex_, hud_verts_, hud_vert_count_);
    flush_tex(touch_tex_, touch_verts_, touch_vert_count_);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

} // namespace h3d
