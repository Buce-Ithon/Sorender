#ifndef CORE_UNIFORM_BLOCK_H
#define CORE_UNIFORM_BLOCK_H

#include <cstddef>
#include <span>
#include <string_view>
#include <type_traits>

#include "glad/glad.h"
#include "core/GLBuffer.h"
#include "core/Shader.h"

namespace Sorender {

// UBO 封装：T 的内存布局需与 GLSL 的 std140 一致。
// 例如 vec3 应写成 alignas(16) glm::vec3，结构体大小必须是 16 的倍数。
template <typename T>
class UniformBlock {
    static_assert(std::is_standard_layout_v<T> &&
                      std::is_trivially_copyable_v<T>,
                  "UniformBlock 的类型必须是标准布局且可平凡复制");
    static_assert(sizeof(T) % 16 == 0,
                  "std140 结构体大小必须是 16 的倍数（vec3 请使用 alignas(16)）");

public:
    // 连接到指定的 binding point，数据以零值初始化
    explicit UniformBlock(GLuint binding)
        : buffer_(BufferTarget::Uniform), binding_(binding) {
        const T initial{};
        buffer_.upload(std::span<const T>(&initial, 1), GL_DYNAMIC_DRAW);
        bind();
    }

    // 整体更新数据（glBufferSubData），不重新分配存储
    void set(const T &value) {
        buffer_.update(0, std::span<const T>(&value, 1));
    }

    // 把 buffer 绑定到 binding point。绑定关系会保持到下一次改变，通常调用一次即可
    void bind() const { buffer_.bindBase(binding_); }

    // 把着色器中的 uniform block 连接到本对象的 binding point。
    // members 可选：提供 offsetof 映射，用于检查 C++ 布局与 std140 是否一致
    void attach(const Shader &shader, std::string_view blockName,
                std::span<const Shader::BlockMember> members = {}) const {
        shader.bindUniformBlock(blockName, binding_, sizeof(T));
        shader.checkUniformBlockLayout(members);
    }

    [[nodiscard]] GLuint binding() const noexcept { return binding_; }
    [[nodiscard]] GLuint id() const noexcept { return buffer_.id(); }

private:
    Buffer buffer_;
    GLuint binding_;
};

}  // namespace Sorender

#endif  // CORE_UNIFORM_BLOCK_H
