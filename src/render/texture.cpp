#include "render/texture.hpp"

#include <stb_image.h>

namespace h3d {

Texture2D::~Texture2D() {
    destroy();
}

Texture2D::Texture2D(Texture2D&& other) noexcept
    : tex_(other.tex_), width_(other.width_), height_(other.height_) {
    other.tex_ = 0;
    other.width_ = 0;
    other.height_ = 0;
}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept {
    if (this != &other) {
        destroy();
        tex_ = other.tex_;
        width_ = other.width_;
        height_ = other.height_;
        other.tex_ = 0;
        other.width_ = 0;
        other.height_ = 0;
    }
    return *this;
}

void Texture2D::destroy() {
    if (tex_ != 0) {
        glDeleteTextures(1, &tex_);
        tex_ = 0;
    }
    width_ = 0;
    height_ = 0;
}

Result<Texture2D> Texture2D::from_png(const std::string& path, bool repeat_s, bool repeat_t) {
    int w = 0;
    int h = 0;
    int channels = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &channels, 4);
    if (data == nullptr) {
        return Result<Texture2D>::err("Failed to load texture '" + path +
                                      "': " + (stbi_failure_reason() ? stbi_failure_reason() : ""));
    }
    Texture2D tex = from_rgba(data, w, h, repeat_s, repeat_t);
    stbi_image_free(data);
    return Result<Texture2D>::ok(std::move(tex));
}

Texture2D Texture2D::from_rgba(const void* pixels, int width, int height, bool repeat_s,
                               bool repeat_t) {
    Texture2D out;
    if (width <= 0 || height <= 0) {
        return out;
    }

    glGenTextures(1, &out.tex_);
    glBindTexture(GL_TEXTURE_2D, out.tex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat_s ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat_t ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);

    out.width_ = width;
    out.height_ = height;
    return out;
}

void Texture2D::bind(GLenum unit) const {
    glActiveTexture(unit);
    glBindTexture(GL_TEXTURE_2D, tex_);
}

} // namespace h3d
