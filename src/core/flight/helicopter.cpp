#include "core/flight/helicopter.hpp"

#include "core/math/types.hpp"

#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace h3d {

namespace {

float wrap_deg_360(float deg) {
    deg = std::fmod(deg, 360.0f);
    if (deg < 0.0f) {
        deg += 360.0f;
    }
    return deg;
}

float lerp_angle_deg(float a, float b, float t) {
    float diff = std::fmod(b - a, 360.0f);
    if (diff > 180.0f) {
        diff -= 360.0f;
    } else if (diff < -180.0f) {
        diff += 360.0f;
    }
    return wrap_deg_360(a + diff * t);
}

} // namespace

void HelicopterSim::reset(glm::vec2 xz_pos, float yaw_deg, float ground_y) {
    curr_ = HelicopterState{};
    curr_.pos = glm::vec3(xz_pos.x, ground_y + tuning_.skid_height_m, xz_pos.y);
    curr_.yaw_deg = wrap_deg_360(yaw_deg);
    curr_.agl_m = 0.0f;
    curr_.grounded = true;
    curr_.fuel = tuning_.fuel_capacity;
    prev_ = curr_;
}

glm::vec3 HelicopterSim::forward_xz() const {
    const float rad = glm::radians(curr_.yaw_deg);
    return {std::sin(rad), 0.0f, -std::cos(rad)};
}

glm::vec3 HelicopterSim::right_xz() const {
    const float rad = glm::radians(curr_.yaw_deg);
    return {std::cos(rad), 0.0f, std::sin(rad)};
}

