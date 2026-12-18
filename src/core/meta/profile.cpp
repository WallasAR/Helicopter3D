#include "core/meta/profile.hpp"

#include <algorithm>
#include <cstring>

namespace h3d {

const char* PlayerProfile::skin_id(int index) {
    static constexpr std::array<const char*, kSkinCount> kSkinIds = {
        "skin_green", "skin_desert", "skin_urban", "skin_rescue", "skin_blackops",
    };
    if (index < 0 || index >= kSkinCount) {
        return kSkinIds[0];
    }
    return kSkinIds[static_cast<std::size_t>(index)];
}

HelicopterLoadoutSpec PlayerProfile::skin_loadout(int index) {
    static constexpr std::array<HelicopterLoadoutSpec, kSkinCount> kLoadouts = {{
        {"ASSALTO", "RECARGA -10%"},
        {"INTERCEPTOR", "BOOST 3.5S / +15% VEL"},
        {"BLINDADO", "+35% HP / +25% DANO"},
        {"RESGATE", "FLARE +18HP / +25% COMB"},
        {"BLACK OPS", "+4 MIS / LOCK 0.55X"},
    }};
    if (index < 0 || index >= kSkinCount) {
        return kLoadouts[0];
    }
    return kLoadouts[static_cast<std::size_t>(index)];
}

int PlayerProfile::upgrade_cost(int next_level) {
    static constexpr std::array<int, kMaxUpgradeLevel> kCosts = {400, 900, 1600};
    if (next_level < 1 || next_level > kMaxUpgradeLevel) {
        return 0;
    }
    return kCosts[static_cast<std::size_t>(next_level - 1)];
}

bool PlayerProfile::can_buy_upgrade(UpgradeKind kind) const {
    const int lvl = upgrade_level(kind);
    if (lvl >= kMaxUpgradeLevel) {
        return false;
    }
    return credits >= upgrade_cost(lvl + 1);
}

bool PlayerProfile::buy_upgrade(UpgradeKind kind) {
    if (!can_buy_upgrade(kind)) {
        return false;
    }
    const int next_lvl = upgrade_level(kind) + 1;
    credits -= upgrade_cost(next_lvl);
    upgrades[static_cast<std::size_t>(kind)] = next_lvl;
    return true;
}

bool PlayerProfile::select_skin(int skin_index) {
    if (skin_index < 0 || skin_index >= kSkinCount) {
        return false;
    }
    if (!skins_unlocked[static_cast<std::size_t>(skin_index)]) {
        return false;
    }
    selected_skin = skin_index;
    return true;
}

const MapRecord* PlayerProfile::find_record(const std::string& map_id) const {
    for (const auto& r : records) {
        if (r.used && map_id == r.map_id.data()) {
            return &r;
        }
    }
    return nullptr;
}

void PlayerProfile::refresh_skin_unlocks() {
    skins_unlocked[0] = true; // skin_green always unlocked

    int completed_maps = 0;
    int medals_won = 0;
    int gold_medals = 0;
    for (const auto& r : records) {
        if (!r.used) {
            continue;
        }
        if (r.completed) {
            ++completed_maps;
        }
        if (r.best_medal != MedalRank::None) {
            ++medals_won;
        }
        if (r.best_medal == MedalRank::Gold) {
            ++gold_medals;
        }
    }

    if (medals_won >= 1 || completed_maps >= 1) {
        skins_unlocked[1] = true; // skin_desert
    }
    if (completed_maps >= 2 || lifetime_score >= 2500) {
        skins_unlocked[2] = true; // skin_urban
    }
    if (total_rescues >= 3 || medals_won >= 3) {
        skins_unlocked[3] = true; // skin_rescue
    }
    if (gold_medals >= 1 || completed_maps >= 3) {
        skins_unlocked[4] = true; // skin_blackops
    }
}

MissionRewardSummary PlayerProfile::record_mission_result(const std::string& map_id,
                                                          MissionOutcome outcome, int score,
                                                          MedalRank medal, float elapsed_s,
                                                          int survivors_rescued) {
    MissionRewardSummary summary{};
    const int earned =
        (outcome == MissionOutcome::Victory) ? std::max(100, score / 2) : std::max(0, score / 4);
    credits += earned;
    lifetime_score += std::max(0, score);
    total_rescues += std::max(0, survivors_rescued);
    summary.credits_earned = earned;

    MapRecord* slot = nullptr;
    for (auto& r : records) {
        if (r.used && map_id == r.map_id.data()) {
            slot = &r;
            break;
        }
        if (!r.used && slot == nullptr) {
            slot = &r;
        }
    }

    if (slot != nullptr) {
        if (!slot->used) {
            slot->used = true;
            const std::size_t len = std::min(map_id.size(), slot->map_id.size() - 1);
            std::memcpy(slot->map_id.data(), map_id.data(), len);
            slot->map_id[len] = '\0';
        }
        if (score > slot->best_score) {
            slot->best_score = score;
            summary.new_best_score = true;
        }
        if (outcome == MissionOutcome::Victory) {
            slot->completed = true;
            if (static_cast<int>(medal) > static_cast<int>(slot->best_medal)) {
                slot->best_medal = medal;
            }
            if (slot->best_time_s <= 0.0f || elapsed_s < slot->best_time_s) {
                slot->best_time_s = elapsed_s;
            }
        }
    }

    const std::array<bool, kSkinCount> prev_unlocked = skins_unlocked;
    refresh_skin_unlocks();
    for (int i = 0; i < kSkinCount; ++i) {
        if (!prev_unlocked[static_cast<std::size_t>(i)] &&
            skins_unlocked[static_cast<std::size_t>(i)]) {
            summary.new_skin_unlocked = true;
            summary.unlocked_skin_index = i;
            break;
        }
    }
    return summary;
}

void PlayerProfile::apply_skin_loadout(FlightTuning& flight, WeaponTuning& weapons) const {
    switch (selected_skin) {
    case 1: // skin_desert: Interceptor
        flight.boost_duration_s = 3.5f;
        flight.boost_cooldown_s = 5.5f;
        flight.max_horiz_speed_mps *= 1.15f;
        flight.horiz_accel_mps2 *= 1.20f;
        weapons.player_max_hp *= 0.85f;
        break;
    case 2: // skin_urban: Heavy Armored Gunship
        weapons.player_max_hp *= 1.35f;
        weapons.mg_damage *= 1.25f;
        flight.flare_cooldown_s = 6.0f;
        flight.max_horiz_speed_mps *= 0.90f;
        break;
    case 3: // skin_rescue: Support / Medevac
        flight.flare_heal_hp = 18.0f;
        flight.flare_cooldown_s = 6.5f;
        flight.fuel_capacity *= 1.25f;
        break;
    case 4: // skin_blackops: Stealth Striker
        weapons.missile_max_ammo += 4;
        weapons.missile_lock_time_s *= 0.55f;
        flight.flare_duration_s = 5.0f;
        break;
    case 0: // skin_green: Assault
    default:
        flight.ability_cooldown_scale *= 0.90f;
        break;
    }
}

void PlayerProfile::apply_upgrades(FlightTuning& flight, WeaponTuning& weapons) const {
    const float rotor_bonus = 1.0f + 0.08f * static_cast<float>(upgrade_level(UpgradeKind::Rotor));
    flight.max_horiz_speed_mps *= rotor_bonus;
    flight.horiz_accel_mps2 *= rotor_bonus;
    flight.yaw_rate_deg_s *= rotor_bonus;
    flight.max_vert_speed_mps *= rotor_bonus;
    flight.spool_time_s *=
        std::max(0.65f, 1.0f - 0.10f * static_cast<float>(upgrade_level(UpgradeKind::Rotor)));

    weapons.player_max_hp += 25.0f * static_cast<float>(upgrade_level(UpgradeKind::Armor));
    flight.fuel_capacity += 20.0f * static_cast<float>(upgrade_level(UpgradeKind::Fuel));
    weapons.mg_max_ammo += 30 * upgrade_level(UpgradeKind::Ammo);
    weapons.missile_max_ammo += upgrade_level(UpgradeKind::Ammo);
}

} // namespace h3d
