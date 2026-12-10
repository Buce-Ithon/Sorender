#ifndef CORE_TEXTURE3D_H
#define CORE_TEXTURE3D_H

#include <cstddef>
#include <span>
#include <utility>

#include "glad/glad.h"
#include "core/Texture.h"

namespace Sorender {

// 3D 纹理，用于体积数据（如医学影像、体积雾）。采样坐标为 vec3，使用 sampler3D
class Texture3D : public TextureObject<GL_TEXTURE_3D> {
public:
    Texture3D();

    Texture3D(Texture3D &&other) noexcept
        : TextureObject(std::move(other)),
          width_(std::exchange(other.width_, 0)),
          height_(std::exchange(other.height_, 0)),
          depth_(std::exchange(other.depth_, 0)) {}
    Texture3D &operator=(Texture3D &&other) noexcept {
        if (this != &other) {
            TextureObject::operator=(std::move(other));
            width_ = std::exchange(other.width_, 0);
            height_ = std::exchange(other.height_, 0);
            depth_ = std::exchange(other.depth_, 0);
        }
        return *this;
    }

    // 上传 8 位体数据。排列顺序为 x 优先、其次 y、最后 z，每个体素占 channels 个字节。
    // 数据大小与尺寸不一致时抛出异常
    void upload(int width, int height, int depth, int channels,
                std::span<const unsigned char> voxels, bool srgb = false);

    [[nodiscard]] int width() const noexcept { return width_; }
    [[nodiscard]] int height() const noexcept { return height_; }
    [[nodiscard]] int depth() const noexcept { return depth_; }

private:
    int width_ = 0;
    int height_ = 0;
    int depth_ = 0;
};

}  // namespace Sorender

#endif  // CORE_TEXTURE3D_H