void HelicopterSim::step(float dt, const InputState& input, float ground_y) {
    prev_ = curr_;
    curr_.crash_just_triggered = false;
    curr_.touchdown_just_occurred = false;
    curr_.fuel_empty_triggered = false;
    curr_.boost_just_activated = false;
    curr_.flare_just_deployed = false;

    curr_.boost_remaining_s = std::max(0.0f, curr_.boost_remaining_s - dt);
    curr_.boost_cooldown_s = std::max(0.0f, curr_.boost_cooldown_s - dt);
    curr_.flare_active_s = std::max(0.0f, curr_.flare_active_s - dt);
    curr_.flare_cooldown_s = std::max(0.0f, curr_.flare_cooldown_s - dt);

    const float rest_y = ground_y + tuning_.skid_height_m;
    curr_.agl_m = std::max(0.0f, curr_.pos.y - rest_y);
    curr_.grounded = curr_.agl_m <= 0.15f && std::abs(curr_.vel.y) < 1.5f;

    if (input.reset_requested) {
        reset({curr_.pos.x, curr_.pos.z}, curr_.yaw_deg, ground_y);
        return;
    }

    // Engine state transitions on toggle edge
    if (input.toggle_engine) {
        if (curr_.engine == EngineState::Off) {
            if (curr_.fuel > 0.01f) {
                curr_.engine = EngineState::Spooling;
            } else {
                curr_.fuel_empty_triggered = true;
            }
        } else if (curr_.engine == EngineState::Spooling || curr_.engine == EngineState::On) {
            if (curr_.agl_m <= 0.25f) {
                curr_.engine = EngineState::Off;
            } else {
                // Turning off the engine mid-air cuts lift and causes freefall/crash.
                curr_.engine = EngineState::Falling;
            }
        }
    }

    // Rotor RPM update
    if (curr_.engine == EngineState::Spooling) {
        curr_.rotor_rpm = std::min(1.0f, curr_.rotor_rpm + dt / tuning_.spool_time_s);
        if (curr_.rotor_rpm >= 1.0f) {
            curr_.engine = EngineState::On;
        }
    } else if (curr_.engine == EngineState::On) {
        curr_.rotor_rpm = 1.0f;
    } else if (curr_.engine == EngineState::Off || curr_.engine == EngineState::Falling) {
        curr_.rotor_rpm = std::max(0.0f, curr_.rotor_rpm - dt / tuning_.spool_down_time_s);
    } else if (curr_.engine == EngineState::Crashed) {
        curr_.rotor_rpm = 0.0f;
    }

    // Fuel consumption when engine is spooling or running (spec 8.1: base 1/s, +50% at max speed)
    if (curr_.engine == EngineState::Spooling || curr_.engine == EngineState::On) {
        const float horiz_spd = std::hypot(curr_.vel.x, curr_.vel.z);
        const float speed_ratio =
            std::clamp(horiz_spd / std::max(0.1f, tuning_.max_horiz_speed_mps), 0.0f, 1.0f);
        const float burn_rate =
            tuning_.fuel_base_rate_per_s * (1.0f + speed_ratio * tuning_.fuel_max_speed_bonus);
        curr_.fuel = std::max(0.0f, curr_.fuel - burn_rate * dt);
        if (curr_.fuel <= 0.0f) {
            curr_.fuel = 0.0f;
            curr_.fuel_empty_triggered = true;
            if (curr_.agl_m > 0.25f) {
                curr_.engine = EngineState::Falling;
            } else {
                curr_.engine = EngineState::Off;
            }
        }
    }

    curr_.main_rotor_deg = wrap_deg_360(curr_.main_rotor_deg + curr_.rotor_rpm * 780.0f * dt);
    curr_.tail_rotor_deg = wrap_deg_360(curr_.tail_rotor_deg + curr_.rotor_rpm * 1140.0f * dt);

    if (curr_.engine == EngineState::Crashed) {
        curr_.vel = glm::vec3(0.0f);
        curr_.pos.y = rest_y;
        curr_.agl_m = 0.0f;
        curr_.grounded = true;
        return;
    }

    float target_pitch = 0.0f;
    float target_roll = 0.0f;

    const bool has_lift = (curr_.engine == EngineState::On) ||
                          (curr_.engine == EngineState::Spooling && curr_.rotor_rpm >= 0.85f);

    if (has_lift) {
        if (input.activate_boost && curr_.boost_remaining_s <= 0.0f &&
            curr_.boost_cooldown_s <= 0.0f) {
            curr_.boost_remaining_s = tuning_.boost_duration_s;
            curr_.boost_cooldown_s =
                tuning_.boost_cooldown_s * std::max(0.25f, tuning_.ability_cooldown_scale);
            curr_.boost_just_activated = true;
        }
        if (input.deploy_flares && curr_.flare_active_s <= 0.0f && curr_.flare_cooldown_s <= 0.0f) {
            curr_.flare_active_s = tuning_.flare_duration_s;
            curr_.flare_cooldown_s =
                tuning_.flare_cooldown_s * std::max(0.25f, tuning_.ability_cooldown_scale);
            curr_.flare_decoy_pos = curr_.pos - forward_xz() * 4.5f + glm::vec3(0.0f, -1.6f, 0.0f);
            curr_.flare_just_deployed = true;
        }
    }

    if (curr_.flare_active_s > 0.0f) {
        curr_.flare_decoy_pos.y = std::max(ground_y + 0.4f, curr_.flare_decoy_pos.y - 2.2f * dt);
    }

    if (has_lift) {
        // Yaw control works even at low hover/ground once spooled up
        curr_.yaw_deg = wrap_deg_360(curr_.yaw_deg + input.yaw_input * tuning_.yaw_rate_deg_s * dt);

        const glm::vec3 fwd = forward_xz();
        const glm::vec3 right = right_xz();

        // Horizontal movement only when off the ground (or actively lifting off)
        float move_fwd = std::clamp(input.move_forward, -1.0f, 1.0f);
        float move_right = std::clamp(input.move_right, -1.0f, 1.0f);
        const float move_len = std::hypot(move_fwd, move_right);
        if (move_len > 1.0f) {
            move_fwd /= move_len;
            move_right /= move_len;
        }

        const bool boosting = curr_.boost_remaining_s > 0.0f;
        if (boosting && std::abs(move_fwd) < 0.05f && std::abs(move_right) < 0.05f) {
            move_fwd = 0.8f;
        }
        const float active_move = std::hypot(move_fwd, move_right);

        const float max_horiz = tuning_.max_horiz_speed_mps * (boosting ? 1.55f : 1.0f);
        const float accel_horiz = tuning_.horiz_accel_mps2 * (boosting ? 1.65f : 1.0f);

        if (curr_.agl_m > 0.05f || input.collective > 0.05f) {
            const glm::vec3 accel = (fwd * move_fwd + right * move_right) * accel_horiz;
            curr_.vel.x += accel.x * dt;
            curr_.vel.z += accel.z * dt;
        }

        // Apply light cruise drag while thrusting so max_horiz_speed_mps is reachable, and full
        // hover-braking drag when stick is neutral.
        const float effective_drag = (active_move > 0.05f)
                                         ? std::min(1.0f, tuning_.horiz_drag_per_s * 0.22f)
                                         : tuning_.horiz_drag_per_s;
        const float drag_factor = std::max(0.0f, 1.0f - effective_drag * dt);
        curr_.vel.x *= drag_factor;
        curr_.vel.z *= drag_factor;

        const float horiz_speed = std::hypot(curr_.vel.x, curr_.vel.z);
        if (horiz_speed > max_horiz) {
            const float scale = max_horiz / horiz_speed;
            curr_.vel.x *= scale;
            curr_.vel.z *= scale;
        }

        // Vertical collective + hover assist
        const float coll = std::clamp(input.collective, -1.0f, 1.0f);
        if (std::abs(coll) > 0.02f) {
            curr_.vel.y += coll * tuning_.vert_accel_mps2 * dt;
        } else if (tuning_.hover_assist) {
            const float v_damp = std::max(0.0f, 1.0f - tuning_.vert_drag_per_s * dt);
            curr_.vel.y *= v_damp;
            if (std::abs(curr_.vel.y) < 0.01f) {
                curr_.vel.y = 0.0f;
            }
        }
        curr_.vel.y =
            std::clamp(curr_.vel.y, -tuning_.max_vert_speed_mps, tuning_.max_vert_speed_mps);

        // Visual pitch & roll proportional to commanded acceleration and current velocity
        if (curr_.agl_m > 0.05f) {
            const float vel_fwd = glm::dot(glm::vec3(curr_.vel.x, 0.0f, curr_.vel.z), fwd);
            const float vel_right = glm::dot(glm::vec3(curr_.vel.x, 0.0f, curr_.vel.z), right);
            const float fwd_factor = std::clamp(
                move_fwd * 0.75f + (vel_fwd / tuning_.max_horiz_speed_mps) * 0.25f, -1.0f, 1.0f);
            const float right_factor =
                std::clamp(move_right * 0.75f + (vel_right / tuning_.max_horiz_speed_mps) * 0.25f,
                           -1.0f, 1.0f);
            target_pitch = -fwd_factor * tuning_.max_pitch_deg;
            target_roll = -right_factor * tuning_.max_roll_deg;
        }
    } else if (curr_.engine == EngineState::Falling) {
        const float drag_factor = std::max(0.0f, 1.0f - 0.6f * dt);
        curr_.vel.x *= drag_factor;
        curr_.vel.z *= drag_factor;
        curr_.vel.y -= tuning_.gravity_mps2 * dt;
        target_pitch = -14.0f;
        target_roll = 18.0f;
    } else {
        // Off / early spooling on ground
        curr_.vel.x = 0.0f;
        curr_.vel.z = 0.0f;
        if (curr_.pos.y > rest_y) {
            curr_.vel.y -= tuning_.gravity_mps2 * dt;
        } else {
            curr_.vel.y = 0.0f;
        }
    }

    // Smooth visual tilt
    const float tilt_t = std::min(1.0f, tuning_.tilt_response_per_s * dt);
    curr_.pitch_deg += (target_pitch - curr_.pitch_deg) * tilt_t;
    curr_.roll_deg += (target_roll - curr_.roll_deg) * tilt_t;

    // Integrate position
    curr_.pos += curr_.vel * dt;

    // Ceiling clamp
    const float max_y = ground_y + tuning_.skid_height_m + tuning_.max_altitude_m;
    if (curr_.pos.y > max_y) {
        curr_.pos.y = max_y;
        if (curr_.vel.y > 0.0f) {
            curr_.vel.y = 0.0f;
        }
    }

    // Ground contact & crash detection
    if (curr_.pos.y <= rest_y) {
        const float impact_speed = -curr_.vel.y;
        curr_.pos.y = rest_y;
        curr_.vel.y = 0.0f;
        curr_.agl_m = 0.0f;
        curr_.grounded = true;

        if (curr_.engine == EngineState::Falling || impact_speed > 8.5f) {
            curr_.engine = EngineState::Crashed;
            curr_.rotor_rpm = 0.0f;
            curr_.vel = glm::vec3(0.0f);
            curr_.pitch_deg = 8.0f;
            curr_.roll_deg = 12.0f;
            curr_.crash_just_triggered = true;
        } else {
            if (!prev_.grounded) {
                curr_.touchdown_just_occurred = true;
                curr_.touchdown_vy_mps = std::max(0.0f, impact_speed);
                curr_.touchdown_tilt_deg =
                    std::max(std::abs(curr_.pitch_deg), std::abs(curr_.roll_deg));
            }
            if (curr_.engine == EngineState::Off || curr_.engine == EngineState::Spooling) {
                curr_.vel.x = 0.0f;
                curr_.vel.z = 0.0f;
            }
        }
    } else {
        curr_.agl_m = curr_.pos.y - rest_y;
        curr_.grounded = false;
    }
}

HelicopterState HelicopterSim::interpolated(float alpha) const {
    const float t = std::clamp(alpha, 0.0f, 1.0f);
    HelicopterState out = curr_;
    out.pos = prev_.pos + (curr_.pos - prev_.pos) * t;
    out.vel = prev_.vel + (curr_.vel - prev_.vel) * t;
    out.yaw_deg = lerp_angle_deg(prev_.yaw_deg, curr_.yaw_deg, t);
    out.pitch_deg = prev_.pitch_deg + (curr_.pitch_deg - prev_.pitch_deg) * t;
    out.roll_deg = prev_.roll_deg + (curr_.roll_deg - prev_.roll_deg) * t;
    out.main_rotor_deg = lerp_angle_deg(prev_.main_rotor_deg, curr_.main_rotor_deg, t);
    out.tail_rotor_deg = lerp_angle_deg(prev_.tail_rotor_deg, curr_.tail_rotor_deg, t);
    return out;
}

} // namespace h3d
