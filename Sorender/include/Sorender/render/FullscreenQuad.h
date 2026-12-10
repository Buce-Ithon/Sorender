#ifndef RENDER_FULLSCREEN_QUAD_H
#define RENDER_FULLSCREEN_QUAD_H

#include <string_view>

#include "core/GLObjectsBetter.h"

namespace Sorender::render {

// 覆盖整个视口的绘制。使用 gl_VertexID 生成一个超出屏幕的大三角形，不需要顶点缓冲
class FullscreenQuad {
public:
    FullscreenQuad() = default;

    // 配套的顶点着色器源码。输出 vUV（0 到 1），片段着色器可直接使用
    [[nodiscard]] static std::string_view vertexSource() noexcept;

    // 绘制。调用前需要绑定好着色器程序（Shader::useShader）
    void draw() const;

private:
    VertexArray vao_;
};

}  // namespace Sorender::render

#endif  // RENDER_FULLSCREEN_QUAD_H
