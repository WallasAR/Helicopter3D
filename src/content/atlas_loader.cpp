#include "content/atlas_loader.hpp"

#include "content/asset_path.hpp"

#include <nlohmann/json.hpp>

namespace h3d {

namespace {

Result<AtlasRect> parse_rect(const nlohmann::json& obj, const std::string& ctx) {
    if (!obj.is_object() || !obj.contains("x") || !obj.contains("y") || !obj.contains("w") ||
        !obj.contains("h")) {
        return Result<AtlasRect>::err(ctx + ": rect must contain x, y, w, h");
    }
    AtlasRect r;
    r.x = obj["x"].get<int>();
    r.y = obj["y"].get<int>();
    r.w = obj["w"].get<int>();
    r.h = obj["h"].get<int>();
    if (r.w <= 0 || r.h <= 0) {
        return Result<AtlasRect>::err(ctx + ": rect w and h must be > 0");
    }
    return Result<AtlasRect>::ok(r);
}

} // namespace

Result<SpriteAtlas> SpriteAtlas::from_json_file(const std::string& json_path) {
    auto text_res = read_text_file(json_path);
    if (text_res.is_err()) {
        return Result<SpriteAtlas>::err(text_res.error().message);
    }

    const nlohmann::json root = nlohmann::json::parse(text_res.value(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return Result<SpriteAtlas>::err("atlas: invalid JSON in " + json_path);
    }

    if (!root.contains("size") || !root["size"].is_array() || root["size"].size() != 2) {
        return Result<SpriteAtlas>::err("atlas.size: expected [w, h] in " + json_path);
    }

    SpriteAtlas atlas;
    atlas.width_ = root["size"][0].get<int>();
    atlas.height_ = root["size"][1].get<int>();
    if (atlas.width_ <= 0 || atlas.height_ <= 0) {
        return Result<SpriteAtlas>::err("atlas.size: dimensions must be > 0 in " + json_path);
    }

    const char* dict_key = root.contains("tiles") ? "tiles" : "sprites";
    if (!root.contains(dict_key) || !root[dict_key].is_object()) {
        return Result<SpriteAtlas>::err("atlas: missing 'tiles' or 'sprites' object in " +
                                        json_path);
    }

    for (auto it = root[dict_key].begin(); it != root[dict_key].end(); ++it) {
        auto r = parse_rect(it.value(), json_path + ":" + it.key());
        if (r.is_err()) {
            return Result<SpriteAtlas>::err(r.error().message);
        }
        atlas.rects_.emplace(it.key(), r.value());
    }

    if (root.contains("animations") && root["animations"].is_object()) {
        for (auto it = root["animations"].begin(); it != root["animations"].end(); ++it) {
            const nlohmann::json& anim_obj = it.value();
            if (!anim_obj.is_object() || !anim_obj.contains("frames") ||
                !anim_obj["frames"].is_array()) {
                return Result<SpriteAtlas>::err(json_path + ": invalid animation " + it.key());
            }
            SpriteAnim anim;
            anim.fps = anim_obj.value("fps", 12.0f);
            for (const auto& frame_json : anim_obj["frames"]) {
                auto fr = parse_rect(frame_json, json_path + ":anim:" + it.key());
                if (fr.is_err()) {
                    return Result<SpriteAtlas>::err(fr.error().message);
                }
                anim.frames.push_back(fr.value());
            }
            atlas.anims_.emplace(it.key(), std::move(anim));
        }
    }

    return Result<SpriteAtlas>::ok(std::move(atlas));
}

const AtlasRect* SpriteAtlas::find_rect(const std::string& name) const {
    auto it = rects_.find(name);
    return (it != rects_.end()) ? &it->second : nullptr;
}

const SpriteAnim* SpriteAtlas::find_anim(const std::string& name) const {
    auto it = anims_.find(name);
    return (it != anims_.end()) ? &it->second : nullptr;
}

glm::vec4 SpriteAtlas::uv_rect(const AtlasRect& rect, float inset_texels) const {
    const float inv_w = 1.0f / static_cast<float>(width_);
    const float inv_h = 1.0f / static_cast<float>(height_);
    const float u0 = (static_cast<float>(rect.x) + inset_texels) * inv_w;
    const float v0 = (static_cast<float>(rect.y) + inset_texels) * inv_h;
    const float u1 = (static_cast<float>(rect.x + rect.w) - inset_texels) * inv_w;
    const float v1 = (static_cast<float>(rect.y + rect.h) - inset_texels) * inv_h;
    return {u0, v0, u1, v1};
}

glm::vec4 SpriteAtlas::uv_rect_named(const std::string& name, float inset_texels) const {
    const AtlasRect* r = find_rect(name);
    if (r == nullptr) {
        return {0.0f, 0.0f, 1.0f, 1.0f};
    }
    return uv_rect(*r, inset_texels);
}

} // namespace h3d
