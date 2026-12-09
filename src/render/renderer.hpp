#pragma once

#include "content/map_loader.hpp"
#include "core/math/types.hpp"
#include "core/result.hpp"
#include "render/camera.hpp"
#include "render/combat_renderer.hpp"
#include "render/fbo.hpp"
#include "render/gl_api.hpp"
#include "render/heli_model.hpp"
#include "render/hud_overlay.hpp"
#include "render/menu_renderer.hpp"
#include "render/mission_renderer.hpp"
#include "render/shader.hpp"
#include "render/sky.hpp"
#include "render/sprites.hpp"
#include "render/terrain.hpp"
#include "render/text.hpp"
#include "render/world_props.hpp"

namespace h3d {

/// Phase 3 offscreen 320x180 pixel-art renderer with chunked terrain, sky, props, and helicopter.
class Renderer {
  public:
    Renderer() = default;
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    Result<void> init();
    Result<void> set_map(const MapData& map);
    Result<void> set_heli_skin(const std::string& skin_name);
    void set_map_catalog(std::vector<MapCatalogEntry> catalog);
    void shutdown();

    void render(const FrameSnapshot& snapshot, int drawable_width, int drawable_height);
    int last_draw_calls() const {
        return last_draw_calls_;
    }

  private:
    ShaderProgram cel_shader_;
    ShaderProgram sprite_shader_;
    ShaderProgram sky_shader_;
    ShaderProgram blit_shader_;
    ShaderProgram ui_shader_;

    Framebuffer offscreen_fbo_;
    BitmapFont debug_font_;
    SpriteBatch sprite_batch_;
    HeliModel heli_model_;
    CombatRenderer combat_renderer_;
    MissionRenderer mission_renderer_;
    MenuRenderer menu_renderer_;
    HudOverlay hud_overlay_;
    TerrainRenderer terrain_renderer_;
    SkyRenderer sky_renderer_;
    PropRenderer prop_renderer_;
    Camera camera_;

    std::vector<MapCatalogEntry> map_catalog_;

    GLuint blit_vao_ = 0;
    GLuint blit_vbo_ = 0;

    int last_draw_calls_ = 0;
    bool initialized_ = false;
};

} // namespace h3d
