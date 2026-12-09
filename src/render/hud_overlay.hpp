#pragma once

#include "content/atlas_loader.hpp"
#include "content/map_loader.hpp"
#include "core/combat/combat.hpp"
#include "core/math/types.hpp"
#include "core/mission/mission.hpp"
#include "core/result.hpp"
#include "render/gl_api.hpp"
#include "render/shader.hpp"
#include "render/text.hpp"
#include "render/texture.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <string>
#include <vector>

namespace h3d {

/// Zero-allocation 2D HUD overlay: crosshair, lock-on, damage vignette, gauges, compass, radar,
/// objective arrow, and virtual touch controls.
class HudOverlay {
  public:
    static constexpr std::size_t kMaxQuads = 192;

    HudOverlay() = default;
    ~HudOverlay();

    HudOverlay(const HudOverlay&) = delete;
    HudOverlay& operator=(const HudOverlay&) = delete;

    Result<void> init(const std::string& hud_png_path, const std::string& hud_json_path,
                      const std::string& vignette_png_path, const std::string& compass_png_path,
                      const std::string& touch_png_path, const std::string& touch_json_path);
    void shutdown();

    void draw(const ShaderProgram& ui_shader, const FrameSnapshot& snapshot,
              const glm::mat4& view_proj, int screen_w, int screen_h, int& out_draw_calls);

  private:
    void push_quad(std::vector<UiVertex>& dst, std::size_t& count, float x, float y, float w,
                   float h, glm::vec4 uv_rect, glm::vec4 color);
    void push_rotated_quad(std::vector<UiVertex>& dst, std::size_t& count, float cx, float cy,
                           float w, float h, float angle_rad, glm::vec4 uv_rect, glm::vec4 color);

    Texture2D hud_tex_;
    Texture2D vignette_tex_;
    Texture2D compass_tex_;
    Texture2D touch_tex_;
    SpriteAtlas hud_atlas_;
    SpriteAtlas touch_atlas_;

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    std::vector<UiVertex> hud_verts_;
    std::size_t hud_vert_count_ = 0;
    std::vector<UiVertex> vig_verts_;
    std::size_t vig_vert_count_ = 0;
    std::vector<UiVertex> compass_verts_;
    std::size_t compass_vert_count_ = 0;
    std::vector<UiVertex> touch_verts_;
    std::size_t touch_vert_count_ = 0;
    bool initialized_ = false;
};

} // namespace h3d
