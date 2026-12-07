#pragma once

#include "core/result.hpp"
#include "render/gl_api.hpp"

namespace h3d {

/// RAII 320x180 (or arbitrary fixed-size) offscreen RGBA8 + Depth24 framebuffer with GL_NEAREST.
class Framebuffer {
  public:
    Framebuffer() = default;
    ~Framebuffer();

    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    Framebuffer(Framebuffer&& other) noexcept;
    Framebuffer& operator=(Framebuffer&& other) noexcept;

    Result<void> create(int width, int height);
    void destroy();

    void bind() const;
    static void bind_default();

    void bind_color_texture(GLenum unit = GL_TEXTURE0) const;

    int width() const {
        return width_;
    }
    int height() const {
        return height_;
    }
    bool valid() const {
        return fbo_ != 0;
    }

  private:
    GLuint fbo_ = 0;
    GLuint color_tex_ = 0;
    GLuint depth_rbo_ = 0;
    int width_ = 0;
    int height_ = 0;
};

} // namespace h3d
