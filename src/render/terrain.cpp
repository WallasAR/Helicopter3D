#include "render/terrain.hpp"

#include "content/asset_path.hpp"
#include "content/atlas_loader.hpp"
#include "render/mesh_gen.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace h3d {

namespace {

struct FrustumPlanes {
    glm::vec4 planes[6];
};

FrustumPlanes extract_frustum(const glm::mat4& vp) {
    FrustumPlanes f{};
    // Left, Right, Bottom, Top, Near, Far (column-major GLM access: vp[col][row])
    for (int i = 0; i < 4; ++i) {
        f.planes[0][i] = vp[i][3] + vp[i][0];
        f.planes[1][i] = vp[i][3] - vp[i][0];
        f.planes[2][i] = vp[i][3] + vp[i][1];
        f.planes[3][i] = vp[i][3] - vp[i][1];
        f.planes[4][i] = vp[i][3] + vp[i][2];
        f.planes[5][i] = vp[i][3] - vp[i][2];
    }
    for (int p = 0; p < 6; ++p) {
        const float len = glm::length(glm::vec3(f.planes[p]));
        if (len > 1e-6f) {
            f.planes[p] /= len;
        }
    }
    return f;
}

bool aabb_in_frustum(const FrustumPlanes& f, const glm::vec3& bmin, const glm::vec3& bmax) {
    for (int p = 0; p < 6; ++p) {
        const glm::vec3 n(f.planes[p]);
        const glm::vec3 pos_v(n.x >= 0.0f ? bmax.x : bmin.x, n.y >= 0.0f ? bmax.y : bmin.y,
                              n.z >= 0.0f ? bmax.z : bmin.z);
        if (glm::dot(n, pos_v) + f.planes[p].w < 0.0f) {
            return false;
        }
    }
    return true;
}

} // namespace

Result<void> TerrainRenderer::init(const std::string& assets_dir) {
    world_atlas_tex_ = Texture2D{};
    auto tex_res = Texture2D::from_png(assets_dir + "/textures/world_atlas.png");
    if (tex_res.is_err()) {
        return Result<void>::err(tex_res.error().message);
    }
    world_atlas_tex_ = std::move(tex_res.value());
    initialized_ = true;
    return Result<void>::ok();
}

