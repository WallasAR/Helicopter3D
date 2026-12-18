#include "render/menu_renderer.hpp"

#include "game/strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace h3d {

namespace {

const char* medal_sprite_name(MedalRank rank) {
    switch (rank) {
    case MedalRank::Gold:
        return "medal_gold";
    case MedalRank::Silver:
        return "medal_silver";
    case MedalRank::Bronze:
        return "medal_bronze";
    case MedalRank::None:
    default:
        return nullptr;
    }
}

const char* medal_label(MedalRank rank) {
    switch (rank) {
    case MedalRank::Gold:
        return "OURO";
    case MedalRank::Silver:
        return "PRATA";
    case MedalRank::Bronze:
        return "BRONZE";
    case MedalRank::None:
    default:
        return "NENHUMA";
    }
}

const char* skin_label(int idx) {
    static constexpr const char* kLabels[PlayerProfile::kSkinCount] = {
        "VERDE TATICO", "DESERTO AREIA", "URBANO CINZA", "RESGATE ALVO", "BLACK OPS",
    };
    if (idx < 0 || idx >= PlayerProfile::kSkinCount) {
        return kLabels[0];
    }
    return kLabels[idx];
}

const char* map_short_title(const std::string& id) {
    if (id == "teste_01") {
        return "01 PLANICIE/LAGO";
    }
    if (id == "deserto_02") {
        return "02 DESERTO CANION";
    }
    if (id == "floresta_03") {
        return "03 FLORESTA VALE";
    }
    return id.c_str();
}

} // namespace

UiRect MenuRenderer::main_menu_button(int idx) {
    return {96.0f, 62.0f + static_cast<float>(idx) * 17.0f, 128.0f, 15.0f};
}

UiRect MenuRenderer::map_card_rect(int idx) {
    return {6.0f, 22.0f + static_cast<float>(idx) * 32.0f, 148.0f, 28.0f};
}

UiRect MenuRenderer::upgrade_row_rect(int idx) {
    return {162.0f, 22.0f + static_cast<float>(idx) * 18.0f, 152.0f, 16.0f};
}

UiRect MenuRenderer::skin_prev_rect() {
    return {162.0f, 108.0f, 18.0f, 18.0f};
}

UiRect MenuRenderer::skin_next_rect() {
    return {296.0f, 108.0f, 18.0f, 18.0f};
}

UiRect MenuRenderer::footer_back_rect() {
    return {6.0f, 154.0f, 76.0f, 20.0f};
}

UiRect MenuRenderer::footer_go_rect() {
    return {206.0f, 154.0f, 108.0f, 20.0f};
}

UiRect MenuRenderer::briefing_back_rect() {
    return {28.0f, 136.0f, 92.0f, 20.0f};
}

UiRect MenuRenderer::briefing_go_rect() {
    return {196.0f, 136.0f, 96.0f, 20.0f};
}

UiRect MenuRenderer::pause_button_rect(int idx) {
    return {92.0f, 52.0f + static_cast<float>(idx) * 22.0f, 136.0f, 18.0f};
}

UiRect MenuRenderer::settings_row_rect(int idx) {
    return {52.0f, 44.0f + static_cast<float>(idx) * 22.0f, 216.0f, 18.0f};
}

UiRect MenuRenderer::settings_back_rect() {
    return {112.0f, 136.0f, 96.0f, 18.0f};
}

UiRect MenuRenderer::result_button_rect(int idx) {
    const float bx = 18.0f + static_cast<float>(idx) * 96.0f;
    return {bx, 144.0f, 90.0f, 20.0f};
}

UiRect MenuRenderer::survivor_draft_card_rect(int idx) {
    const float cx = 14.0f + static_cast<float>(idx) * 98.0f;
    return {cx, 54.0f, 94.0f, 76.0f};
}

MenuRenderer::~MenuRenderer() {
    shutdown();
}

