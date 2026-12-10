#ifndef CORE_TEXTURE_BINDER_H
#define CORE_TEXTURE_BINDER_H

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "glad/glad.h"
#include "core/Sampler.h"

namespace Sorender {

class Shader;

// 纹理单元分配器：用户只声明 "sampler uniform 名 -> 纹理 (+ 采样器)" 的映射，
// apply() 时按登记顺序自动分配 texture unit，无需手动调用 glActiveTexture
class TextureBinder {
public:
    // 登记一个纹理，同名 uniform 会覆盖之前的登记。
    // 其中 sampler 为空时，使用纹理自身的采样参数。
    // 登记的 Sampler 需要由调用方保证在 apply() 之前保持有效
    void set(std::string_view uniformName, GLuint texture,
             const Sampler *sampler = nullptr, GLenum target = GL_TEXTURE_2D);

    void clear() noexcept { bindings_.clear(); }
    [[nodiscard]] std::size_t size() const noexcept { return bindings_.size(); }

    // 绑定所有纹理到对应 unit，并把 sampler uniform 设为 unit 编号
    void apply(const Shader &shader) const;

    // 解绑所有已使用的 unit，避免状态泄漏到下一次绘制
    void unbind() const;

    [[nodiscard]] static GLint maxUnits();

private:
    struct Binding {
        std::string uniformName;
        GLuint texture;
        GLenum target;
        const Sampler *sampler;
    };

    std::vector<Binding> bindings_;
};

}  // namespace Sorender

#endif  // CORE_TEXTURE_BINDER_H
