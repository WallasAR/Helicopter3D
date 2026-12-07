#include "render/shader.hpp"

#include "content/asset_path.hpp"

#include <glm/gtc/type_ptr.hpp>
#include <vector>

namespace h3d {

namespace {

/// Adapts `#version 300 es` shaders to `#version 330 core` when running on Desktop OpenGL 3.3.
std::string adapt_glsl_source(const std::string& source) {
#ifdef __EMSCRIPTEN__
    return source;
#else
    std::string out;
    out.reserve(source.size() + 32);
    out += "#version 330 core\n";

    std::size_t pos = 0;
    while (pos < source.size()) {
        std::size_t end = source.find('\n', pos);
        if (end == std::string::npos) {
            end = source.size();
        }
        std::string line = source.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        // Strip ES-specific version and default float precision qualifiers for desktop GL 3.3 Core.
        const bool is_es_version = line.rfind("#version", 0) == 0;
        const bool is_precision = line.rfind("precision ", 0) == 0;
        if (!is_es_version && !is_precision) {
            out += line;
            out.push_back('\n');
        }
        pos = end + 1;
    }
    return out;
#endif
}

Result<GLuint> compile_stage(GLenum stage, const std::string& source, const std::string& label) {
    const std::string adapted = adapt_glsl_source(source);
    const char* src_ptr = adapted.c_str();

    GLuint shader = glCreateShader(stage);
    if (shader == 0) {
        return Result<GLuint>::err("glCreateShader failed for " + label);
    }

    glShaderSource(shader, 1, &src_ptr, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        GLint log_len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_len);
        std::string log(static_cast<std::size_t>(log_len > 0 ? log_len : 1), '\0');
        glGetShaderInfoLog(shader, log_len, nullptr, log.data());
        glDeleteShader(shader);
        const char* stage_name = (stage == GL_VERTEX_SHADER) ? "vertex" : "fragment";
        return Result<GLuint>::err("Shader compile error (" + label + " " + stage_name +
                                   "): " + log);
    }
    return Result<GLuint>::ok(shader);
}

} // namespace

ShaderProgram::~ShaderProgram() {
    destroy();
}

ShaderProgram::ShaderProgram(ShaderProgram&& other) noexcept : program_(other.program_) {
    other.program_ = 0;
}

ShaderProgram& ShaderProgram::operator=(ShaderProgram&& other) noexcept {
    if (this != &other) {
        destroy();
        program_ = other.program_;
        other.program_ = 0;
    }
    return *this;
}

void ShaderProgram::destroy() {
    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
}

Result<ShaderProgram> ShaderProgram::from_files(const std::string& vert_path,
                                                const std::string& frag_path) {
    auto vert_res = read_text_file(vert_path);
    if (vert_res.is_err()) {
        return Result<ShaderProgram>::err(vert_res.error().message);
    }
    auto frag_res = read_text_file(frag_path);
    if (frag_res.is_err()) {
        return Result<ShaderProgram>::err(frag_res.error().message);
    }
    return from_sources(vert_res.value(), frag_res.value(), vert_path + " + " + frag_path);
}

Result<ShaderProgram> ShaderProgram::from_sources(const std::string& vert_src,
                                                  const std::string& frag_src,
                                                  const std::string& label) {
    auto vert = compile_stage(GL_VERTEX_SHADER, vert_src, label);
    if (vert.is_err()) {
        return Result<ShaderProgram>::err(vert.error().message);
    }
    auto frag = compile_stage(GL_FRAGMENT_SHADER, frag_src, label);
    if (frag.is_err()) {
        glDeleteShader(vert.value());
        return Result<ShaderProgram>::err(frag.error().message);
    }

    GLuint prog = glCreateProgram();
    if (prog == 0) {
        glDeleteShader(vert.value());
        glDeleteShader(frag.value());
        return Result<ShaderProgram>::err("glCreateProgram failed for " + label);
    }

    glAttachShader(prog, vert.value());
    glAttachShader(prog, frag.value());
    glLinkProgram(prog);

    glDeleteShader(vert.value());
    glDeleteShader(frag.value());

    GLint linked = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLint log_len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &log_len);
        std::string log(static_cast<std::size_t>(log_len > 0 ? log_len : 1), '\0');
        glGetProgramInfoLog(prog, log_len, nullptr, log.data());
        glDeleteProgram(prog);
        return Result<ShaderProgram>::err("Shader link error (" + label + "): " + log);
    }

    return Result<ShaderProgram>::ok(ShaderProgram(prog));
}

void ShaderProgram::bind() const {
    glUseProgram(program_);
}

void ShaderProgram::set_int(const char* name, int value) const {
    const GLint loc = glGetUniformLocation(program_, name);
    if (loc >= 0) {
        glUniform1i(loc, value);
    }
}

void ShaderProgram::set_float(const char* name, float value) const {
    const GLint loc = glGetUniformLocation(program_, name);
    if (loc >= 0) {
        glUniform1f(loc, value);
    }
}

void ShaderProgram::set_vec2(const char* name, const glm::vec2& value) const {
    const GLint loc = glGetUniformLocation(program_, name);
    if (loc >= 0) {
        glUniform2fv(loc, 1, glm::value_ptr(value));
    }
}

void ShaderProgram::set_vec3(const char* name, const glm::vec3& value) const {
    const GLint loc = glGetUniformLocation(program_, name);
    if (loc >= 0) {
        glUniform3fv(loc, 1, glm::value_ptr(value));
    }
}

void ShaderProgram::set_vec4(const char* name, const glm::vec4& value) const {
    const GLint loc = glGetUniformLocation(program_, name);
    if (loc >= 0) {
        glUniform4fv(loc, 1, glm::value_ptr(value));
    }
}

void ShaderProgram::set_mat4(const char* name, const glm::mat4& value) const {
    const GLint loc = glGetUniformLocation(program_, name);
    if (loc >= 0) {
        glUniformMatrix4fv(loc, 1, GL_FALSE, glm::value_ptr(value));
    }
}

} // namespace h3d
