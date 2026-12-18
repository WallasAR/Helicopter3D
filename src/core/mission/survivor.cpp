#include "core/mission/survivor.hpp"

#include <algorithm>
#include <cmath>

namespace h3d {

namespace {

constexpr float kTwoPi = 6.2831853f;
constexpr int kTotalUpgrades = 6;

} // namespace

void SurvivorDirector::reset() {
    wave_ = 1;
    level_ = 1;
    kills_ = 0;
    xp_ = 0;
    xp_to_next_ = 5;
    elapsed_s_ = 0.0f;
    wave_timer_s_ = 0.0f;
    spawn_timer_s_ = 0.5f;
    pending_draft_ = false;
    draft_choices_ = {SurvivorUpgradeKind::MgFireRate, SurvivorUpgradeKind::ArmorRepair,
                      SurvivorUpgradeKind::TurboRotor};
}

const char* SurvivorDirector::upgrade_title(SurvivorUpgradeKind kind) {
    switch (kind) {
    case SurvivorUpgradeKind::MgFireRate:
        return "CADENCIA +25%";
    case SurvivorUpgradeKind::MgDamage:
        return "DANO MG +30%";
    case SurvivorUpgradeKind::ArmorRepair:
        return "BLINDAGEM +45";
    case SurvivorUpgradeKind::MissileRack:
        return "MISSEIS +3";
    case SurvivorUpgradeKind::TurboRotor:
        return "ROTOR TURBO";
    case SurvivorUpgradeKind::CooldownHaste:
    default:
        return "RECARGA -25%";
    }
}

const char* SurvivorDirector::upgrade_desc(SurvivorUpgradeKind kind) {
    switch (kind) {
    case SurvivorUpgradeKind::MgFireRate:
        return "TIRO RAPIDO + 60 BALAS";
    case SurvivorUpgradeKind::MgDamage:
        return "BALAS MAIS LETAIS";
    case SurvivorUpgradeKind::ArmorRepair:
        return "+25 HP MAX E CURA 45";
    case SurvivorUpgradeKind::MissileRack:
        return "+3 SLOTS E LOCK RAPIDO";
    case SurvivorUpgradeKind::TurboRotor:
        return "+12% VELOCIDADE/ACEL";
    case SurvivorUpgradeKind::CooldownHaste:
    default:
        return "BOOST/FLARE + COMB.";
    }
}

void SurvivorDirector::spawn_near_player(EnemyType type, const HelicopterState& heli,
                                         CombatSim& combat, const TerrainField& terrain,
                                         float margin_m, Prng& rng) {
    const float world_w = terrain.empty() ? 256.0f : terrain.width_m();
    const float world_d = terrain.empty() ? 256.0f : terrain.depth_m();
    const float min_x = margin_m;
    const float min_z = margin_m;
    const float max_x = std::max(margin_m + 10.0f, world_w - margin_m);
    const float max_z = std::max(margin_m + 10.0f, world_d - margin_m);

    const float angle = rng.range_float(0.0f, kTwoPi);
    const float dist = rng.range_float(48.0f, 76.0f);
    const float sx = std::clamp(heli.pos.x + std::cos(angle) * dist, min_x, max_x);
    const float sz = std::clamp(heli.pos.z + std::sin(angle) * dist, min_z, max_z);
    const float agl = (type == EnemyType::EnemyHeli) ? 16.0f : 12.0f;

    (void)combat.spawn_runtime_enemy(type, {sx, sz}, agl, terrain);
}

void SurvivorDirector::roll_draft_choices(Prng& rng) {
    std::array<SurvivorUpgradeKind, kTotalUpgrades> pool = {
        SurvivorUpgradeKind::MgFireRate,  SurvivorUpgradeKind::MgDamage,
        SurvivorUpgradeKind::ArmorRepair, SurvivorUpgradeKind::MissileRack,
        SurvivorUpgradeKind::TurboRotor,  SurvivorUpgradeKind::CooldownHaste,
    };
    for (int i = 0; i < 3; ++i) {
        const int rem = kTotalUpgrades - i;
        const int pick = i + static_cast<int>(rng.next_u32() % static_cast<std::uint32_t>(rem));
        std::swap(pool[static_cast<std::size_t>(i)], pool[static_cast<std::size_t>(pick)]);
        draft_choices_[static_cast<std::size_t>(i)] = pool[static_cast<std::size_t>(i)];
    }
}

SurvivorStepEvents SurvivorDirector::step(float dt, HelicopterSim& heli, CombatSim& combat,
                                          const CombatStepEvents& combat_events,
                                          const TerrainField& terrain, float margin_m, Prng& rng) {
    SurvivorStepEvents out{};
    if (pending_draft_) {
        return out;
    }

    elapsed_s_ += dt;
    wave_timer_s_ += dt;
    spawn_timer_s_ -= dt;

    // Kill rewards: sustain XP, MG ammo, and fuel during endless waves
    if (combat_events.enemies_killed_now > 0) {
        const int k = combat_events.enemies_killed_now;
        kills_ += k;
        xp_ += k;
        combat.set_resources(combat.player_hp(), combat.mg_ammo() + 18 * k, combat.missiles_ammo());
        HelicopterState& hs = heli.mutable_state();
        hs.fuel = std::min(heli.tuning().fuel_capacity, hs.fuel + 6.0f * static_cast<float>(k));

        if (xp_ >= xp_to_next_) {
            xp_ -= xp_to_next_;
            ++level_;
            xp_to_next_ += 3;
            roll_draft_choices(rng);
            pending_draft_ = true;
            out.level_up_triggered_now = true;
        }
    }

    // Wave progression every 20 seconds
    if (wave_timer_s_ >= kWaveDurationS) {
        wave_timer_s_ -= kWaveDurationS;
        ++wave_;
        out.wave_advanced_now = true;

        // Elite air reinforcement pack each new wave starting wave 2
        const int elite_helis = std::min(3, 1 + (wave_ - 2) / 2);
        for (int h = 0; h < elite_helis; ++h) {
            spawn_near_player(EnemyType::EnemyHeli, heli.state(), combat, terrain, margin_m, rng);
        }
    }

    // Continuous perimeter spawns capped for crisp frame pacing
    if (spawn_timer_s_ <= 0.0f) {
        const float interval = std::max(1.10f, 3.2f - 0.24f * static_cast<float>(wave_ - 1));
        spawn_timer_s_ = interval;

        const int max_alive = std::min(28, 6 + wave_ * 3);
        if (combat.enemies_alive() < max_alive) {
            const int burst = (wave_ >= 3) ? 2 : 1;
            for (int b = 0; b < burst; ++b) {
                const float r = rng.range_float(0.0f, 1.0f);
                EnemyType spawn_type = EnemyType::Drone;
                if (wave_ >= 2 && r > 0.78f) {
                    spawn_type = EnemyType::EnemyHeli;
                } else if (r > 0.52f) {
                    spawn_type = EnemyType::AaTank;
                }
                spawn_near_player(spawn_type, heli.state(), combat, terrain, margin_m, rng);
            }
        }
    }

    return out;
}

void SurvivorDirector::apply_draft_choice(int choice_idx, HelicopterSim& heli, CombatSim& combat) {
    if (!pending_draft_ || choice_idx < 0 || choice_idx >= 3) {
        return;
    }

    const SurvivorUpgradeKind choice = draft_choices_[static_cast<std::size_t>(choice_idx)];
    FlightTuning ft = heli.tuning();
    WeaponTuning wt = combat.weapons();

    switch (choice) {
    case SurvivorUpgradeKind::MgFireRate:
        wt.mg_fire_rate_hz *= 1.25f;
        wt.mg_max_ammo += 40;
        combat.set_weapon_tuning(wt);
        combat.set_resources(combat.player_hp(), combat.mg_ammo() + 60, combat.missiles_ammo());
        break;
    case SurvivorUpgradeKind::MgDamage:
        wt.mg_damage *= 1.30f;
        combat.set_weapon_tuning(wt);
        break;
    case SurvivorUpgradeKind::ArmorRepair:
        wt.player_max_hp += 25.0f;
        combat.set_weapon_tuning(wt);
        combat.set_resources(combat.player_hp() + 45.0f, combat.mg_ammo(), combat.missiles_ammo());
        break;
    case SurvivorUpgradeKind::MissileRack:
        wt.missile_max_ammo += 3;
        wt.missile_lock_time_s = std::max(0.25f, wt.missile_lock_time_s * 0.80f);
        combat.set_weapon_tuning(wt);
        combat.set_resources(combat.player_hp(), combat.mg_ammo(), combat.missiles_ammo() + 4);
        break;
    case SurvivorUpgradeKind::TurboRotor:
        ft.max_horiz_speed_mps *= 1.12f;
        ft.horiz_accel_mps2 *= 1.12f;
        heli.set_tuning(ft);
        break;
    case SurvivorUpgradeKind::CooldownHaste:
        ft.ability_cooldown_scale = std::max(0.35f, ft.ability_cooldown_scale * 0.75f);
        heli.set_tuning(ft);
        heli.mutable_state().fuel = std::min(ft.fuel_capacity, heli.state().fuel + 50.0f);
        break;
    }

    pending_draft_ = false;
}

} // namespace h3d
