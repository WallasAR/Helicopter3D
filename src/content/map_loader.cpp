#include "content/map_loader.hpp"

#include "content/asset_path.hpp"

#include <nlohmann/json.hpp>
#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

namespace h3d {

namespace {

bool parse_hex_rgb(const std::string& hex, glm::vec3& out) {
    if (hex.size() != 7 || hex[0] != '#') {
        return false;
    }
    auto hex_val = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return 10 + (c - 'a');
        }
        if (c >= 'A' && c <= 'F') {
            return 10 + (c - 'A');
        }
        return -1;
    };
    int vals[6];
    for (int i = 0; i < 6; ++i) {
        vals[i] = hex_val(hex[static_cast<std::size_t>(i + 1)]);
        if (vals[i] < 0) {
            return false;
        }
    }
    out.r = static_cast<float>((vals[0] << 4) | vals[1]) / 255.0f;
    out.g = static_cast<float>((vals[2] << 4) | vals[3]) / 255.0f;
    out.b = static_cast<float>((vals[4] << 4) | vals[5]) / 255.0f;
    return true;
}

bool read_vec2(const nlohmann::json& arr, glm::vec2& out) {
    if (!arr.is_array() || arr.size() != 2 || !arr[0].is_number() || !arr[1].is_number()) {
        return false;
    }
    out = {arr[0].get<float>(), arr[1].get<float>()};
    return true;
}

bool read_vec3(const nlohmann::json& arr, glm::vec3& out) {
    if (!arr.is_array() || arr.size() != 3 || !arr[0].is_number() || !arr[1].is_number() ||
        !arr[2].is_number()) {
        return false;
    }
    out = {arr[0].get<float>(), arr[1].get<float>(), arr[2].get<float>()};
    return true;
}

struct GrayImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

Result<GrayImage> load_grayscale_8bit(const std::string& path, const char* field) {
    int w = 0;
    int h = 0;
    int comp = 0;
    if (stbi_info(path.c_str(), &w, &h, &comp) == 0) {
        return Result<GrayImage>::err(std::string(field) + ": cannot open image (" + path + ")");
    }
    if (comp != 1) {
        return Result<GrayImage>::err(std::string(field) + ": must be 8-bit grayscale (mode L)");
    }
    int actual_comp = 0;
    unsigned char* raw = stbi_load(path.c_str(), &w, &h, &actual_comp, 1);
    if (raw == nullptr) {
        return Result<GrayImage>::err(std::string(field) + ": failed to decode PNG (" + path + ")");
    }
    GrayImage img;
    img.width = w;
    img.height = h;
    img.pixels.assign(raw, raw + static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    stbi_image_free(raw);
    return Result<GrayImage>::ok(std::move(img));
}

Result<nlohmann::json> load_json_file(const std::string& path, const char* ctx) {
    auto txt = read_text_file(path);
    if (txt.is_err()) {
        return Result<nlohmann::json>::err(std::string(ctx) + ": " + txt.error().message);
    }
    nlohmann::json doc = nlohmann::json::parse(txt.value(), nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return Result<nlohmann::json>::err(std::string(ctx) + ": invalid JSON in " + path);
    }
    return Result<nlohmann::json>::ok(std::move(doc));
}

std::string join_path(const std::string& dir, const std::string& rel) {
    if (dir.empty()) {
        return rel;
    }
    if (dir.back() == '/' || dir.back() == '\\') {
        return dir + rel;
    }
    return dir + "/" + rel;
}

void prop_collider_dimensions(const std::string& type, float& out_radius, float& out_height) {
    if (type == "pine" || type == "round_tree" || type == "palm") {
        out_radius = 1.1f;
        out_height = 5.5f;
    } else if (type == "tower") {
        out_radius = 1.4f;
        out_height = 8.0f;
    } else if (type == "house") {
        out_radius = 2.6f;
        out_height = 4.2f;
    } else if (type == "rock") {
        out_radius = 1.2f;
        out_height = 1.6f;
    } else if (type == "cactus") {
        out_radius = 0.7f;
        out_height = 3.2f;
    } else if (type == "crate" || type == "barrel") {
        out_radius = 0.8f;
        out_height = 1.4f;
    } else {
        // bush or small prop: no tall collision obstacle
        out_radius = 0.0f;
        out_height = 0.0f;
    }
}

} // namespace

