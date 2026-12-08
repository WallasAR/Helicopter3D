#pragma once

#include "core/result.hpp"

#include <glm/vec4.hpp>
#include <string>
#include <unordered_map>
#include <vector>

namespace h3d {

struct AtlasRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

struct SpriteAnim {
    float fps = 12.0f;
    std::vector<AtlasRect> frames;
};

/// Metadata loader for texture atlases (`tiles`) and sprite sheets (`sprites` + `animations`).
class SpriteAtlas {
  public:
    static Result<SpriteAtlas> from_json_file(const std::string& json_path);

    int width() const {
        return width_;
    }
    int height() const {
        return height_;
    }

    const AtlasRect* find_rect(const std::string& name) const;
    const SpriteAnim* find_anim(const std::string& name) const;

    /// Returns normalized UV rect (u0, v0, u1, v1) with optional 0.5-texel inset for GL_NEAREST.
    glm::vec4 uv_rect(const AtlasRect& rect, float inset_texels = 0.5f) const;
    glm::vec4 uv_rect_named(const std::string& name, float inset_texels = 0.5f) const;

  private:
    int width_ = 1;
    int height_ = 1;
    std::unordered_map<std::string, AtlasRect> rects_;
    std::unordered_map<std::string, SpriteAnim> anims_;
};

} // namespace h3d
