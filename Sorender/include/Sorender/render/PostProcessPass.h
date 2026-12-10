#ifndef RENDER_POST_PROCESS_PASS_H
#define RENDER_POST_PROCESS_PASS_H

#include <memory>
#include <string_view>

#include "core/Sampler.h"
#include "core/Shader.h"
#include "core/Texture2D.h"
#include "render/FullscreenQuad.h"

namespace Sorender::render {

// 一次全屏后处理：把输入纹理作为 uInput 采样，绘制到当前绑定的帧缓冲
class PostProcessPass {
public:
    // fragmentSource 需要声明 in vec2 vUV、uniform sampler2D uInput，并写入 out vec4 FragColor。
    // 顶点着色器由 FullscreenQuad::vertexSource() 提供
    explicit PostProcessPass(std::string_view fragmentSource);

    // 使用已有的着色器（例如来自 ShaderCache，可以热重载）。着色器需满足同样的接口约定
    explicit PostProcessPass(std::shared_ptr<Shader> shader);

    // 调用前需先绑定目标帧缓冲（如 RenderTarget::bind() 或默认帧缓冲）
    void draw(const Texture2D &input, const Sampler &sampler) const;

private:
    std::shared_ptr<Shader> shader_;
    FullscreenQuad quad_;
};

}  // namespace Sorender::render

#endif  // RENDER_POST_PROCESS_PASS_H
