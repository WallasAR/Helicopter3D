#include "content/enemy_loader.hpp"

#include "content/asset_path.hpp"

#include <nlohmann/json.hpp>

namespace h3d {

namespace {

Result<EnemySpec> parse_one_spec(const nlohmann::json& root, const char* key, EnemyType type,
                                 const EnemySpec& defaults) {
    if (!root.contains(key) || !root[key].is_object()) {
        return Result<EnemySpec>::err(std::string("enemies.") + key + ": required object missing");
    }
    const nlohmann::json& obj = root[key];
    EnemySpec spec = defaults;
    spec.type = type;

    if (!obj.contains("hp") || !obj["hp"].is_number()) {
        return Result<EnemySpec>::err(std::string("enemies.") + key + ".hp: number required");
    }
    spec.max_hp = obj["hp"].get<float>();
    if (spec.max_hp <= 0.0f) {
        return Result<EnemySpec>::err(std::string("enemies.") + key + ".hp: must be > 0");
    }

    if (!obj.contains("range_m") || !obj["range_m"].is_number()) {
        return Result<EnemySpec>::err(std::string("enemies.") + key + ".range_m: number required");
    }
    spec.range_m = obj["range_m"].get<float>();
    if (spec.range_m <= 0.0f) {
        return Result<EnemySpec>::err(std::string("enemies.") + key + ".range_m: must be > 0");
    }

    if (!obj.contains("fire_interval_s") || !obj["fire_interval_s"].is_number()) {
        return Result<EnemySpec>::err(std::string("enemies.") + key +
                                      ".fire_interval_s: number required");
    }
    spec.fire_interval_s = obj["fire_interval_s"].get<float>();
    if (spec.fire_interval_s <= 0.05f) {
        return Result<EnemySpec>::err(std::string("enemies.") + key +
                                      ".fire_interval_s: must be > 0.05");
    }

    spec.damage = obj.value("damage", spec.damage);
    spec.flying = obj.value("flying", spec.flying);
    spec.speed_mps = obj.value("speed_mps", spec.speed_mps);
    spec.score = obj.value("score", spec.score);
    return Result<EnemySpec>::ok(spec);
}

} // namespace

std::optional<EnemyType> parse_enemy_type(const std::string& name) {
    if (name == "turret") {
        return EnemyType::Turret;
    }
    if (name == "aa_tank") {
        return EnemyType::AaTank;
    }
    if (name == "drone") {
        return EnemyType::Drone;
    }
    if (name == "enemy_heli") {
        return EnemyType::EnemyHeli;
    }
    return std::nullopt;
}

Result<EnemySpecTable> load_enemy_specs(const std::string& json_path) {
    auto text_res = read_text_file(json_path);
    if (text_res.is_err()) {
        return Result<EnemySpecTable>::err(text_res.error().message);
    }

    const nlohmann::json root = nlohmann::json::parse(text_res.value(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return Result<EnemySpecTable>::err("enemies: invalid JSON in " + json_path);
    }

    EnemySpecTable table = EnemySpecTable::defaults();

    struct Mapping {
        const char* key;
        EnemyType type;
    };
    constexpr Mapping kMappings[] = {
        {"turret", EnemyType::Turret},
        {"aa_tank", EnemyType::AaTank},
        {"drone", EnemyType::Drone},
        {"enemy_heli", EnemyType::EnemyHeli},
    };

    for (const auto& m : kMappings) {
        const auto idx = static_cast<std::size_t>(m.type);
        auto res = parse_one_spec(root, m.key, m.type, table.specs[idx]);
        if (res.is_err()) {
            return Result<EnemySpecTable>::err(res.error().message);
        }
        table.specs[idx] = res.value();
    }

    return Result<EnemySpecTable>::ok(table);
}

Result<std::vector<EnemySpawnInput>> build_enemy_spawns(const std::vector<EnemySpawnDef>& defs) {
    std::vector<EnemySpawnInput> out;
    out.reserve(defs.size());
    for (const auto& def : defs) {
        const auto parsed = parse_enemy_type(def.type);
        if (!parsed.has_value()) {
            return Result<std::vector<EnemySpawnInput>>::err("enemy[" + def.id +
                                                             "]: unknown type '" + def.type + "'");
        }
        EnemySpawnInput item;
        item.type = *parsed;
        item.pos = def.pos;
        item.agl_m = def.agl_m;
        item.patrol = def.patrol;
        out.push_back(std::move(item));
    }
    return Result<std::vector<EnemySpawnInput>>::ok(std::move(out));
}

} // namespace h3d
