#include "core/world/helipad.hpp"

#include <algorithm>
#include <cmath>

namespace h3d {

void HelipadSystem::clear() {
    pads_.fill(HelipadZone{});
    pad_count_ = 0;
    inside_pad_ = false;
    active_pad_index_ = -1;
    servicing_ = false;
    service_timer_s_ = 0.0f;
    service_progress_ = 0.0f;
    start_fuel_ = 0.0f;
    start_hp_ = 0.0f;
    start_mg_ = 0;
    start_missiles_ = 0;
    perfect_banner_timer_s_ = 0.0f;
    service_done_timer_s_ = 0.0f;
    perfect_landings_count_ = 0;
}

void HelipadSystem::reset(const std::vector<HelipadZone>& zones) {
    clear();
    pad_count_ = std::min(zones.size(), kMaxHelipads);
    for (std::size_t i = 0; i < pad_count_; ++i) {
        pads_[i] = zones[i];
    }
}

bool HelipadSystem::is_perfect_landing(float vertical_speed_mps, float max_tilt_deg,
                                       bool inside_pad) {
    return inside_pad && (vertical_speed_mps < kPerfectLandingMaxVyMps) &&
           (max_tilt_deg < kPerfectLandingMaxTiltDeg);
}

int HelipadSystem::find_pad_at(glm::vec2 xz) const {
    for (std::size_t i = 0; i < pad_count_; ++i) {
        const glm::vec2 d = xz - pads_[i].pos;
        if (std::hypot(d.x, d.y) <= pads_[i].radius_m) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

HelipadStepEvents HelipadSystem::step(float dt, HelicopterState& heli, const FlightTuning& tuning,
                                      CombatSim& combat) {
    HelipadStepEvents ev{};

    perfect_banner_timer_s_ = std::max(0.0f, perfect_banner_timer_s_ - dt);
    service_done_timer_s_ = std::max(0.0f, service_done_timer_s_ - dt);

    const int pad_idx = find_pad_at({heli.pos.x, heli.pos.z});
    inside_pad_ = (pad_idx >= 0);
    active_pad_index_ = pad_idx;
    ev.inside_pad = inside_pad_;
    ev.pad_index = pad_idx;

    if (heli.touchdown_just_occurred && heli.engine != EngineState::Crashed) {
        if (is_perfect_landing(heli.touchdown_vy_mps, heli.touchdown_tilt_deg, inside_pad_)) {
            ev.perfect_landing_now = true;
            ++perfect_landings_count_;
            perfect_banner_timer_s_ = 2.8f;
            combat.add_score(kPerfectLandingBonus);
        }
    }

    if (!inside_pad_ || !heli.grounded || heli.engine == EngineState::Crashed) {
        servicing_ = false;
        service_timer_s_ = 0.0f;
        service_progress_ = 0.0f;
        return ev;
    }

    const HelipadZone& pad = pads_[static_cast<std::size_t>(pad_idx)];
    if (!servicing_ && pad.refuel && heli.fuel >= tuning.fuel_capacity - 1.5f) {
        // Keep tank topped up cleanly while idling/spooling on the pad without re-triggering
        // a 3s service banner for sub-second idle fuel ticks.
        heli.fuel = tuning.fuel_capacity;
    }

    const bool need_fuel = pad.refuel && (heli.fuel < tuning.fuel_capacity - 1.5f);
    const bool need_repair = pad.repair && (combat.player_hp() < combat.player_max_hp() - 0.01f);
    const bool need_rearm = pad.rearm && (combat.mg_ammo() < combat.mg_max_ammo() ||
                                          combat.missiles_ammo() < combat.missiles_max_ammo());

    if (!servicing_) {
        if (!(need_fuel || need_repair || need_rearm)) {
            return ev;
        }
        servicing_ = true;
        service_timer_s_ = 0.0f;
        service_progress_ = 0.0f;
        start_fuel_ = heli.fuel;
        start_hp_ = combat.player_hp();
        start_mg_ = combat.mg_ammo();
        start_missiles_ = combat.missiles_ammo();
    }

    service_timer_s_ += dt;
    const float p = std::clamp(service_timer_s_ / kServiceDurationS, 0.0f, 1.0f);
    service_progress_ = p;
    ev.servicing = true;
    ev.service_progress = p;

    if (pad.refuel) {
        heli.fuel = std::max(heli.fuel, start_fuel_ + (tuning.fuel_capacity - start_fuel_) * p);
    }

    float target_hp = combat.player_hp();
    if (pad.repair) {
        target_hp = std::max(target_hp, start_hp_ + (combat.player_max_hp() - start_hp_) * p);
    }

    int target_mg = combat.mg_ammo();
    int target_msl = combat.missiles_ammo();
    if (pad.rearm) {
        target_mg = std::max(
            target_mg, start_mg_ + static_cast<int>(std::round(
                                       static_cast<float>(combat.mg_max_ammo() - start_mg_) * p)));
        target_msl = std::max(
            target_msl,
            start_missiles_ +
                static_cast<int>(std::floor(
                    static_cast<float>(combat.missiles_max_ammo() - start_missiles_) * p)));
    }
    combat.set_resources(target_hp, target_mg, target_msl);

    if (p >= 1.0f) {
        if (pad.refuel) {
            heli.fuel = tuning.fuel_capacity;
        }
        combat.set_resources(pad.repair ? combat.player_max_hp() : combat.player_hp(),
                             pad.rearm ? combat.mg_max_ammo() : combat.mg_ammo(),
                             pad.rearm ? combat.missiles_max_ammo() : combat.missiles_ammo());
        servicing_ = false;
        service_timer_s_ = 0.0f;
        service_progress_ = 1.0f;
        service_done_timer_s_ = 2.0f;
        ev.service_completed_now = true;
    }

    return ev;
}

} // namespace h3d
