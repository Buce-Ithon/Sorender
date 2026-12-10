#include "core/TextureCube.h"

#include <stdexcept>

namespace Sorender {

TextureCube::TextureCube() {
    bind();
    // 立方体采样不依赖环绕，统一使用边缘钳制，避免面边界出现接缝
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
}

void TextureCube::upload(const std::array<io::Image, 6> &faces, bool srgb) {
    const io::Image &first = faces[0];
    if (first.width != first.height) {
        throw std::invalid_argument("TextureCube: 每个面必须是正方形");
    }
    for (const io::Image &face : faces) {
        if (face.width != first.width || face.height != first.height ||
            face.channels != first.channels) {
            throw std::invalid_argument("TextureCube: 各面的尺寸与通道数必须一致");
        }
    }

    GLenum internalFormat = GL_RGBA8;
    GLenum format = GL_RGBA;
    imageFormats(first.channels, srgb, internalFormat, format);

    bind();
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (GLenum i = 0; i < 6; ++i) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0,
                     static_cast<GLint>(internalFormat), first.width,
                     first.height, 0, format, GL_UNSIGNED_BYTE,
                     faces[i].pixels.data());
    }
    size_ = first.width;
}

}  // namespace Sorender
