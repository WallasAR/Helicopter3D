#include "content/profile_storage.hpp"

#include "content/asset_path.hpp"
#include "content/enemy_loader.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace h3d {

Result<void> build_mission_inputs(const MapData& map, std::vector<MissionObjectiveInput>& out_objs,
                                  std::vector<MissionCheckpointInput>& out_cps) {
    out_objs.clear();
    out_cps.clear();

    out_cps.reserve(map.checkpoints.size());
    for (const auto& cp : map.checkpoints) {
        out_cps.push_back({cp.pos, cp.agl_m, cp.radius_m});
    }

    out_objs.reserve(map.objectives.size());
    for (const auto& obj : map.objectives) {
        MissionObjectiveInput in;
        in.id = obj.id;
        in.par_time_s = obj.par_time_s;
        in.required = obj.required;
        in.score = obj.score;
        in.after_ids = obj.after;

        if (obj.type == "destroy") {
            in.kind = ObjectiveKind::Destroy;
            const auto et = parse_enemy_type(obj.enemy_type);
            if (!et.has_value()) {
                return Result<void>::err("objective[" + obj.id + "]: unknown enemy_type '" +
                                         obj.enemy_type + "'");
            }
            in.enemy_type = *et;
            in.target_count = std::max(1, obj.count);
        } else if (obj.type == "land" || obj.type == "deliver") {
            in.kind = (obj.type == "deliver") ? ObjectiveKind::Deliver : ObjectiveKind::Land;
            int found_pad = -1;
            for (std::size_t i = 0; i < map.helipads.size(); ++i) {
                if (map.helipads[i].id == obj.pad) {
                    found_pad = static_cast<int>(i);
                    break;
                }
            }
            if (found_pad < 0) {
                return Result<void>::err("objective[" + obj.id + "]: unknown pad '" + obj.pad +
                                         "'");
            }
            in.pad_index = found_pad;
            in.target_count = 1;
        } else if (obj.type == "checkpoints") {
            in.kind = ObjectiveKind::Checkpoints;
            in.target_count = static_cast<int>(out_cps.size());
        } else if (obj.type == "rescue") {
            in.kind = ObjectiveKind::Rescue;
            in.target_count = (obj.count > 0) ? obj.count : static_cast<int>(map.survivors.size());
        } else {
            return Result<void>::err("objective[" + obj.id + "]: unsupported type '" + obj.type +
                                     "'");
        }
        out_objs.push_back(std::move(in));
    }
    return Result<void>::ok();
}

std::string serialize_profile_json(const PlayerProfile& profile) {
    nlohmann::json root;
    root["schema_version"] = 1;
    root["credits"] = profile.credits;
    root["lifetime_score"] = profile.lifetime_score;
    root["total_rescues"] = profile.total_rescues;
    root["selected_skin"] = profile.selected_skin;
    root["settings"] = {
        {"sfx_volume", profile.settings.sfx_volume},
        {"music_volume", profile.settings.music_volume},
        {"render_scale", profile.settings.render_scale},
        {"touch_mode", profile.settings.touch_mode},
    };
    root["upgrades"] = {
        {"rotor", profile.upgrade_level(UpgradeKind::Rotor)},
        {"armor", profile.upgrade_level(UpgradeKind::Armor)},
        {"fuel", profile.upgrade_level(UpgradeKind::Fuel)},
        {"ammo", profile.upgrade_level(UpgradeKind::Ammo)},
    };

    nlohmann::json skins = nlohmann::json::array();
    for (int i = 0; i < PlayerProfile::kSkinCount; ++i) {
        if (profile.skins_unlocked[static_cast<std::size_t>(i)]) {
            skins.push_back(PlayerProfile::skin_id(i));
        }
    }
    root["skins_unlocked"] = skins;

    nlohmann::json recs = nlohmann::json::object();
    for (const auto& r : profile.records) {
        if (!r.used) {
            continue;
        }
        recs[r.map_id.data()] = {
            {"best_score", r.best_score},
            {"best_medal", static_cast<int>(r.best_medal)},
            {"completed", r.completed},
            {"best_time_s", r.best_time_s},
        };
    }
    root["records"] = recs;
    return root.dump(2);
}

