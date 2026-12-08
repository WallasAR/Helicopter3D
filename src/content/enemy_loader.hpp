#pragma once

#include "content/map_loader.hpp"
#include "core/combat/combat.hpp"
#include "core/result.hpp"

#include <optional>
#include <string>
#include <vector>

namespace h3d {

/// Loads enemy specs from `assets/data/enemies.json` with strict field validation.
Result<EnemySpecTable> load_enemy_specs(const std::string& json_path);

/// Maps JSON enemy type strings (`turret`, `aa_tank`, `drone`) to `EnemyType`.
std::optional<EnemyType> parse_enemy_type(const std::string& name);

/// Converts map enemy spawn definitions into core `EnemySpawnInput` entries at map load time.
Result<std::vector<EnemySpawnInput>> build_enemy_spawns(const std::vector<EnemySpawnDef>& defs);

} // namespace h3d
