#pragma once

#include <cstdint>
#include <glm/vec3.hpp>
#include <vector>

namespace h3d {

/// Pure CPU heightmap and material grid for terrain sampling and collision.
class TerrainField {
  public:
    void init(int cols, int rows, float cell_m, float height_scale, float water_level_m,
              std::vector<float> heights_m, std::vector<std::uint8_t> material_ids);

    int cols() const {
        return cols_;
    }
    int rows() const {
        return rows_;
    }
    float cell_m() const {
        return cell_m_;
    }
    float width_m() const {
        return static_cast<float>(cols_) * cell_m_;
    }
    float depth_m() const {
        return static_cast<float>(rows_) * cell_m_;
    }
    float height_scale() const {
        return height_scale_;
    }
    float water_level_m() const {
        return water_level_m_;
    }
    bool empty() const {
        return heights_m_.empty();
    }

    /// Bilinear terrain elevation in meters at world (x, z), clamped to water surface if
    /// `clamp_water`.
    float height_at(float x, float z, bool clamp_water = true) const;

    /// Raw height at grid cell (cx, cz), clamped to grid bounds.
    float cell_height(int cx, int cz) const;

    /// Material index at grid cell (cx, cz).
    std::uint8_t material_at(int cx, int cz) const;

    /// Surface normal estimated via central differences at world (x, z).
    glm::vec3 normal_at(float x, float z) const;

    bool is_water(float x, float z) const;

  private:
    int cols_ = 0;
    int rows_ = 0;
    float cell_m_ = 1.0f;
    float height_scale_ = 40.0f;
    float water_level_m_ = 0.0f;
    std::vector<float> heights_m_;
    std::vector<std::uint8_t> material_ids_;
};

} // namespace h3d
