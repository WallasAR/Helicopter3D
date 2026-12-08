#include "render/mesh_gen.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <cmath>

namespace h3d::mesh_gen {

namespace {

void push_quad(MeshData& out, const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2,
               const glm::vec3& p3, const glm::vec3& normal, const glm::vec3& color,
               glm::vec2 uv_scale = glm::vec2(1.0f)) {
    const auto base = static_cast<std::uint16_t>(out.vertices.size());
    out.vertices.push_back({p0, normal, {0.0f, 0.0f}, color});
    out.vertices.push_back({p1, normal, {uv_scale.x, 0.0f}, color});
    out.vertices.push_back({p2, normal, {uv_scale.x, uv_scale.y}, color});
    out.vertices.push_back({p3, normal, {0.0f, uv_scale.y}, color});

    out.indices.push_back(base);
    out.indices.push_back(static_cast<std::uint16_t>(base + 1));
    out.indices.push_back(static_cast<std::uint16_t>(base + 2));
    out.indices.push_back(base);
    out.indices.push_back(static_cast<std::uint16_t>(base + 2));
    out.indices.push_back(static_cast<std::uint16_t>(base + 3));
}

void push_cap_fan(MeshData& out, float y, float radius, int segments, bool top,
                  const glm::vec3& color) {
    const glm::vec3 normal(0.0f, top ? 1.0f : -1.0f, 0.0f);
    const auto center_idx = static_cast<std::uint16_t>(out.vertices.size());
    out.vertices.push_back({{0.0f, y, 0.0f}, normal, {0.5f, 0.5f}, color});

    const float two_pi = glm::two_pi<float>();
    for (int i = 0; i <= segments; ++i) {
        const float angle = two_pi * static_cast<float>(i) / static_cast<float>(segments);
        const float cx = std::cos(angle);
        const float cz = std::sin(angle);
        out.vertices.push_back(
            {{radius * cx, y, radius * cz}, normal, {0.5f + 0.5f * cx, 0.5f + 0.5f * cz}, color});
    }

    for (int i = 0; i < segments; ++i) {
        const auto i1 = static_cast<std::uint16_t>(center_idx + 1 + i);
        const auto i2 = static_cast<std::uint16_t>(center_idx + 2 + i);
        if (top) {
            out.indices.push_back(center_idx);
            out.indices.push_back(i1);
            out.indices.push_back(i2);
        } else {
            out.indices.push_back(center_idx);
            out.indices.push_back(i2);
            out.indices.push_back(i1);
        }
    }
}

} // namespace

MeshData make_box(glm::vec3 size, glm::vec3 color) {
    MeshData out;
    out.vertices.reserve(24);
    out.indices.reserve(36);

    const glm::vec3 h = size * 0.5f;
    // +Z front
    push_quad(out, {-h.x, -h.y, h.z}, {h.x, -h.y, h.z}, {h.x, h.y, h.z}, {-h.x, h.y, h.z},
              {0.0f, 0.0f, 1.0f}, color);
    // -Z back
    push_quad(out, {h.x, -h.y, -h.z}, {-h.x, -h.y, -h.z}, {-h.x, h.y, -h.z}, {h.x, h.y, -h.z},
              {0.0f, 0.0f, -1.0f}, color);
    // +X right
    push_quad(out, {h.x, -h.y, h.z}, {h.x, -h.y, -h.z}, {h.x, h.y, -h.z}, {h.x, h.y, h.z},
              {1.0f, 0.0f, 0.0f}, color);
    // -X left
    push_quad(out, {-h.x, -h.y, -h.z}, {-h.x, -h.y, h.z}, {-h.x, h.y, h.z}, {-h.x, h.y, -h.z},
              {-1.0f, 0.0f, 0.0f}, color);
    // +Y top
    push_quad(out, {-h.x, h.y, h.z}, {h.x, h.y, h.z}, {h.x, h.y, -h.z}, {-h.x, h.y, -h.z},
              {0.0f, 1.0f, 0.0f}, color);
    // -Y bottom
    push_quad(out, {-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, -h.y, h.z}, {-h.x, -h.y, h.z},
              {0.0f, -1.0f, 0.0f}, color);

    return out;
}

MeshData make_cylinder(float radius_bottom, float radius_top, float height, int segments,
                       glm::vec3 color, bool cap_ends) {
    segments = std::clamp(segments, 6, 32);
    MeshData out;

    const float half_h = height * 0.5f;
    const float two_pi = glm::two_pi<float>();
    const float dr = radius_bottom - radius_top;
    const float slope_len = std::hypot(height, dr);
    const float ny = (slope_len > 1e-6f) ? (dr / slope_len) : 0.0f;
    const float nr = (slope_len > 1e-6f) ? (height / slope_len) : 1.0f;

    const auto side_base = static_cast<std::uint16_t>(out.vertices.size());
    for (int i = 0; i <= segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float angle = u * two_pi;
        const float cx = std::cos(angle);
        const float cz = std::sin(angle);
        const glm::vec3 n = glm::normalize(glm::vec3(nr * cx, ny, nr * cz));

        out.vertices.push_back(
            {{radius_bottom * cx, -half_h, radius_bottom * cz}, n, {u, 0.0f}, color});
        out.vertices.push_back({{radius_top * cx, half_h, radius_top * cz}, n, {u, 1.0f}, color});
    }

    for (int i = 0; i < segments; ++i) {
        const auto b0 = static_cast<std::uint16_t>(side_base + i * 2);
        const auto t0 = static_cast<std::uint16_t>(b0 + 1);
        const auto b1 = static_cast<std::uint16_t>(b0 + 2);
        const auto t1 = static_cast<std::uint16_t>(b0 + 3);

        out.indices.push_back(b0);
        out.indices.push_back(t0);
        out.indices.push_back(t1);

        out.indices.push_back(b0);
        out.indices.push_back(t1);
        out.indices.push_back(b1);
    }

    if (cap_ends) {
        if (radius_bottom > 1e-5f) {
            push_cap_fan(out, -half_h, radius_bottom, segments, false, color);
        }
        if (radius_top > 1e-5f) {
            push_cap_fan(out, half_h, radius_top, segments, true, color);
        }
    }

    return out;
}

MeshData make_cone(float radius, float height, int segments, glm::vec3 color) {
    return make_cylinder(radius, 0.0f, height, segments, color, true);
}

MeshData make_sphere(float radius, int slices, int stacks, glm::vec3 color) {
    slices = std::clamp(slices, 6, 32);
    stacks = std::clamp(stacks, 4, 24);
    MeshData out;

    const float pi = glm::pi<float>();
    const float two_pi = glm::two_pi<float>();

    for (int y = 0; y <= stacks; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(stacks);
        const float phi = v * pi;
        const float sin_phi = std::sin(phi);
        const float cos_phi = std::cos(phi);

        for (int x = 0; x <= slices; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(slices);
            const float theta = u * two_pi;
            const float nx = sin_phi * std::cos(theta);
            const float ny = cos_phi;
            const float nz = sin_phi * std::sin(theta);

            out.vertices.push_back(
                {{radius * nx, radius * ny, radius * nz}, {nx, ny, nz}, {u, v}, color});
        }
    }

    const int stride = slices + 1;
    for (int y = 0; y < stacks; ++y) {
        for (int x = 0; x < slices; ++x) {
            const auto i0 = static_cast<std::uint16_t>(y * stride + x);
            const auto i1 = static_cast<std::uint16_t>(i0 + 1);
            const auto i2 = static_cast<std::uint16_t>((y + 1) * stride + x);
            const auto i3 = static_cast<std::uint16_t>(i2 + 1);

            if (y != 0) {
                out.indices.push_back(i0);
                out.indices.push_back(i1);
                out.indices.push_back(i2);
            }
            if (y != stacks - 1) {
                out.indices.push_back(i1);
                out.indices.push_back(i3);
                out.indices.push_back(i2);
            }
        }
    }

    return out;
}

MeshData make_plane(float width, float depth, int tiles_x, int tiles_z, glm::vec3 color) {
    tiles_x = std::max(1, tiles_x);
    tiles_z = std::max(1, tiles_z);
    MeshData out;

    const float half_w = width * 0.5f;
    const float half_d = depth * 0.5f;
    const float step_x = width / static_cast<float>(tiles_x);
    const float step_z = depth / static_cast<float>(tiles_z);

    for (int z = 0; z < tiles_z; ++z) {
        for (int x = 0; x < tiles_x; ++x) {
            const float x0 = -half_w + static_cast<float>(x) * step_x;
            const float x1 = x0 + step_x;
            const float z0 = -half_d + static_cast<float>(z) * step_z;
            const float z1 = z0 + step_z;

            push_quad(out, {x0, 0.0f, z1}, {x1, 0.0f, z1}, {x1, 0.0f, z0}, {x0, 0.0f, z0},
                      {0.0f, 1.0f, 0.0f}, color);
        }
    }

    return out;
}

void append_transformed(MeshData& dst, const MeshData& part, const glm::mat4& xf,
                        glm::vec4 uv_rect) {
    const auto base_idx = static_cast<std::uint16_t>(dst.vertices.size());
    const glm::mat3 normal_mat = glm::transpose(glm::inverse(glm::mat3(xf)));
    const glm::vec2 uv_min(uv_rect.x, uv_rect.y);
    const glm::vec2 uv_span(uv_rect.z - uv_rect.x, uv_rect.w - uv_rect.y);

    dst.vertices.reserve(dst.vertices.size() + part.vertices.size());
    for (const auto& v : part.vertices) {
        Vertex3D out_v = v;
        out_v.pos = glm::vec3(xf * glm::vec4(v.pos, 1.0f));
        const glm::vec3 n = normal_mat * v.normal;
        const float n_len = glm::length(n);
        out_v.normal = (n_len > 1e-6f) ? (n / n_len) : glm::vec3(0.0f, 1.0f, 0.0f);
        out_v.uv = uv_min + v.uv * uv_span;
        dst.vertices.push_back(out_v);
    }

    dst.indices.reserve(dst.indices.size() + part.indices.size());
    for (const auto idx : part.indices) {
        dst.indices.push_back(static_cast<std::uint16_t>(base_idx + idx));
    }
}

} // namespace h3d::mesh_gen
