#pragma once

#include "core/combat/combat.hpp"
#include "core/flight/helicopter.hpp"
#include "core/flight/tuning.hpp"

#include <array>
#include <cstddef>
#include <glm/vec2.hpp>
#include <vector>

namespace h3d {

struct HelipadZone {
    glm::vec2 pos{0.0f};
    float radius_m = 8.0f;
    bool refuel = true;
    bool rearm = true;
    bool repair = true;
};

struct HelipadStepEvents {
    bool inside_pad = false;
    int pad_index = -1;
    bool servicing = false;
    bool service_completed_now = false;
    bool perfect_landing_now = false;
    float service_progress = 0.0f;
};

/// Evaluates helipad soft/perfect landings and ~3s grounded refuel/rearm/repair service.
class HelipadSystem {
  public:
    static constexpr std::size_t kMaxHelipads = 16;
    static constexpr float kServiceDurationS = 3.0f;
    static constexpr float kPerfectLandingMaxVyMps = 2.0f;
    static constexpr float kPerfectLandingMaxTiltDeg = 10.0f;
    static constexpr int kPerfectLandingBonus = 250;

    void clear();
    void reset(const std::vector<HelipadZone>& zones);

    HelipadStepEvents step(float dt, HelicopterState& heli, const FlightTuning& tuning,
                           CombatSim& combat);

    bool is_servicing() const {
        return servicing_;
    }
    float service_progress() const {
        return service_progress_;
    }
    bool inside_pad() const {
        return inside_pad_;
    }
    float perfect_banner_timer() const {
        return perfect_banner_timer_s_;
    }
    float service_done_timer() const {
        return service_done_timer_s_;
    }
    int perfect_landings_count() const {
        return perfect_landings_count_;
    }

    static bool is_perfect_landing(float vertical_speed_mps, float max_tilt_deg, bool inside_pad);

  private:
    int find_pad_at(glm::vec2 xz) const;

    std::array<HelipadZone, kMaxHelipads> pads_{};
    std::size_t pad_count_ = 0;

    bool inside_pad_ = false;
    int active_pad_index_ = -1;
    bool servicing_ = false;
    float service_timer_s_ = 0.0f;
    float service_progress_ = 0.0f;

    float start_fuel_ = 0.0f;
    float start_hp_ = 0.0f;
    int start_mg_ = 0;
    int start_missiles_ = 0;

    float perfect_banner_timer_s_ = 0.0f;
    float service_done_timer_s_ = 0.0f;
    int perfect_landings_count_ = 0;
};

} // namespace h3d
