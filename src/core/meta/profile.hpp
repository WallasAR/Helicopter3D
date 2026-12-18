#pragma once

#include "core/combat/combat.hpp"
#include "core/flight/tuning.hpp"
#include "core/mission/mission.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace h3d {

enum class UpgradeKind : std::uint8_t {
    Rotor = 0,
    Armor = 1,
    Fuel = 2,
    Ammo = 3,
};

struct MapRecord {
    bool used = false;
    std::array<char, 32> map_id{};
    int best_score = 0;
    MedalRank best_medal = MedalRank::None;
    bool completed = false;
    float best_time_s = 0.0f;
};

struct HelicopterLoadoutSpec {
    const char* role_name;
    const char* perk_summary;
};

struct MissionRewardSummary {
    int credits_earned = 0;
    bool new_best_score = false;
    bool new_skin_unlocked = false;
    int unlocked_skin_index = -1;
};

struct UserSettings {
    float sfx_volume = 0.80f;
    float music_volume = 0.45f;
    int render_scale = 0; // 0 = auto max integer, 1..4 = fixed integer scale cap
    int touch_mode = 0;   // 0 = auto on touch, 1 = always on, 2 = always off
};

/// Persistent player progression: credits, 4 upgrades, unlockable skins, settings, and records.
struct PlayerProfile {
    static constexpr int kMaxUpgradeLevel = 3;
    static constexpr int kUpgradeCount = 4;
    static constexpr int kSkinCount = 5;
    static constexpr std::size_t kMaxMaps = 16;

    int credits = 0;
    int lifetime_score = 0;
    int total_rescues = 0;
    int selected_skin = 0;
    UserSettings settings{};

    // Indexed by UpgradeKind: Rotor, Armor, Fuel, Ammo
    std::array<int, kUpgradeCount> upgrades{{0, 0, 0, 0}};
    std::array<bool, kSkinCount> skins_unlocked{{true, false, false, false, false}};
    std::array<MapRecord, kMaxMaps> records{};

    static const char* skin_id(int index);
    static HelicopterLoadoutSpec skin_loadout(int index);
    static int upgrade_cost(int next_level);

    int upgrade_level(UpgradeKind kind) const {
        return upgrades[static_cast<std::size_t>(kind)];
    }

    bool can_buy_upgrade(UpgradeKind kind) const;
    bool buy_upgrade(UpgradeKind kind);
    bool select_skin(int skin_index);

    void refresh_skin_unlocks();
    const MapRecord* find_record(const std::string& map_id) const;

    MissionRewardSummary record_mission_result(const std::string& map_id, MissionOutcome outcome,
                                               int score, MedalRank medal, float elapsed_s,
                                               int survivors_rescued);

    void apply_skin_loadout(FlightTuning& flight, WeaponTuning& weapons) const;
    void apply_upgrades(FlightTuning& flight, WeaponTuning& weapons) const;
};

} // namespace h3d
