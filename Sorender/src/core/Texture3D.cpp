#include "core/Texture3D.h"

#include <stdexcept>

namespace Sorender {

Texture3D::Texture3D() {
    bind();
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
}

void Texture3D::upload(int width, int height, int depth, int channels,
                       std::span<const unsigned char> voxels, bool srgb) {
    GLenum internalFormat = GL_RGBA8;
    GLenum format = GL_RGBA;
    imageFormats(channels, srgb, internalFormat, format);

    const auto expected = static_cast<std::size_t>(width) *
                          static_cast<std::size_t>(height) *
                          static_cast<std::size_t>(depth) *
                          static_cast<std::size_t>(channels);
    if (voxels.size() != expected) {
        throw std::invalid_argument("Texture3D::upload: 数据大小与尺寸不一致");
    }

    bind();
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_3D, 0, static_cast<GLint>(internalFormat), width,
                 height, depth, 0, format, GL_UNSIGNED_BYTE, voxels.data());
    width_ = width;
    height_ = height;
    depth_ = depth;
}

}  // namespace Sorender