Result<MapData> load_map_from_dir(const std::string& map_dir, const std::string& assets_dir) {
    auto mj_res = load_json_file(join_path(map_dir, "map.json"), "map.json");
    if (mj_res.is_err()) {
        return Result<MapData>::err(mj_res.error().message);
    }
    const nlohmann::json& m = mj_res.value();

    static constexpr const char* kRequired[] = {
        "schema_version", "id",        "name",      "size_m",  "cell_m",     "height_scale",
        "water_level_m",  "heightmap", "materials", "sky",     "fog",        "light",
        "spawn",          "helipads",  "props",     "enemies", "objectives", "medals"};
    for (const char* req : kRequired) {
        if (!m.contains(req)) {
            return Result<MapData>::err(std::string(req) + ": required field missing");
        }
    }

    if (!m["schema_version"].is_number_integer() || m["schema_version"].get<int>() != 1) {
        return Result<MapData>::err("schema_version: unsupported version");
    }

    MapData out;
    out.id = m["id"].get<std::string>();
    out.name = m["name"].get<std::string>();
    out.terrain_atlas = m.value("terrain_atlas", std::string("textures/world_atlas.json"));

    if (!m["sky"].is_array() || m["sky"].size() != 2 || !m["sky"][0].is_string() ||
        !m["sky"][1].is_string()) {
        return Result<MapData>::err("sky: expected [zenith_hex, horizon_hex]");
    }
    if (!parse_hex_rgb(m["sky"][0].get<std::string>(), out.sky_zenith)) {
        return Result<MapData>::err("sky[0]: invalid color");
    }
    if (!parse_hex_rgb(m["sky"][1].get<std::string>(), out.sky_horizon)) {
        return Result<MapData>::err("sky[1]: invalid color");
    }

    const nlohmann::json& fog = m["fog"];
    if (!fog.is_object() || !fog.contains("color") || !fog["color"].is_string() ||
        !parse_hex_rgb(fog["color"].get<std::string>(), out.fog_color)) {
        return Result<MapData>::err("fog.color: invalid color");
    }
    out.fog_near = fog.value("near", 0.0f);
    out.fog_far = fog.value("far", 0.0f);
    if (!(out.fog_near < out.fog_far)) {
        return Result<MapData>::err("fog: near must be < far");
    }

    const nlohmann::json& light = m["light"];
    if (!light.is_object() || !light.contains("dir") || !read_vec3(light["dir"], out.light_dir)) {
        return Result<MapData>::err("light.dir: expected [x, y, z]");
    }
    if (!light.contains("color") || !light["color"].is_string() ||
        !parse_hex_rgb(light["color"].get<std::string>(), out.light_color)) {
        return Result<MapData>::err("light.color: invalid color");
    }
    if (!light.contains("ambient") || !light["ambient"].is_string() ||
        !parse_hex_rgb(light["ambient"].get<std::string>(), out.light_ambient)) {
        return Result<MapData>::err("light.ambient: invalid color");
    }

    if (m.contains("sun") && m["sun"].is_object()) {
        out.sun_sprite = m["sun"].value("sprite", std::string("sun"));
        if (m["sun"].contains("dir")) {
            read_vec3(m["sun"]["dir"], out.sun_dir);
        } else {
            out.sun_dir = out.light_dir;
        }
    } else {
        out.sun_dir = out.light_dir;
    }

    if (m.contains("clouds") && m["clouds"].is_object()) {
        const auto& cl = m["clouds"];
        out.cloud_count = cl.value("count", 0);
        out.cloud_altitude_m = cl.value("altitude_m", 90.0f);
        if (cl.contains("types") && cl["types"].is_array()) {
            for (const auto& t : cl["types"]) {
                if (t.is_string()) {
                    out.cloud_types.push_back(t.get<std::string>());
                }
            }
        }
        if (cl.contains("wind")) {
            read_vec2(cl["wind"], out.cloud_wind);
        }
    }

    if (m.contains("bounds") && m["bounds"].is_object()) {
        out.soft_margin_m = m["bounds"].value("soft_margin_m", 14.0f);
        out.max_altitude_m = m["bounds"].value("max_altitude_m", 60.0f);
    }
    out.time_limit_s = m.value("time_limit_s", 600);

    // Load heightmap and materials PNGs
    const std::string hm_file = m["heightmap"].get<std::string>();
    const std::string mat_file = m["materials"].get<std::string>();
    auto hm_res = load_grayscale_8bit(join_path(map_dir, hm_file), "heightmap");
    if (hm_res.is_err()) {
        return Result<MapData>::err(hm_res.error().message);
    }
    auto mat_res = load_grayscale_8bit(join_path(map_dir, mat_file), "materials");
    if (mat_res.is_err()) {
        return Result<MapData>::err(mat_res.error().message);
    }
    const GrayImage& H = hm_res.value();
    const GrayImage& T = mat_res.value();
    if (H.width != T.width || H.height != T.height) {
        return Result<MapData>::err("materials: size differs from heightmap");
    }
    if (H.width > 256 || H.height > 256) {
        return Result<MapData>::err("heightmap: dimensions exceed 256x256 budget");
    }

    const float cell_m = m["cell_m"].get<float>();
    const float height_scale = m["height_scale"].get<float>();
    const float water_level_m = m["water_level_m"].get<float>();
    glm::vec2 size_m{};
    if (!read_vec2(m["size_m"], size_m) || cell_m <= 0.0f || height_scale <= 0.0f) {
        return Result<MapData>::err("size_m: invalid map dimensions or scale");
    }
    const float expected_w = static_cast<float>(H.width) * cell_m;
    const float expected_d = static_cast<float>(H.height) * cell_m;
    if (std::abs(size_m.x - expected_w) > 1e-3f || std::abs(size_m.y - expected_d) > 1e-3f) {
        return Result<MapData>::err("size_m: does not match heightmap * cell_m");
    }

    // Verify material IDs against world_atlas.json
    auto watlas_res = load_json_file(join_path(assets_dir, out.terrain_atlas), "terrain_atlas");
    if (watlas_res.is_err()) {
        return Result<MapData>::err(watlas_res.error().message);
    }
    std::unordered_set<std::uint8_t> valid_mats;
    if (watlas_res.value().contains("terrain_materials") &&
        watlas_res.value()["terrain_materials"].is_object()) {
        for (auto it = watlas_res.value()["terrain_materials"].begin();
             it != watlas_res.value()["terrain_materials"].end(); ++it) {
            valid_mats.insert(static_cast<std::uint8_t>(std::stoi(it.key())));
        }
    }
    for (const std::uint8_t m_id : T.pixels) {
        if (valid_mats.find(m_id) == valid_mats.end()) {
            return Result<MapData>::err("materials: unknown material id " + std::to_string(m_id) +
                                        " in tiles.png");
        }
    }

    std::vector<float> heights_m(H.pixels.size());
    for (std::size_t i = 0; i < H.pixels.size(); ++i) {
        heights_m[i] = static_cast<float>(H.pixels[i]) / 255.0f * height_scale;
    }
    out.terrain.init(H.width, H.height, cell_m, height_scale, water_level_m, std::move(heights_m),
                     T.pixels);

    auto chk_pos = [&](const std::string& path, glm::vec2 p, bool need_land) -> Result<void> {
        if (p.x < 0.0f || p.x > expected_w || p.y < 0.0f || p.y > expected_d) {
            return Result<void>::err(path + ": position outside map bounds");
        }
        if (need_land && out.terrain.height_at(p.x, p.y, false) <= water_level_m + 0.3f) {
            return Result<void>::err(path + ": position is in water");
        }
        return Result<void>::ok();
    };

    // Helipads
    if (!m["helipads"].is_array() || m["helipads"].empty()) {
        return Result<MapData>::err("helipads: at least one helipad is required");
    }
    std::unordered_set<std::string> pad_ids;
    for (std::size_t i = 0; i < m["helipads"].size(); ++i) {
        const auto& hp_j = m["helipads"][i];
        const std::string pa = "helipads[" + std::to_string(i) + "]";
        if (!hp_j.is_object() || !hp_j.contains("id") || !hp_j.contains("pos") ||
            !hp_j.contains("radius_m")) {
            return Result<MapData>::err(pa + ": missing id, pos, or radius_m");
        }
        HelipadDef hp;
        hp.id = hp_j["id"].get<std::string>();
        if (!pad_ids.insert(hp.id).second) {
            return Result<MapData>::err(pa + ".id: duplicate id '" + hp.id + "'");
        }
        if (!read_vec2(hp_j["pos"], hp.pos)) {
            return Result<MapData>::err(pa + ".pos: must be [x, z]");
        }
        auto pos_ok = chk_pos(pa + ".pos", hp.pos, true);
        if (pos_ok.is_err()) {
            return Result<MapData>::err(pos_ok.error().message);
        }
        hp.radius_m = hp_j["radius_m"].get<float>();
        hp.refuel = hp_j.value("refuel", true);
        hp.rearm = hp_j.value("rearm", true);
        hp.repair = hp_j.value("repair", true);

        float min_h = out.terrain.height_at(hp.pos.x, hp.pos.y, false);
        float max_h = min_h;
        for (int k = 0; k < 16; ++k) {
            const float a = static_cast<float>(k) * (6.2831853f / 16.0f);
            const float gh = out.terrain.height_at(hp.pos.x + hp.radius_m * std::cos(a),
                                                   hp.pos.y + hp.radius_m * std::sin(a), false);
            min_h = std::min(min_h, gh);
            max_h = std::max(max_h, gh);
        }
        if (max_h - min_h > 0.8f) {
            return Result<MapData>::err(pa + ": terrain not flat within radius_m (> 0.8 m)");
        }
        out.helipads.push_back(std::move(hp));
    }

    // Spawn
    const auto& sp = m["spawn"];
    if (!sp.is_object() || !sp.contains("pos") || !read_vec2(sp["pos"], out.spawn_pos)) {
        return Result<MapData>::err("spawn.pos: must be [x, z]");
    }
    out.spawn_yaw_deg = sp.value("yaw", 0.0f);
    out.spawn_pad = sp.value("pad", std::string(""));
    if (pad_ids.find(out.spawn_pad) == pad_ids.end()) {
        return Result<MapData>::err("spawn.pad: unknown helipad '" + out.spawn_pad + "'");
    }

    // Props
    auto props_meta = load_json_file(join_path(assets_dir, "sprites/props.json"), "props.json");
    if (props_meta.is_err()) {
        return Result<MapData>::err(props_meta.error().message);
    }
    std::unordered_set<std::string> known_props;
    if (props_meta.value().contains("sprites") && props_meta.value()["sprites"].is_object()) {
        for (auto it = props_meta.value()["sprites"].begin();
             it != props_meta.value()["sprites"].end(); ++it) {
            known_props.insert(it.key());
        }
    }
    if (!m["props"].is_array()) {
        return Result<MapData>::err("props: must be an array");
    }
    out.props.reserve(m["props"].size());
    for (std::size_t i = 0; i < m["props"].size(); ++i) {
        const auto& pj = m["props"][i];
        const std::string pa = "props[" + std::to_string(i) + "]";
        if (!pj.is_object() || !pj.contains("type") || !pj.contains("pos")) {
            return Result<MapData>::err(pa + ": missing type or pos");
        }
        PropDef p;
        p.type = pj["type"].get<std::string>();
        if (known_props.find(p.type) == known_props.end()) {
            return Result<MapData>::err(pa + ".type: unknown prop type '" + p.type + "'");
        }
        if (!read_vec2(pj["pos"], p.pos)) {
            return Result<MapData>::err(pa + ".pos: must be [x, z]");
        }
        auto pos_ok = chk_pos(pa + ".pos", p.pos, true);
        if (pos_ok.is_err()) {
            return Result<MapData>::err(pos_ok.error().message);
        }
        p.yaw_deg = pj.value("yaw", 0.0f);

        float col_r = 0.0f;
        float col_h = 0.0f;
        prop_collider_dimensions(p.type, col_r, col_h);
        if (col_r > 0.0f) {
            const float gy = out.terrain.height_at(p.pos.x, p.pos.y, true);
            out.prop_colliders.push_back({{p.pos.x, gy, p.pos.y}, col_r, col_h});
        }
        out.props.push_back(std::move(p));
    }

    // Enemies
    auto enemies_meta = load_json_file(join_path(assets_dir, "data/enemies.json"), "enemies.json");
    if (enemies_meta.is_err()) {
        return Result<MapData>::err(enemies_meta.error().message);
    }
    std::unordered_map<std::string, bool> enemy_flying;
    for (auto it = enemies_meta.value().begin(); it != enemies_meta.value().end(); ++it) {
        if (!it.key().empty() && it.key()[0] == '_') {
            continue;
        }
        if (it.value().is_object()) {
            enemy_flying[it.key()] = it.value().value("flying", false);
        }
    }
    if (!m["enemies"].is_array()) {
        return Result<MapData>::err("enemies: must be an array");
    }
    std::unordered_set<std::string> enemy_ids;
    std::unordered_map<std::string, int> enemy_counts;
    for (std::size_t i = 0; i < m["enemies"].size(); ++i) {
        const auto& ej = m["enemies"][i];
        const std::string pa = "enemies[" + std::to_string(i) + "]";
        if (!ej.is_object() || !ej.contains("id") || !ej.contains("type") || !ej.contains("pos")) {
            return Result<MapData>::err(pa + ": missing id, type, or pos");
        }
        EnemySpawnDef e;
        e.id = ej["id"].get<std::string>();
        if (!enemy_ids.insert(e.id).second) {
            return Result<MapData>::err(pa + ".id: duplicate id '" + e.id + "'");
        }
        e.type = ej["type"].get<std::string>();
        auto fit = enemy_flying.find(e.type);
        if (fit == enemy_flying.end()) {
            return Result<MapData>::err(pa + ".type: unknown enemy type '" + e.type + "'");
        }
        const bool is_flying = fit->second;
        enemy_counts[e.type]++;

        if (!read_vec2(ej["pos"], e.pos)) {
            return Result<MapData>::err(pa + ".pos: must be [x, z]");
        }
        auto pos_ok = chk_pos(pa + ".pos", e.pos, !is_flying);
        if (pos_ok.is_err()) {
            return Result<MapData>::err(pos_ok.error().message);
        }
        e.agl_m = ej.value("agl_m", 0.0f);
        if (ej.contains("patrol") && ej["patrol"].is_array()) {
            for (std::size_t j = 0; j < ej["patrol"].size(); ++j) {
                glm::vec2 wp{};
                if (!read_vec2(ej["patrol"][j], wp)) {
                    return Result<MapData>::err(pa + ".patrol[" + std::to_string(j) +
                                                "]: must be [x, z]");
                }
                auto wp_ok = chk_pos(pa + ".patrol[" + std::to_string(j) + "]", wp, !is_flying);
                if (wp_ok.is_err()) {
                    return Result<MapData>::err(wp_ok.error().message);
                }
                e.patrol.push_back(wp);
            }
        }
        out.enemies.push_back(std::move(e));
    }

    // Checkpoints & Survivors
    if (m.contains("checkpoints") && m["checkpoints"].is_array()) {
        for (std::size_t i = 0; i < m["checkpoints"].size(); ++i) {
            const auto& cj = m["checkpoints"][i];
            const std::string pa = "checkpoints[" + std::to_string(i) + "]";
            CheckpointDef cp;
            if (!cj.is_object() || !cj.contains("pos") || !read_vec2(cj["pos"], cp.pos)) {
                return Result<MapData>::err(pa + ".pos: must be [x, z]");
            }
            auto pos_ok = chk_pos(pa + ".pos", cp.pos, false);
            if (pos_ok.is_err()) {
                return Result<MapData>::err(pos_ok.error().message);
            }
            cp.agl_m = cj.value("agl_m", 10.0f);
            cp.radius_m = cj.value("radius_m", 9.0f);
            out.checkpoints.push_back(cp);
        }
    }

    if (m.contains("survivors") && m["survivors"].is_array()) {
        for (std::size_t i = 0; i < m["survivors"].size(); ++i) {
            glm::vec2 sp_pos{};
            const std::string pa = "survivors[" + std::to_string(i) + "]";
            if (!read_vec2(m["survivors"][i], sp_pos)) {
                return Result<MapData>::err(pa + ": must be [x, z]");
            }
            auto pos_ok = chk_pos(pa, sp_pos, true);
            if (pos_ok.is_err()) {
                return Result<MapData>::err(pos_ok.error().message);
            }
            out.survivors.push_back(sp_pos);
        }
    }

    // Objectives
    if (!m["objectives"].is_array()) {
        return Result<MapData>::err("objectives: must be an array");
    }
    std::unordered_set<std::string> obj_ids;
    for (const auto& oj : m["objectives"]) {
        if (oj.is_object() && oj.contains("id") && oj["id"].is_string()) {
            obj_ids.insert(oj["id"].get<std::string>());
        }
    }
    for (std::size_t i = 0; i < m["objectives"].size(); ++i) {
        const auto& oj = m["objectives"][i];
        const std::string pa = "objectives[" + std::to_string(i) + "]";
        if (!oj.is_object() || !oj.contains("id") || !oj.contains("type")) {
            return Result<MapData>::err(pa + ": missing id or type");
        }
        ObjectiveDef obj;
        obj.id = oj["id"].get<std::string>();
        obj.type = oj["type"].get<std::string>();
        obj.required = oj.value("required", true);
        obj.score = oj.value("score", 0);

        if (obj.type == "destroy") {
            obj.enemy_type = oj.value("enemy_type", std::string(""));
            obj.count = oj.value("count", 0);
            if (enemy_flying.find(obj.enemy_type) == enemy_flying.end()) {
                return Result<MapData>::err(pa + ".enemy_type: unknown '" + obj.enemy_type + "'");
            }
            if (obj.count > enemy_counts[obj.enemy_type]) {
                return Result<MapData>::err(pa + ".count: exceeds enemies of that type on map");
            }
        } else if (obj.type == "land") {
            obj.pad = oj.value("pad", std::string(""));
            if (pad_ids.find(obj.pad) == pad_ids.end()) {
                return Result<MapData>::err(pa + ".pad: unknown helipad '" + obj.pad + "'");
            }
        } else if (obj.type == "checkpoints") {
            obj.par_time_s = oj.value("par_time_s", 120.0f);
            if (out.checkpoints.empty()) {
                return Result<MapData>::err(pa + ": no top-level checkpoints defined");
            }
        } else if (obj.type == "rescue") {
            obj.count = oj.value("count", 0);
            if (obj.count > static_cast<int>(out.survivors.size())) {
                return Result<MapData>::err(pa + ".count: exceeds survivors on map");
            }
        } else {
            return Result<MapData>::err(pa + ".type: unknown objective type '" + obj.type + "'");
        }

        if (oj.contains("after") && oj["after"].is_array()) {
            for (const auto& dep : oj["after"]) {
                if (!dep.is_string() || obj_ids.find(dep.get<std::string>()) == obj_ids.end()) {
                    return Result<MapData>::err(pa + ".after: unknown objective dependency");
                }
                obj.after.push_back(dep.get<std::string>());
            }
        }
        out.objectives.push_back(std::move(obj));
    }

    // Medals
    const auto& md = m["medals"];
    if (!md.is_object() || !md.contains("gold") || !md.contains("silver") ||
        !md.contains("bronze")) {
        return Result<MapData>::err("medals: missing gold, silver, or bronze");
    }
    out.medals.gold = md["gold"].get<int>();
    out.medals.silver = md["silver"].get<int>();
    out.medals.bronze = md["bronze"].get<int>();
    if (!(out.medals.gold > out.medals.silver && out.medals.silver > out.medals.bronze &&
          out.medals.bronze > 0)) {
        return Result<MapData>::err("medals: must satisfy gold > silver > bronze > 0");
    }

    // Ambient SFX reference
    if (m.contains("ambient") && m["ambient"].is_object()) {
        out.ambient_loop = m["ambient"].value("loop", std::string(""));
        out.ambient_volume = m["ambient"].value("volume", 0.35f);
        auto sfx_meta = load_json_file(join_path(assets_dir, "audio/sfx/sfx.json"), "sfx.json");
        if (sfx_meta.is_err()) {
            return Result<MapData>::err(sfx_meta.error().message);
        }
        if (!out.ambient_loop.empty()) {
            const auto& sounds = sfx_meta.value()["sounds"];
            if (!sounds.is_object() || !sounds.contains(out.ambient_loop)) {
                return Result<MapData>::err("ambient.loop: unknown sfx '" + out.ambient_loop + "'");
            }
        }
    }

    return Result<MapData>::ok(std::move(out));
}

std::vector<std::string> discover_maps(const std::string& assets_dir) {
    std::vector<std::string> ids;
    const std::filesystem::path maps_root = std::filesystem::path(assets_dir) / "maps";
    std::error_code ec;
    if (!std::filesystem::is_directory(maps_root, ec)) {
        return ids;
    }
    for (const auto& entry : std::filesystem::directory_iterator(maps_root, ec)) {
        if (!entry.is_directory(ec)) {
            continue;
        }
        const auto map_json = entry.path() / "map.json";
        if (std::filesystem::is_regular_file(map_json, ec)) {
            ids.push_back(entry.path().filename().string());
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

} // namespace h3d
