#include "core/world/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace h3d {

void TerrainField::init(int cols, int rows, float cell_m, float height_scale, float water_level_m,
                        std::vector<float> heights_m, std::vector<std::uint8_t> material_ids) {
    cols_ = cols;
    rows_ = rows;
    cell_m_ = cell_m;
    height_scale_ = height_scale;
    water_level_m_ = water_level_m;
    heights_m_ = std::move(heights_m);
    material_ids_ = std::move(material_ids);
}

float TerrainField::cell_height(int cx, int cz) const {
    if (cols_ <= 0 || rows_ <= 0 || heights_m_.empty()) {
        return 0.0f;
    }
    cx = std::clamp(cx, 0, cols_ - 1);
    cz = std::clamp(cz, 0, rows_ - 1);
    return heights_m_[static_cast<std::size_t>(cz) * static_cast<std::size_t>(cols_) +
                      static_cast<std::size_t>(cx)];
}

std::uint8_t TerrainField::material_at(int cx, int cz) const {
    if (cols_ <= 0 || rows_ <= 0 || material_ids_.empty()) {
        return 0;
    }
    cx = std::clamp(cx, 0, cols_ - 1);
    cz = std::clamp(cz, 0, rows_ - 1);
    return material_ids_[static_cast<std::size_t>(cz) * static_cast<std::size_t>(cols_) +
                         static_cast<std::size_t>(cx)];
}

float TerrainField::height_at(float x, float z, bool clamp_water) const {
    if (cols_ <= 1 || rows_ <= 1 || heights_m_.empty()) {
        return 0.0f;
    }
    const float fx = std::clamp(x / cell_m_, 0.0f, static_cast<float>(cols_ - 1) - 0.001f);
    const float fz = std::clamp(z / cell_m_, 0.0f, static_cast<float>(rows_ - 1) - 0.001f);
    const int x0 = static_cast<int>(fx);
    const int z0 = static_cast<int>(fz);
    const float tx = fx - static_cast<float>(x0);
    const float tz = fz - static_cast<float>(z0);

    const float h00 = cell_height(x0, z0);
    const float h10 = cell_height(x0 + 1, z0);
    const float h01 = cell_height(x0, z0 + 1);
    const float h11 = cell_height(x0 + 1, z0 + 1);

    const float h0 = h00 * (1.0f - tx) + h10 * tx;
    const float h1 = h01 * (1.0f - tx) + h11 * tx;
    const float h = h0 * (1.0f - tz) + h1 * tz;
    return clamp_water ? std::max(h, water_level_m_) : h;
}

glm::vec3 TerrainField::normal_at(float x, float z) const {
    if (cols_ <= 1 || rows_ <= 1 || heights_m_.empty()) {
        return {0.0f, 1.0f, 0.0f};
    }
    const float d = cell_m_;
    const float hl = height_at(x - d, z, false);
    const float hr = height_at(x + d, z, false);
    const float hd = height_at(x, z - d, false);
    const float hu = height_at(x, z + d, false);
    return glm::normalize(glm::vec3(hl - hr, 2.0f * d, hd - hu));
}

bool TerrainField::is_water(float x, float z) const {
    return height_at(x, z, false) < water_level_m_;
}

} // namespace h3d
