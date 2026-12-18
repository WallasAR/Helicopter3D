#pragma once

#include "content/atlas_loader.hpp"
#include "content/map_loader.hpp"
#include "core/math/types.hpp"
#include "core/meta/profile.hpp"
#include "core/mission/mission.hpp"
#include "core/result.hpp"
#include "render/gl_api.hpp"
#include "render/shader.hpp"
#include "render/text.hpp"
#include "render/texture.hpp"

#include <glm/vec4.hpp>
#include <string>
#include <vector>

namespace h3d {

struct UiRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
};

struct MapCatalogEntry {
    std::string id;
    std::string name;
    int bronze = 1200;
    int silver = 2500;
    int gold = 4000;
};

/// Zero-allocation 320x180 pixel-crisp Menu, MapSelect+Workshop, Briefing, and Result renderer.
class MenuRenderer {
  public:
    static constexpr std::size_t kMaxQuads = 256;

    MenuRenderer() = default;
    ~MenuRenderer();

    MenuRenderer(const MenuRenderer&) = delete;
    MenuRenderer& operator=(const MenuRenderer&) = delete;

    Result<void> init(const std::string& hud_png, const std::string& hud_json,
                      const std::string& logo_png, const std::string& skins_png,
                      const std::string& skins_json);
    void shutdown();

    void draw(const ShaderProgram& ui_shader, BitmapFont& font, const MenuUiSnapshot& ui,
              const PlayerProfile& profile, const std::vector<MapCatalogEntry>& catalog,
              const MapData& current_map, const MissionSystem& mission, int screen_w, int screen_h,
              int& out_draw_calls);

    // Shared UI hitboxes at 320x180 for exact mouse & render parity
    static UiRect main_menu_button(int idx);
    static UiRect map_card_rect(int idx);
    static UiRect upgrade_row_rect(int idx);
    static UiRect skin_prev_rect();
    static UiRect skin_next_rect();
    static UiRect footer_back_rect();
    static UiRect footer_go_rect();
    static UiRect briefing_back_rect();
    static UiRect briefing_go_rect();
    static UiRect pause_button_rect(int idx);
    static UiRect settings_row_rect(int idx);
    static UiRect settings_back_rect();
    static UiRect result_button_rect(int idx);
    static UiRect survivor_draft_card_rect(int idx);

  private:
    void push_quad(std::vector<UiVertex>& dst, std::size_t& count, float x, float y, float w,
                   float h, glm::vec4 uv_rect, glm::vec4 color);
    void push_9slice(std::vector<UiVertex>& dst, std::size_t& count, float x, float y, float w,
                     float h, const AtlasRect& rect, const SpriteAtlas& atlas, int slice_px,
                     glm::vec4 color);

    Texture2D hud_tex_;
    SpriteAtlas hud_atlas_;
    Texture2D logo_tex_;
    Texture2D skins_tex_;
    SpriteAtlas skins_atlas_;

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    std::vector<UiVertex> hud_verts_;
    std::size_t hud_vert_count_ = 0;
    std::vector<UiVertex> logo_verts_;
    std::size_t logo_vert_count_ = 0;
    std::vector<UiVertex> skin_verts_;
    std::size_t skin_vert_count_ = 0;
    bool initialized_ = false;
};

} // namespace h3d
