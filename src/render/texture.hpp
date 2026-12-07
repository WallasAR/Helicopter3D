#pragma once

#include "core/result.hpp"
#include "render/gl_api.hpp"

#include <string>

namespace h3d {

/// RAII 2D RGBA texture forced to GL_NEAREST filtering without mipmaps for pixel art.
class Texture2D {
  public:
    Texture2D() = default;
    ~Texture2D();

    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;

    Texture2D(Texture2D&& other) noexcept;
    Texture2D& operator=(Texture2D&& other) noexcept;

    static Result<Texture2D> from_png(const std::string& path, bool repeat_s = false,
                                      bool repeat_t = false);
    static Texture2D from_rgba(const void* pixels, int width, int height, bool repeat_s = false,
                               bool repeat_t = false);

    void bind(GLenum unit = GL_TEXTURE0) const;

    int width() const {
        return width_;
    }
    int height() const {
        return height_;
    }
    bool valid() const {
        return tex_ != 0;
    }

  private:
    void destroy();

    GLuint tex_ = 0;
    int width_ = 0;
    int height_ = 0;
};

} // namespace h3d
