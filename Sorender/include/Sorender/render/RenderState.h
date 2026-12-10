#ifndef RENDER_RENDER_STATE_H
#define RENDER_RENDER_STATE_H

#include <cstddef>

#include "glad/glad.h"

namespace Sorender::render {

// 一组渲染状态。默认值与 OpenGL 的默认状态一致
struct RenderState {
    bool depthTest = false;
    GLenum depthFunc = GL_LESS;
    bool depthWrite = true;
    bool blend = false;
    GLenum blendSrc = GL_ONE;
    GLenum blendDst = GL_ZERO;
    bool cullFace = false;
    GLenum cullMode = GL_BACK;
    GLenum frontFace = GL_CCW;

    friend bool operator==(const RenderState &, const RenderState &) = default;
};

// 缓存 GL 中的渲染状态。apply 时只对与缓存不同的字段调用 GL，减少冗余调用。
// 缓存只反映经由它设置的状态：如果其他代码直接修改了 GL 状态，需要调用 invalidate()。
// 每个 GL 上下文应使用独立的缓存对象。
class RenderStateCache {
public:
    // 第一次 apply 时从 GL 读取当前状态作为基准
    void apply(const RenderState &state);

    // 外部代码修改了 GL 状态后调用，下一次 apply 会重新从 GL 读取
    void invalidate() noexcept { valid_ = false; }

    [[nodiscard]] const RenderState &current() const noexcept {
        return current_;
    }

    // 从构造开始发出的 GL 状态调用次数，用于检查冗余调用
    [[nodiscard]] std::size_t callCount() const noexcept { return calls_; }

private:
    void readFromGL();

    RenderState current_;
    bool valid_ = false;
    std::size_t calls_ = 0;
};

}  // namespace Sorender::render

#endif  // RENDER_RENDER_STATE_H
