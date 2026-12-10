#include "core/Texture2D.h"

namespace Sorender {

void Texture2D::allocate(int width, int height, GLenum internalFormat,
                         GLenum format, GLenum type) {
    bind();
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFormat), width,
                 height, 0, format, type, nullptr);
    width_ = width;
    height_ = height;
}

void Texture2D::upload(const io::Image &image, bool srgb) {
    GLenum internalFormat = GL_RGBA8;
    GLenum format = GL_RGBA;
    imageFormats(image.channels, srgb, internalFormat, format);

    bind();
    // 每行字节数可能不是 4 的倍数，必须使用 1 字节对齐
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFormat),
                 image.width, image.height, 0, format, GL_UNSIGNED_BYTE,
                 image.pixels.data());
    width_ = image.width;
    height_ = image.height;
}

}  // namespace Sorender
