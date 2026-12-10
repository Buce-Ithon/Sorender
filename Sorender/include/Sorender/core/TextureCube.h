#ifndef CORE_TEXTURE_CUBE_H
#define CORE_TEXTURE_CUBE_H

#include <array>
#include <utility>

#include "glad/glad.h"
#include "core/Image.h"
#include "core/Texture.h"

namespace Sorender {

// 立方体贴图，用于天空盒和环境反射。采样方向使用 samplerCube 与 vec3
class TextureCube : public TextureObject<GL_TEXTURE_CUBE_MAP> {
public:
    TextureCube();

    TextureCube(TextureCube &&other) noexcept
        : TextureObject(std::move(other)), size_(std::exchange(other.size_, 0)) {}
    TextureCube &operator=(TextureCube &&other) noexcept {
        if (this != &other) {
            TextureObject::operator=(std::move(other));
            size_ = std::exchange(other.size_, 0);
        }
        return *this;
    }

    // 上传六个面，顺序为 +X、-X、+Y、-Y、+Z、-Z。所有面的宽高与通道数必须一致，否则抛出异常
    void upload(const std::array<io::Image, 6> &faces, bool srgb = false);

    [[nodiscard]] int size() const noexcept { return size_; }

private:
    int size_ = 0;
};

}  // namespace Sorender

#endif  // CORE_TEXTURE_CUBE_H
