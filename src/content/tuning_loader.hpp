#pragma once

#include "core/flight/tuning.hpp"
#include "core/result.hpp"

#include <string>

namespace h3d {

/// Loads helicopter flight tuning parameters from a JSON file (e.g. data/tuning.json).
Result<FlightTuning> load_flight_tuning(const std::string& json_path);

} // namespace h3d
