#include "content/tuning_loader.hpp"

#include "content/asset_path.hpp"

#include <nlohmann/json.hpp>

namespace h3d {

Result<FlightTuning> load_flight_tuning(const std::string& json_path) {
    auto text_res = read_text_file(json_path);
    if (text_res.is_err()) {
        return Result<FlightTuning>::err(text_res.error().message);
    }

    const nlohmann::json root = nlohmann::json::parse(text_res.value(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return Result<FlightTuning>::err("tuning: invalid JSON in " + json_path);
    }

    if (!root.contains("flight") || !root["flight"].is_object()) {
        return Result<FlightTuning>::err("tuning.flight: required object missing in " + json_path);
    }

    const nlohmann::json& fl = root["flight"];
    FlightTuning t;
    t.max_horiz_speed_mps = fl.value("max_horiz_speed_mps", t.max_horiz_speed_mps);
    t.horiz_accel_mps2 = fl.value("horiz_accel_mps2", t.horiz_accel_mps2);
    t.horiz_drag_per_s = fl.value("horiz_drag_per_s", t.horiz_drag_per_s);
    t.yaw_rate_deg_s = fl.value("yaw_rate_deg_s", t.yaw_rate_deg_s);
    t.max_vert_speed_mps = fl.value("max_vert_speed_mps", t.max_vert_speed_mps);
    t.vert_accel_mps2 = fl.value("vert_accel_mps2", t.vert_accel_mps2);
    t.vert_drag_per_s = fl.value("vert_drag_per_s", t.vert_drag_per_s);
    t.max_altitude_m = fl.value("max_altitude_m", t.max_altitude_m);
    t.max_pitch_deg = fl.value("max_pitch_deg", t.max_pitch_deg);
    t.max_roll_deg = fl.value("max_roll_deg", t.max_roll_deg);
    t.tilt_response_per_s = fl.value("tilt_response_per_s", t.tilt_response_per_s);
    t.spool_time_s = fl.value("spool_time_s", t.spool_time_s);
    t.spool_down_time_s = fl.value("spool_down_time_s", t.spool_down_time_s);
    t.gravity_mps2 = fl.value("gravity_mps2", t.gravity_mps2);
    t.skid_height_m = fl.value("skid_height_m", t.skid_height_m);
    t.hover_assist = fl.value("hover_assist", t.hover_assist);
    t.fuel_capacity = fl.value("fuel_capacity", t.fuel_capacity);
    t.fuel_base_rate_per_s = fl.value("fuel_base_rate_per_s", t.fuel_base_rate_per_s);
    t.fuel_max_speed_bonus = fl.value("fuel_max_speed_bonus", t.fuel_max_speed_bonus);

    if (t.max_horiz_speed_mps <= 0.0f || t.spool_time_s <= 0.0f || t.max_altitude_m <= 0.0f) {
        return Result<FlightTuning>::err("tuning.flight: speed/spool/altitude must be > 0");
    }

    return Result<FlightTuning>::ok(t);
}

} // namespace h3d