Result<void> MenuRenderer::init(const std::string& hud_png, const std::string& hud_json,
                                const std::string& logo_png, const std::string& skins_png,
                                const std::string& skins_json) {
    shutdown();

    auto hud_atlas_res = SpriteAtlas::from_json_file(hud_json);
    if (hud_atlas_res.is_err()) {
        return Result<void>::err(hud_atlas_res.error().message);
    }
    hud_atlas_ = std::move(hud_atlas_res.value());

    auto hud_tex_res = Texture2D::from_png(hud_png);
    if (hud_tex_res.is_err()) {
        return Result<void>::err(hud_tex_res.error().message);
    }
    hud_tex_ = std::move(hud_tex_res.value());

    auto logo_res = Texture2D::from_png(logo_png);
    if (logo_res.is_err()) {
        return Result<void>::err(logo_res.error().message);
    }
    logo_tex_ = std::move(logo_res.value());

    auto skins_atlas_res = SpriteAtlas::from_json_file(skins_json);
    if (skins_atlas_res.is_err()) {
        return Result<void>::err(skins_atlas_res.error().message);
    }
    skins_atlas_ = std::move(skins_atlas_res.value());

    auto skins_tex_res = Texture2D::from_png(skins_png);
    if (skins_tex_res.is_err()) {
        return Result<void>::err(skins_tex_res.error().message);
    }
    skins_tex_ = std::move(skins_tex_res.value());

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
    logo_verts_.resize(6);
    skin_verts_.resize(12);
    hud_vert_count_ = 0;
    logo_vert_count_ = 0;
    skin_vert_count_ = 0;
    initialized_ = true;
    return Result<void>::ok();
}

void MenuRenderer::shutdown() {
    if (vbo_ != 0) {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_ != 0) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    hud_tex_ = Texture2D{};
    logo_tex_ = Texture2D{};
    skins_tex_ = Texture2D{};
    hud_verts_.clear();
    logo_verts_.clear();
    skin_verts_.clear();
    hud_vert_count_ = 0;
    logo_vert_count_ = 0;
    skin_vert_count_ = 0;
    initialized_ = false;
}