Result<PlayerProfile> deserialize_profile_json(const std::string& json_text) {
    const nlohmann::json root = nlohmann::json::parse(json_text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return Result<PlayerProfile>::err("save: invalid profile JSON");
    }

    PlayerProfile p;
    p.credits = std::max(0, root.value("credits", 0));
    p.lifetime_score = std::max(0, root.value("lifetime_score", 0));
    p.total_rescues = std::max(0, root.value("total_rescues", 0));
    p.selected_skin = std::clamp(root.value("selected_skin", 0), 0, PlayerProfile::kSkinCount - 1);

    if (root.contains("settings") && root["settings"].is_object()) {
        const auto& st = root["settings"];
        p.settings.sfx_volume = std::clamp(st.value("sfx_volume", 0.80f), 0.0f, 1.0f);
        p.settings.music_volume = std::clamp(st.value("music_volume", 0.45f), 0.0f, 1.0f);
        p.settings.render_scale = std::clamp(st.value("render_scale", 0), 0, 4);
        p.settings.touch_mode = std::clamp(st.value("touch_mode", 0), 0, 2);
    }

    if (root.contains("upgrades") && root["upgrades"].is_object()) {
        const auto& u = root["upgrades"];
        p.upgrades[0] = std::clamp(u.value("rotor", 0), 0, PlayerProfile::kMaxUpgradeLevel);
        p.upgrades[1] = std::clamp(u.value("armor", 0), 0, PlayerProfile::kMaxUpgradeLevel);
        p.upgrades[2] = std::clamp(u.value("fuel", 0), 0, PlayerProfile::kMaxUpgradeLevel);
        p.upgrades[3] = std::clamp(u.value("ammo", 0), 0, PlayerProfile::kMaxUpgradeLevel);
    }

    if (root.contains("skins_unlocked") && root["skins_unlocked"].is_array()) {
        for (const auto& item : root["skins_unlocked"]) {
            if (!item.is_string()) {
                continue;
            }
            const std::string name = item.get<std::string>();
            for (int i = 0; i < PlayerProfile::kSkinCount; ++i) {
                if (name == PlayerProfile::skin_id(i)) {
                    p.skins_unlocked[static_cast<std::size_t>(i)] = true;
                }
            }
        }
    }

    if (root.contains("records") && root["records"].is_object()) {
        std::size_t idx = 0;
        for (auto it = root["records"].begin();
             it != root["records"].end() && idx < PlayerProfile::kMaxMaps; ++it) {
            if (!it.value().is_object()) {
                continue;
            }
            MapRecord& rec = p.records[idx++];
            rec.used = true;
            const std::string key = it.key();
            const std::size_t len = std::min(key.size(), rec.map_id.size() - 1);
            std::memcpy(rec.map_id.data(), key.data(), len);
            rec.map_id[len] = '\0';

            const auto& rv = it.value();
            rec.best_score = std::max(0, rv.value("best_score", 0));
            rec.best_medal = static_cast<MedalRank>(std::clamp(rv.value("best_medal", 0), 0, 3));
            rec.completed = rv.value("completed", false);
            rec.best_time_s = std::max(0.0f, rv.value("best_time_s", 0.0f));
        }
    }

    p.refresh_skin_unlocks();
    if (!p.skins_unlocked[static_cast<std::size_t>(p.selected_skin)]) {
        p.selected_skin = 0;
    }
    return Result<PlayerProfile>::ok(p);
}

Result<void> save_profile_file(const std::string& file_path, const PlayerProfile& profile) {
    std::error_code ec;
    const std::filesystem::path p(file_path);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return Result<void>::err("save: cannot open '" + file_path + "' for writing");
    }
    const std::string text = serialize_profile_json(profile);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out.good()) {
        return Result<void>::err("save: failed writing '" + file_path + "'");
    }
    return Result<void>::ok();
}

Result<PlayerProfile> load_profile_file(const std::string& file_path) {
    std::error_code ec;
    if (!std::filesystem::exists(file_path, ec)) {
        return Result<PlayerProfile>::ok(PlayerProfile{});
    }
    auto text_res = read_text_file(file_path);
    if (text_res.is_err()) {
        return Result<PlayerProfile>::err(text_res.error().message);
    }
    return deserialize_profile_json(text_res.value());
}

} // namespace h3d