Result<void> TerrainRenderer::build_from_map(const MapData& map, const std::string& assets_dir) {
    if (!initialized_) {
        auto init_res = init(assets_dir);
        if (init_res.is_err()) {
            return init_res;
        }
    }

    const std::string atlas_json_path = assets_dir + "/" + map.terrain_atlas;
    auto atlas_res = SpriteAtlas::from_json_file(atlas_json_path);
    if (atlas_res.is_err()) {
        return Result<void>::err(atlas_res.error().message);
    }
    const SpriteAtlas& atlas = atlas_res.value();

    auto json_txt = read_text_file(atlas_json_path);
    if (json_txt.is_err()) {
        return Result<void>::err(json_txt.error().message);
    }
    const nlohmann::json root = nlohmann::json::parse(json_txt.value(), nullptr, false);
    if (root.is_discarded() || !root.contains("terrain_materials")) {
        return Result<void>::err("world_atlas: missing terrain_materials");
    }

    std::array<glm::vec4, 256> mat_uvs{};
    std::array<bool, 256> is_water_mat{};
    for (auto it = root["terrain_materials"].begin(); it != root["terrain_materials"].end(); ++it) {
        const int id = std::stoi(it.key());
        const std::string tile_name = it.value().get<std::string>();
        if (id >= 0 && id < 256) {
            mat_uvs[static_cast<std::size_t>(id)] = atlas.uv_rect_named(tile_name, 0.5f);
            is_water_mat[static_cast<std::size_t>(id)] =
                (tile_name == "water" || tile_name == "water_deep");
        }
    }

    chunks_.clear();
    const TerrainField& tf = map.terrain;
    const int cells_x = std::max(1, tf.cols() - 1);
    const int cells_z = std::max(1, tf.rows() - 1);
    const float cell_m = tf.cell_m();
    const float water_y = tf.water_level_m();

    const int chunk_cols = (cells_x + kChunkSize - 1) / kChunkSize;
    const int chunk_rows = (cells_z + kChunkSize - 1) / kChunkSize;
    chunks_.reserve(static_cast<std::size_t>(chunk_cols * chunk_rows));

    for (int cz_blk = 0; cz_blk < chunk_rows; ++cz_blk) {
        for (int cx_blk = 0; cx_blk < chunk_cols; ++cx_blk) {
            const int x_start = cx_blk * kChunkSize;
            const int z_start = cz_blk * kChunkSize;
            const int x_end = std::min(cells_x, x_start + kChunkSize);
            const int z_end = std::min(cells_z, z_start + kChunkSize);

            MeshData md;
            const std::size_t cell_count =
                static_cast<std::size_t>((x_end - x_start) * (z_end - z_start));
            md.vertices.reserve(cell_count * 4);
            md.indices.reserve(cell_count * 6);

            float min_y = 1e9f;
            float max_y = -1e9f;

            for (int z = z_start; z < z_end; ++z) {
                for (int x = x_start; x < x_end; ++x) {
                    const std::uint8_t mat_id = tf.material_at(x, z);
                    const glm::vec4 uv = mat_uvs[mat_id];
                    const bool flat_water = is_water_mat[mat_id];

                    auto sample_y = [&](int gx, int gz) {
                        const float raw = tf.cell_height(gx, gz);
                        return flat_water ? water_y : std::max(raw, water_y - 0.15f);
                    };

                    const float y00 = sample_y(x, z);
                    const float y10 = sample_y(x + 1, z);
                    const float y01 = sample_y(x, z + 1);
                    const float y11 = sample_y(x + 1, z + 1);

                    min_y = std::min({min_y, y00, y10, y01, y11});
                    max_y = std::max({max_y, y00, y10, y01, y11});

                    const float wx0 = static_cast<float>(x) * cell_m;
                    const float wx1 = static_cast<float>(x + 1) * cell_m;
                    const float wz0 = static_cast<float>(z) * cell_m;
                    const float wz1 = static_cast<float>(z + 1) * cell_m;

                    const glm::vec3 n00 =
                        flat_water ? glm::vec3(0.0f, 1.0f, 0.0f) : tf.normal_at(wx0, wz0);
                    const glm::vec3 n10 =
                        flat_water ? glm::vec3(0.0f, 1.0f, 0.0f) : tf.normal_at(wx1, wz0);
                    const glm::vec3 n01 =
                        flat_water ? glm::vec3(0.0f, 1.0f, 0.0f) : tf.normal_at(wx0, wz1);
                    const glm::vec3 n11 =
                        flat_water ? glm::vec3(0.0f, 1.0f, 0.0f) : tf.normal_at(wx1, wz1);

                    const auto base = static_cast<std::uint16_t>(md.vertices.size());
                    const glm::vec3 white(1.0f);
                    // Winding order +Y CCW: (x0,z1) -> (x1,z1) -> (x1,z0) -> (x0,z0)
                    md.vertices.push_back({{wx0, y01, wz1}, n01, {uv.x, uv.w}, white});
                    md.vertices.push_back({{wx1, y11, wz1}, n11, {uv.z, uv.w}, white});
                    md.vertices.push_back({{wx1, y10, wz0}, n10, {uv.z, uv.y}, white});
                    md.vertices.push_back({{wx0, y00, wz0}, n00, {uv.x, uv.y}, white});

                    md.indices.push_back(base);
                    md.indices.push_back(static_cast<std::uint16_t>(base + 1));
                    md.indices.push_back(static_cast<std::uint16_t>(base + 2));
                    md.indices.push_back(base);
                    md.indices.push_back(static_cast<std::uint16_t>(base + 2));
                    md.indices.push_back(static_cast<std::uint16_t>(base + 3));
                }
            }

            Chunk ch;
            ch.mesh = Mesh::from_data(md);
            ch.min_bound = {static_cast<float>(x_start) * cell_m, min_y - 0.5f,
                            static_cast<float>(z_start) * cell_m};
            ch.max_bound = {static_cast<float>(x_end) * cell_m, max_y + 0.5f,
                            static_cast<float>(z_end) * cell_m};
            chunks_.push_back(std::move(ch));
        }
    }

    return Result<void>::ok();
}

void TerrainRenderer::shutdown() {
    chunks_.clear();
    world_atlas_tex_ = Texture2D{};
    last_visible_chunks_ = 0;
    initialized_ = false;
}

void TerrainRenderer::draw(const ShaderProgram& cel_shader, const glm::mat4& view,
                           const glm::mat4& proj, const glm::vec3& cam_pos, float fog_far,
                           int& out_draw_calls) const {
    if (!initialized_ || chunks_.empty()) {
        last_visible_chunks_ = 0;
        return;
    }

    const FrustumPlanes frustum = extract_frustum(proj * view);
    const float max_dist_sq = (fog_far + 36.0f) * (fog_far + 36.0f);

    world_atlas_tex_.bind(GL_TEXTURE0);
    cel_shader.set_int("u_tex", 0);
    cel_shader.set_int("u_use_texture", 1);
    cel_shader.set_mat4("u_model", glm::mat4(1.0f));

    int visible = 0;
    for (const auto& ch : chunks_) {
        const glm::vec3 center = (ch.min_bound + ch.max_bound) * 0.5f;
        const float dx = center.x - cam_pos.x;
        const float dz = center.z - cam_pos.z;
        if (dx * dx + dz * dz > max_dist_sq) {
            continue;
        }
        if (!aabb_in_frustum(frustum, ch.min_bound, ch.max_bound)) {
            continue;
        }
        ch.mesh.draw();
        ++visible;
        ++out_draw_calls;
    }
    last_visible_chunks_ = visible;
}

} // namespace h3d