void MenuRenderer::push_quad(std::vector<UiVertex>& dst, std::size_t& count, float x, float y,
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

void MenuRenderer::push_9slice(std::vector<UiVertex>& dst, std::size_t& count, float x, float y,
                               float w, float h, const AtlasRect& rect, const SpriteAtlas& atlas,
                               int slice_px, glm::vec4 color) {
    const float s = static_cast<float>(std::min({slice_px, rect.w / 2, rect.h / 2}));
    const float aw = static_cast<float>(atlas.width());
    const float ah = static_cast<float>(atlas.height());

    const float u0 = static_cast<float>(rect.x) / aw;
    const float u1 = static_cast<float>(rect.x + slice_px) / aw;
    const float u2 = static_cast<float>(rect.x + rect.w - slice_px) / aw;
    const float u3 = static_cast<float>(rect.x + rect.w) / aw;

    const float v0 = static_cast<float>(rect.y) / ah;
    const float v1 = static_cast<float>(rect.y + slice_px) / ah;
    const float v2 = static_cast<float>(rect.y + rect.h - slice_px) / ah;
    const float v3 = static_cast<float>(rect.y + rect.h) / ah;

    const float xs[4] = {x, x + s, x + std::max(s, w - s), x + w};
    const float ys[4] = {y, y + s, y + std::max(s, h - s), y + h};
    const float us[4] = {u0, u1, u2, u3};
    const float vs[4] = {v0, v1, v2, v3};

    for (int row = 0; row < 3; ++row) {
        const float ch = ys[row + 1] - ys[row];
        if (ch <= 0.5f) {
            continue;
        }
        for (int col = 0; col < 3; ++col) {
            const float cw = xs[col + 1] - xs[col];
            if (cw <= 0.5f) {
                continue;
            }
            push_quad(dst, count, xs[col], ys[row], cw, ch,
                      {us[col], vs[row], us[col + 1], vs[row + 1]}, color);
        }
    }
}

void MenuRenderer::draw(const ShaderProgram& ui_shader, BitmapFont& font, const MenuUiSnapshot& ui,
                        const PlayerProfile& profile, const std::vector<MapCatalogEntry>& catalog,
                        const MapData& current_map, const MissionSystem& mission, int screen_w,
                        int screen_h, int& out_draw_calls) {
    if (!initialized_) {
        return;
    }

    hud_vert_count_ = 0;
    logo_vert_count_ = 0;
    skin_vert_count_ = 0;

    const AtlasRect* panel_rect = hud_atlas_.find_rect("panel_9slice");
    const AtlasRect* btn_norm = hud_atlas_.find_rect("button_normal");
    const AtlasRect* btn_hov = hud_atlas_.find_rect("button_hover");

    auto draw_btn = [&](const UiRect& r, bool highlighted) {
        const AtlasRect* br = highlighted ? btn_hov : btn_norm;
        if (br != nullptr) {
            push_9slice(hud_verts_, hud_vert_count_, r.x, r.y, r.w, r.h, *br, hud_atlas_, 5,
                        glm::vec4(1.0f));
        }
    };

    font.begin();
    // 1. Render darkened backdrop first so panels and text layer cleanly on top
    font.draw_rect(0.0f, 0.0f, static_cast<float>(screen_w), static_cast<float>(screen_h),
                   {0.04f, 0.05f, 0.10f, 0.65f});
    font.flush(ui_shader, screen_w, screen_h, out_draw_calls);

    font.begin();

    if (ui.screen == GameScreen::Menu) {
        if (logo_tex_.valid() && logo_tex_.width() > 0 && logo_tex_.height() > 0) {
            const float max_w = 210.0f;
            const float scale = std::min(1.0f, max_w / static_cast<float>(logo_tex_.width()));
            const float lw = std::round(static_cast<float>(logo_tex_.width()) * scale);
            const float lh = std::round(static_cast<float>(logo_tex_.height()) * scale);
            const float lx = std::round((static_cast<float>(screen_w) - lw) * 0.5f);
            push_quad(logo_verts_, logo_vert_count_, lx, 14.0f, lw, lh, {0.0f, 0.0f, 1.0f, 1.0f},
                      glm::vec4(1.0f));
        }

        const char* labels[6] = {strings::kMenuPlay,         strings::kMenuSurvivor,
                                 strings::kMenuTowerDefense, strings::kMenuWorkshop,
                                 strings::kMenuSettings,     strings::kMenuQuit};
        for (int i = 0; i < 6; ++i) {
            const UiRect r = main_menu_button(i);
            const bool hov = (ui.menu_cursor == i) ||
                             (ui.ui_mouse_active && r.contains(ui.ui_mouse_x, ui.ui_mouse_y));
            draw_btn(r, hov);
            int len = 0;
            while (labels[i][len] != '\0') {
                ++len;
            }
            const float tx = r.x + (r.w - static_cast<float>(len * 6)) * 0.5f;
            font.draw_text(tx, r.y + 3.0f, labels[i],
                           hov ? glm::vec4(1.00f, 0.88f, 0.35f, 1.0f)
                               : glm::vec4(0.95f, 0.96f, 0.98f, 1.0f));
        }
        font.draw_text(34.0f, 168.0f, strings::kMenuHint, {0.72f, 0.78f, 0.88f, 1.0f});
    } else if (ui.screen == GameScreen::MapSelect) {
        font.draw_rect(0.0f, 0.0f, static_cast<float>(screen_w), 18.0f,
                       {0.06f, 0.08f, 0.14f, 0.92f});
        const char* hdr_title = strings::kMapSelectTitle;
        glm::vec4 hdr_col{1.00f, 0.85f, 0.29f, 1.0f};
        if (ui.mode == GameMode::Survivor) {
            hdr_title = "ARENA SURVIVOR";
            hdr_col = {1.00f, 0.52f, 0.35f, 1.0f};
        } else if (ui.mode == GameMode::TowerDefense) {
            hdr_title = "ARENA TOWER DEFENSE";
            hdr_col = {0.35f, 0.85f, 1.00f, 1.0f};
        }
        font.draw_text(8.0f, 4.0f, hdr_title, hdr_col);
        char cred_buf[64];
        std::snprintf(cred_buf, sizeof(cred_buf), "CREDITOS:%d", profile.credits);
        font.draw_text(224.0f, 4.0f, cred_buf, {0.56f, 0.92f, 0.52f, 1.0f});

        // Left column: map cards
        const int count = std::min(3, static_cast<int>(catalog.size()));
        for (int i = 0; i < count; ++i) {
            const UiRect r = map_card_rect(i);
            const bool selected = (ui.selected_map_index == i);
            const bool hov = ui.ui_mouse_active && r.contains(ui.ui_mouse_x, ui.ui_mouse_y);
            draw_btn(r, selected || hov);

            font.draw_text(r.x + 6.0f, r.y + 4.0f, map_short_title(catalog[i].id),
                           selected ? glm::vec4(1.0f, 0.90f, 0.35f, 1.0f)
                                    : glm::vec4(0.92f, 0.94f, 0.96f, 1.0f));

            const MapRecord* rec = profile.find_record(catalog[i].id);
            char rec_line[64];
            if (rec != nullptr && rec->best_score > 0) {
                std::snprintf(rec_line, sizeof(rec_line), "RECORDE:%d", rec->best_score);
            } else {
                std::snprintf(rec_line, sizeof(rec_line), "OURO:%d", catalog[i].gold);
            }
            font.draw_text(r.x + 6.0f, r.y + 15.0f, rec_line, {0.65f, 0.78f, 0.90f, 1.0f});

            if (rec != nullptr) {
                if (const char* mname = medal_sprite_name(rec->best_medal)) {
                    if (const AtlasRect* mr = hud_atlas_.find_rect(mname)) {
                        push_quad(hud_verts_, hud_vert_count_, r.x + r.w - 20.0f, r.y + 5.0f,
                                  static_cast<float>(mr->w), static_cast<float>(mr->h),
                                  hud_atlas_.uv_rect(*mr), glm::vec4(1.0f));
                    }
                }
            }
        }

        // Right column: workshop upgrades + skin selector
        if (panel_rect != nullptr) {
            push_9slice(hud_verts_, hud_vert_count_, 158.0f, 19.0f, 158.0f, 132.0f, *panel_rect,
                        hud_atlas_, 6, {0.85f, 0.88f, 0.95f, 0.92f});
        }

        const char* upg_names[4] = {"ROTOR", "BLINDAGEM", "TANQUE", "MUNICAO"};
        for (int i = 0; i < 4; ++i) {
            const UiRect r = upgrade_row_rect(i);
            const auto kind = static_cast<UpgradeKind>(i);
            const int lvl = profile.upgrade_level(kind);
            const bool active = (ui.workshop_cursor == i) ||
                                (ui.ui_mouse_active && r.contains(ui.ui_mouse_x, ui.ui_mouse_y));
            draw_btn(r, active);

            char row_txt[64];
            if (lvl >= PlayerProfile::kMaxUpgradeLevel) {
                std::snprintf(row_txt, sizeof(row_txt), "%-9s NV%d MAX", upg_names[i], lvl);
            } else {
                std::snprintf(row_txt, sizeof(row_txt), "%-9s NV%d %dCR", upg_names[i], lvl,
                              PlayerProfile::upgrade_cost(lvl + 1));
            }
            const bool can_buy = profile.can_buy_upgrade(kind);
            const glm::vec4 col = (lvl >= PlayerProfile::kMaxUpgradeLevel)
                                      ? glm::vec4(0.56f, 0.82f, 0.35f, 1.0f)
                                      : (can_buy ? glm::vec4(1.00f, 0.92f, 0.45f, 1.0f)
                                                 : glm::vec4(0.68f, 0.70f, 0.76f, 1.0f));
            font.draw_text(r.x + 5.0f, r.y + 3.0f, row_txt, col);
        }

        // Skin preview + < > buttons
        const UiRect sprev = skin_prev_rect();
        const UiRect snext = skin_next_rect();
        draw_btn(sprev, ui.ui_mouse_active && sprev.contains(ui.ui_mouse_x, ui.ui_mouse_y));
        draw_btn(snext, ui.ui_mouse_active && snext.contains(ui.ui_mouse_x, ui.ui_mouse_y));
        font.draw_text(sprev.x + 6.0f, sprev.y + 4.0f, "<", {1.0f, 1.0f, 1.0f, 1.0f});
        font.draw_text(snext.x + 6.0f, snext.y + 4.0f, ">", {1.0f, 1.0f, 1.0f, 1.0f});

        const char* skin_name_id = PlayerProfile::skin_id(profile.selected_skin);
        if (const AtlasRect* sr = skins_atlas_.find_rect(skin_name_id)) {
            push_quad(skin_verts_, skin_vert_count_, 206.0f, 96.0f, 64.0f, 32.0f,
                      skins_atlas_.uv_rect(*sr), glm::vec4(1.0f));
        }
        const auto loadout = PlayerProfile::skin_loadout(profile.selected_skin);
        font.draw_text(164.0f, 131.0f, skin_label(profile.selected_skin),
                       {0.88f, 0.94f, 1.00f, 1.0f});
        font.draw_text(164.0f, 141.0f, loadout.perk_summary, {1.00f, 0.85f, 0.35f, 1.0f});

        // Footer Back + Briefing/Launch buttons
        const UiRect bback = footer_back_rect();
        const UiRect bgo = footer_go_rect();
        draw_btn(bback, ui.ui_mouse_active && bback.contains(ui.ui_mouse_x, ui.ui_mouse_y));
        draw_btn(bgo, true);
        font.draw_text(bback.x + 10.0f, bback.y + 5.0f, "VOLTAR", {0.9f, 0.9f, 0.95f, 1.0f});
        font.draw_text(bgo.x + 12.0f, bgo.y + 5.0f, "BRIEFING ->", {1.0f, 0.9f, 0.32f, 1.0f});
    } else if (ui.screen == GameScreen::Briefing) {
        if (panel_rect != nullptr) {
            push_9slice(hud_verts_, hud_vert_count_, 16.0f, 12.0f, 288.0f, 156.0f, *panel_rect,
                        hud_atlas_, 6, glm::vec4(1.0f));
        }
        if (ui.mode == GameMode::Survivor) {
            font.draw_text(26.0f, 20.0f, "MODO SURVIVOR (ONDAS):", {1.00f, 0.52f, 0.35f, 1.0f});
            font.draw_text(26.0f, 32.0f, map_short_title(current_map.id),
                           {0.56f, 0.88f, 0.96f, 1.0f});
            font.draw_text(26.0f, 50.0f, "- SOBREVIVA AS ONDAS INFINITAS DE INIMIGOS",
                           {0.95f, 0.95f, 0.95f, 1.0f});
            font.draw_text(26.0f, 64.0f, "- ABATES DAO XP PARA MELHORIAS [1/2/3]",
                           {1.00f, 0.90f, 0.45f, 1.0f});
            font.draw_text(26.0f, 78.0f, "- ONDA 2+: HELICOPTEROS INIMIGOS COM MISSEIS",
                           {1.00f, 0.62f, 0.48f, 1.0f});
            font.draw_text(26.0f, 92.0f, "- USE [B] BOOST E [F] FLARES PARA DESVIAR",
                           {0.56f, 0.92f, 0.62f, 1.0f});
        } else if (ui.mode == GameMode::TowerDefense) {
            font.draw_text(26.0f, 20.0f,
                           "TOWER DEFENSE (DEFENDA A BASE):", {0.35f, 0.85f, 1.00f, 1.0f});
            font.draw_text(26.0f, 32.0f, map_short_title(current_map.id),
                           {0.56f, 0.88f, 0.96f, 1.0f});
            font.draw_text(26.0f, 50.0f, "- PROTEJA O HELIPONTO CONTRA 5 ONDAS",
                           {0.95f, 0.95f, 0.95f, 1.0f});
            font.draw_text(26.0f, 64.0f, "- APERTE [T] PARA ERGUER/MELHORAR TORRES",
                           {0.45f, 0.92f, 1.00f, 1.0f});
            font.draw_text(26.0f, 78.0f, "- ABATES GERAM SUCATA (+20) E MUNICAO",
                           {1.00f, 0.90f, 0.45f, 1.0f});
            font.draw_text(26.0f, 92.0f, "- ONDA 2+: TANQUES, DRONES E HELICOPTEROS",
                           {1.00f, 0.62f, 0.48f, 1.0f});
        } else {
            font.draw_text(26.0f, 20.0f, "BRIEFING DA MISSAO:", {1.00f, 0.85f, 0.29f, 1.0f});
            font.draw_text(26.0f, 32.0f, map_short_title(current_map.id),
                           {0.56f, 0.88f, 0.96f, 1.0f});

            font.draw_text(26.0f, 48.0f, "OBJETIVOS:", {0.95f, 0.95f, 0.95f, 1.0f});
            const std::size_t max_lines = std::min<std::size_t>(4, mission.objective_count());
            for (std::size_t i = 0; i < max_lines; ++i) {
                const ObjectiveState& obj = mission.objectives()[i];
                char line[64];
                const char* tag = obj.required ? "[OBR]" : "[OPC]";
                if (obj.kind == ObjectiveKind::Destroy) {
                    std::snprintf(line, sizeof(line), "%s DESTRUIR %d TANQUES AA", tag,
                                  obj.target_count);
                } else if (obj.kind == ObjectiveKind::Land) {
                    std::snprintf(line, sizeof(line), "%s POUSAR NO HELIPONTO ALVO", tag);
                } else if (obj.kind == ObjectiveKind::Checkpoints) {
                    std::snprintf(line, sizeof(line), "%s PASSAR %d ANEIS (CORRIDA)", tag,
                                  obj.target_count);
                } else if (obj.kind == ObjectiveKind::Rescue) {
                    std::snprintf(line, sizeof(line), "%s RESGATAR %d SOBREVIVENTES", tag,
                                  obj.target_count);
                } else {
                    std::snprintf(line, sizeof(line), "%s ENTREGAR NO PAD", tag);
                }
                font.draw_text(28.0f, 60.0f + static_cast<float>(i) * 12.0f, line,
                               obj.required ? glm::vec4(1.0f, 0.92f, 0.65f, 1.0f)
                                            : glm::vec4(0.75f, 0.85f, 0.92f, 1.0f));
            }

            char med_line[96];
            std::snprintf(med_line, sizeof(med_line), "OURO:%d  PRATA:%d  BRONZE:%d",
                          current_map.medals.gold, current_map.medals.silver,
                          current_map.medals.bronze);
            font.draw_text(26.0f, 114.0f, med_line, {0.95f, 0.82f, 0.35f, 1.0f});
        }

        const UiRect bback = briefing_back_rect();
        const UiRect bgo = briefing_go_rect();
        draw_btn(bback, ui.ui_mouse_active && bback.contains(ui.ui_mouse_x, ui.ui_mouse_y));
        draw_btn(bgo, true);
        font.draw_text(bback.x + 22.0f, bback.y + 5.0f, "VOLTAR", {0.9f, 0.9f, 0.95f, 1.0f});
        font.draw_text(bgo.x + 18.0f, bgo.y + 5.0f, "DECOLAR!", {0.52f, 1.00f, 0.56f, 1.0f});
    } else if (ui.screen == GameScreen::Paused) {
        if (panel_rect != nullptr) {
            push_9slice(hud_verts_, hud_vert_count_, 76.0f, 24.0f, 168.0f, 126.0f, *panel_rect,
                        hud_atlas_, 6, glm::vec4(1.0f));
        }
        font.draw_text(124.0f, 34.0f, strings::kPausedTitle, {1.00f, 0.85f, 0.29f, 1.0f});
        const char* plabels[4] = {"CONTINUAR", "CONFIGURACOES", "REINICIAR", "SAIR P/ MAPAS"};
        for (int i = 0; i < 4; ++i) {
            const UiRect r = pause_button_rect(i);
            const bool hov = (ui.pause_cursor == i) ||
                             (ui.ui_mouse_active && r.contains(ui.ui_mouse_x, ui.ui_mouse_y));
            draw_btn(r, hov);
            int len = 0;
            while (plabels[i][len] != '\0') {
                ++len;
            }
            const float tx = r.x + (r.w - static_cast<float>(len * 6)) * 0.5f;
            font.draw_text(tx, r.y + 4.0f, plabels[i],
                           hov ? glm::vec4(1.00f, 0.88f, 0.35f, 1.0f)
                               : glm::vec4(0.95f, 0.96f, 0.98f, 1.0f));
        }
    } else if (ui.screen == GameScreen::Settings) {
        if (panel_rect != nullptr) {
            push_9slice(hud_verts_, hud_vert_count_, 38.0f, 18.0f, 244.0f, 144.0f, *panel_rect,
                        hud_atlas_, 6, glm::vec4(1.0f));
        }
        font.draw_text(120.0f, 26.0f, strings::kSettingsTitle, {1.00f, 0.85f, 0.29f, 1.0f});

        const int sfx_pct = static_cast<int>(profile.settings.sfx_volume * 100.0f + 0.5f);
        const int mus_pct = static_cast<int>(profile.settings.music_volume * 100.0f + 0.5f);
        const char* scale_str = "AUTO";
        char scale_buf[32];
        if (profile.settings.render_scale > 0) {
            std::snprintf(scale_buf, sizeof(scale_buf), "%dX", profile.settings.render_scale);
            scale_str = scale_buf;
        }
        const char* touch_str = (profile.settings.touch_mode == 1)
                                    ? "LIGADO"
                                    : ((profile.settings.touch_mode == 2) ? "DESL" : "AUTO");

        char rows[4][64];
        std::snprintf(rows[0], sizeof(rows[0]), "VOLUME SFX:      %3d%%", sfx_pct);
        std::snprintf(rows[1], sizeof(rows[1]), "VOLUME MUSICA:   %3d%%", mus_pct);
        std::snprintf(rows[2], sizeof(rows[2]), "ESCALA VIDEO:    %4s", scale_str);
        std::snprintf(rows[3], sizeof(rows[3]), "CONTROLE TOQUE: %6s", touch_str);

        for (int i = 0; i < 4; ++i) {
            const UiRect r = settings_row_rect(i);
            const bool active = (ui.settings_cursor == i) ||
                                (ui.ui_mouse_active && r.contains(ui.ui_mouse_x, ui.ui_mouse_y));
            draw_btn(r, active);
            font.draw_text(r.x + 8.0f, r.y + 4.0f, rows[i],
                           active ? glm::vec4(1.00f, 0.90f, 0.35f, 1.0f)
                                  : glm::vec4(0.92f, 0.94f, 0.96f, 1.0f));
        }

        const UiRect bback = settings_back_rect();
        const bool back_hov = (ui.settings_cursor == 4) ||
                              (ui.ui_mouse_active && bback.contains(ui.ui_mouse_x, ui.ui_mouse_y));
        draw_btn(bback, back_hov);
        font.draw_text(bback.x + 30.0f, bback.y + 4.0f, "VOLTAR",
                       back_hov ? glm::vec4(1.00f, 0.88f, 0.35f, 1.0f)
                                : glm::vec4(0.95f, 0.96f, 0.98f, 1.0f));
        font.draw_text(52.0f, 166.0f, "ESQ/DIR OU CLIQUE PARA AJUSTAR",
                       {0.72f, 0.78f, 0.88f, 1.0f});
    } else if (ui.screen == GameScreen::Result) {
        if (panel_rect != nullptr) {
            push_9slice(hud_verts_, hud_vert_count_, 14.0f, 14.0f, 292.0f, 154.0f, *panel_rect,
                        hud_atlas_, 6, glm::vec4(1.0f));
        }

        if (ui.mode == GameMode::Survivor) {
            font.draw_text(82.0f, 24.0f, strings::kResultSurvivorEnd, {1.00f, 0.62f, 0.35f, 1.0f});
            const int tot_s = static_cast<int>(ui.survivor_elapsed_s);
            char l1[64];
            char l2[64];
            char l3[64];
            char l4[64];
            std::snprintf(l1, sizeof(l1), "ONDA ALCANCADA: %d  (NIVEL %d)", ui.survivor_wave,
                          ui.survivor_level);
            std::snprintf(l2, sizeof(l2), "INIMIGOS ABATIDOS: %d", ui.survivor_kills);
            std::snprintf(l3, sizeof(l3), "TEMPO SOBREVIVIDO: %02d:%02d", tot_s / 60, tot_s % 60);
            std::snprintf(l4, sizeof(l4), "CREDITOS GANHOS: +%d", ui.last_credits_earned);
            font.draw_text(28.0f, 48.0f, l1, {1.00f, 0.88f, 0.32f, 1.0f});
            font.draw_text(28.0f, 62.0f, l2, {0.95f, 0.95f, 0.95f, 1.0f});
            font.draw_text(28.0f, 76.0f, l3, {0.65f, 0.82f, 0.95f, 1.0f});
            font.draw_text(28.0f, 90.0f, l4, {0.52f, 0.96f, 0.56f, 1.0f});
        } else if (ui.mode == GameMode::TowerDefense) {
            const bool td_won = ui.td_victory;
            const char* td_title = td_won ? strings::kResultTdVictory
                                          : (ui.td_base_hp <= 0.0f ? strings::kResultTdDefeat
                                                                   : "HELICOPTERO ABATIDO!");
            font.draw_text(90.0f, 24.0f, td_title,
                           td_won ? glm::vec4(0.45f, 1.00f, 0.52f, 1.0f)
                                  : glm::vec4(1.00f, 0.35f, 0.30f, 1.0f));
            char l1[64];
            char l2[64];
            char l3[64];
            char l4[64];
            std::snprintf(l1, sizeof(l1), "ONDA FINAL: %d / 5", ui.td_wave);
            std::snprintf(l2, sizeof(l2), "VIDA DA BASE: %d / 500",
                          static_cast<int>(ui.td_base_hp + 0.5f));
            std::snprintf(l3, sizeof(l3), "ATACANTES ABATIDOS: %d", ui.td_kills);
            std::snprintf(l4, sizeof(l4), "CREDITOS GANHOS: +%d", ui.last_credits_earned);
            font.draw_text(28.0f, 48.0f, l1, {1.00f, 0.88f, 0.32f, 1.0f});
            font.draw_text(28.0f, 62.0f, l2, {0.45f, 0.90f, 1.00f, 1.0f});
            font.draw_text(28.0f, 76.0f, l3, {0.95f, 0.95f, 0.95f, 1.0f});
            font.draw_text(28.0f, 90.0f, l4, {0.52f, 0.96f, 0.56f, 1.0f});
        } else {
            const bool won = (mission.outcome() == MissionOutcome::Victory);
            font.draw_text(88.0f, 24.0f, won ? strings::kResultVictory : strings::kResultDefeat,
                           won ? glm::vec4(0.45f, 1.00f, 0.52f, 1.0f)
                               : glm::vec4(1.00f, 0.35f, 0.30f, 1.0f));

            const MedalRank medal = won ? mission.medal() : MedalRank::None;
            if (const char* mname = medal_sprite_name(medal)) {
                if (const AtlasRect* mr = hud_atlas_.find_rect(mname)) {
                    push_quad(hud_verts_, hud_vert_count_, 256.0f, 22.0f,
                              static_cast<float>(mr->w) * 1.5f, static_cast<float>(mr->h) * 1.5f,
                              hud_atlas_.uv_rect(*mr), glm::vec4(1.0f));
                }
            }

            char l1[64];
            char l2[64];
            char l3[64];
            char l4[64];
            std::snprintf(l1, sizeof(l1), "PONTUACAO TOTAL: %d", mission.total_score());
            std::snprintf(l2, sizeof(l2), "MEDALHA: %s", medal_label(medal));
            std::snprintf(l3, sizeof(l3), "CREDITOS GANHOS: +%d", ui.last_credits_earned);
            std::snprintf(l4, sizeof(l4), "ANEIS:%d/%d  RESGATES:%d/%d",
                          mission.checkpoints_passed(),
                          static_cast<int>(mission.checkpoint_count()), mission.survivors_rescued(),
                          static_cast<int>(mission.survivor_count()));

            font.draw_text(28.0f, 48.0f, l1, {1.00f, 0.88f, 0.32f, 1.0f});
            font.draw_text(28.0f, 62.0f, l2, {0.95f, 0.95f, 0.95f, 1.0f});
            font.draw_text(28.0f, 76.0f, l3, {0.52f, 0.96f, 0.56f, 1.0f});
            font.draw_text(28.0f, 90.0f, l4, {0.65f, 0.82f, 0.95f, 1.0f});

            if (ui.unlocked_skin_index >= 0) {
                char sk_buf[48];
                std::snprintf(sk_buf, sizeof(sk_buf), "NOVA SKIN: %s!",
                              skin_label(ui.unlocked_skin_index));
                font.draw_text(28.0f, 110.0f, sk_buf, {1.00f, 0.85f, 0.25f, 1.0f});
            }
        }

        const char* rlabels[3] = {"REPETIR", "OFICINA", "MENU"};
        for (int i = 0; i < 3; ++i) {
            const UiRect r = result_button_rect(i);
            const bool active = (ui.result_cursor == i) ||
                                (ui.ui_mouse_active && r.contains(ui.ui_mouse_x, ui.ui_mouse_y));
            draw_btn(r, active);
            int len = 0;
            while (rlabels[i][len] != '\0') {
                ++len;
            }
            const float tx = r.x + (r.w - static_cast<float>(len * 6)) * 0.5f;
            font.draw_text(tx, r.y + 5.0f, rlabels[i],
                           active ? glm::vec4(1.0f, 0.9f, 0.35f, 1.0f)
                                  : glm::vec4(0.92f, 0.94f, 0.96f, 1.0f));
        }
    }

    auto draw_quad_batch = [&](const Texture2D& tex, const std::vector<UiVertex>& verts,
                               std::size_t vcount) {
        if (vcount == 0 || !tex.valid()) {
            return;
        }
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        ui_shader.bind();
        ui_shader.set_vec2("u_screen_size",
                           glm::vec2(static_cast<float>(screen_w), static_cast<float>(screen_h)));
        ui_shader.set_int("u_use_texture", 1);
        tex.bind(GL_TEXTURE0);
        ui_shader.set_int("u_tex", 0);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(vcount * sizeof(UiVertex)),
                        verts.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vcount));
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        ++out_draw_calls;
    };

    // 2. Render UI panels, buttons, medals, logo, and skin thumbnails underneath text
    draw_quad_batch(hud_tex_, hud_verts_, hud_vert_count_);
    draw_quad_batch(logo_tex_, logo_verts_, logo_vert_count_);
    draw_quad_batch(skins_tex_, skin_verts_, skin_vert_count_);

    // 3. Render crisp bitmap font labels on top of all UI panels
    font.flush(ui_shader, screen_w, screen_h, out_draw_calls);
}

} // namespace h3d
