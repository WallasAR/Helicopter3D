#pragma once

#include "content/map_loader.hpp"
#include "core/meta/profile.hpp"
#include "core/mission/mission.hpp"
#include "core/result.hpp"

#include <string>
#include <vector>

namespace h3d {

/// Converts map data definitions into core `MissionSystem` inputs at map load time.
Result<void> build_mission_inputs(const MapData& map, std::vector<MissionObjectiveInput>& out_objs,
                                  std::vector<MissionCheckpointInput>& out_cps);

/// Serializes and deserializes `PlayerProfile` to/from JSON.
std::string serialize_profile_json(const PlayerProfile& profile);
Result<PlayerProfile> deserialize_profile_json(const std::string& json_text);

/// Saves and loads `PlayerProfile` at `file_path` (missing file yields default profile cleanly).
Result<void> save_profile_file(const std::string& file_path, const PlayerProfile& profile);
Result<PlayerProfile> load_profile_file(const std::string& file_path);

} // namespace h3d
