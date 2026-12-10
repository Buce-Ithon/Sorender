#ifndef CORE_TEXTURE2D_H
#define CORE_TEXTURE2D_H

#include <utility>

#include "glad/glad.h"
#include "core/Image.h"
#include "core/Texture.h"

namespace Sorender {

class Texture2D : public TextureObject<GL_TEXTURE_2D> {
public:
    Texture2D() = default;

    Texture2D(Texture2D &&other) noexcept
        : TextureObject(std::move(other)),
          width_(std::exchange(other.width_, 0)),
          height_(std::exchange(other.height_, 0)) {}
    Texture2D &operator=(Texture2D &&other) noexcept {
        if (this != &other) {
            TextureObject::operator=(std::move(other));
            width_ = std::exchange(other.width_, 0);
            height_ = std::exchange(other.height_, 0);
        }
        return *this;
    }

    [[nodiscard]] int width() const noexcept { return width_; }
    [[nodiscard]] int height() const noexcept { return height_; }

    // 分配未初始化的存储，常用于渲染目标
    void allocate(int width, int height, GLenum internalFormat, GLenum format,
                  GLenum type);

    // 上传 8 位图像，通道数决定格式（见 imageFormats）
    void upload(const io::Image &image, bool srgb = false);

private:
    int width_ = 0;
    int height_ = 0;
};

}  // namespace Sorender

#endif  // CORE_TEXTURE2D_H
