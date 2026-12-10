#ifndef CORE_TEXTURE_H
#define CORE_TEXTURE_H

#include <stdexcept>
#include <utility>

#include "glad/glad.h"

namespace Sorender {

// 根据通道数选择内部格式与像素格式：1 为 R，3 为 RGB，4 为 RGBA。
// srgb 为 true 时使用 sRGB 格式，适用于颜色数据；法线和数据贴图应保持线性
inline void imageFormats(int channels, bool srgb, GLenum &internalFormat,
                         GLenum &format) {
    switch (channels) {
        case 1:
            internalFormat = GL_R8;
            format = GL_RED;
            return;
        case 3:
            internalFormat = srgb ? GL_SRGB8 : GL_RGB8;
            format = GL_RGB;
            return;
        case 4:
            internalFormat = srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8;
            format = GL_RGBA;
            return;
        default:
            throw std::invalid_argument("纹理仅支持 1、3、4 通道的图像");
    }
}

// 纹理对象的公共部分：所有权、绑定与默认过滤方式。
// 默认使用线性过滤且不生成 mipmap，因此未配合 Sampler 使用时也是完整纹理
template <GLenum Target>
class TextureObject {
public:
    TextureObject() {
        glGenTextures(1, &id_);
        bind();
        glTexParameteri(Target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(Target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    ~TextureObject() { reset(); }

    TextureObject(const TextureObject &) = delete;
    TextureObject &operator=(const TextureObject &) = delete;

    TextureObject(TextureObject &&other) noexcept
        : id_(std::exchange(other.id_, 0)) {}
    TextureObject &operator=(TextureObject &&other) noexcept {
        if (this != &other) {
            reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    [[nodiscard]] GLuint id() const noexcept { return id_; }

    void bind() const { glBindTexture(Target, id_); }

    void generateMipmap() const {
        bind();
        glGenerateMipmap(Target);
    }

    void reset() noexcept {
        if (id_ != 0) glDeleteTextures(1, &id_);
        id_ = 0;
    }

protected:
    GLuint id_ = 0;
};

}  // namespace Sorender

#endif  // CORE_TEXTURE_H
