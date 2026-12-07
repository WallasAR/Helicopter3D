#pragma once

#include "render/gl_api.hpp"
#include "render/mesh_gen.hpp"

#include <cstdint>

namespace h3d {

/// RAII GPU mesh owning VAO, VBO, and EBO for Vertex3D indexed geometry.
class Mesh {
  public:
    Mesh() = default;
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    static Mesh from_data(const MeshData& data);

    void draw() const;
    bool valid() const {
        return vao_ != 0 && index_count_ > 0;
    }
    std::uint32_t index_count() const {
        return index_count_;
    }

  private:
    void destroy();

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    std::uint32_t index_count_ = 0;
};

} // namespace h3d
