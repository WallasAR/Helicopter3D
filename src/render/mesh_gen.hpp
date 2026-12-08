#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <vector>

namespace h3d {

struct Vertex3D {
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    glm::vec3 color{1.0f};
};

struct MeshData {
    std::vector<Vertex3D> vertices;
    std::vector<std::uint16_t> indices;
};

namespace mesh_gen {

/// Generates a flat-shaded box centered at origin with given dimensions and vertex tint.
MeshData make_box(glm::vec3 size, glm::vec3 color = glm::vec3(1.0f));

/// Generates a Y-axis cylinder centered at origin (segments clamped to 6..32, default 10).
MeshData make_cylinder(float radius_bottom, float radius_top, float height, int segments = 10,
                       glm::vec3 color = glm::vec3(1.0f), bool cap_ends = true);

/// Generates a Y-axis cone centered at origin (segments clamped to 6..32, default 10).
MeshData make_cone(float radius, float height, int segments = 10,
                   glm::vec3 color = glm::vec3(1.0f));

/// Generates a low-poly UV sphere centered at origin (default 10 slices x 8 stacks).
MeshData make_sphere(float radius, int slices = 10, int stacks = 8,
                     glm::vec3 color = glm::vec3(1.0f));

/// Generates a subdivided ground plane on XZ centered at origin.
MeshData make_plane(float width, float depth, int tiles_x = 1, int tiles_z = 1,
                    glm::vec3 color = glm::vec3(1.0f));

/// Appends `part` transformed by `xf` into `dst`, remapping UVs into `uv_rect` (u0, v0, u1, v1).
void append_transformed(MeshData& dst, const MeshData& part, const glm::mat4& xf,
                        glm::vec4 uv_rect = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));

} // namespace mesh_gen

} // namespace h3d
