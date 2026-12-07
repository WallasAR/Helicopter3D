#pragma once

#include "core/result.hpp"
#include "render/gl_api.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <string>

namespace h3d {

/// RAII wrapper for an OpenGL ES 3.0 / GL 3.3 Core shader program.
class ShaderProgram {
  public:
    ShaderProgram() = default;
    ~ShaderProgram();

    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram& operator=(const ShaderProgram&) = delete;

    ShaderProgram(ShaderProgram&& other) noexcept;
    ShaderProgram& operator=(ShaderProgram&& other) noexcept;

    /// Loads vertex and fragment GLSL ES 3.00 source files from disk/assets and links them.
    static Result<ShaderProgram> from_files(const std::string& vert_path,
                                            const std::string& frag_path);

    /// Compiles and links vertex and fragment GLSL ES 3.00 source strings.
    static Result<ShaderProgram> from_sources(const std::string& vert_src,
                                              const std::string& frag_src,
                                              const std::string& label = "shader");

    void bind() const;
    void set_int(const char* name, int value) const;
    void set_float(const char* name, float value) const;
    void set_vec2(const char* name, const glm::vec2& value) const;
    void set_vec3(const char* name, const glm::vec3& value) const;
    void set_vec4(const char* name, const glm::vec4& value) const;
    void set_mat4(const char* name, const glm::mat4& value) const;

    GLuint id() const {
        return program_;
    }
    bool valid() const {
        return program_ != 0;
    }

  private:
    explicit ShaderProgram(GLuint program) : program_(program) {}
    void destroy();

    GLuint program_ = 0;
};

} // namespace h3d
