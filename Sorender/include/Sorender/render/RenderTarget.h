#ifndef RENDER_RENDER_TARGET_H
#define RENDER_RENDER_TARGET_H

#include "core/GLObjectsBetter.h"
#include "core/Texture2D.h"

namespace Sorender::render {

// 离屏渲染目标：RGBA8 颜色纹理，以及可选的 24 位深度缓冲
class RenderTarget {
public:
    RenderTarget(int width, int height, bool withDepth = true);

    // 改变尺寸并重新分配附件，之前的内容会丢失
    void resize(int width, int height);

    // 绑定为当前帧缓冲，并把视口设为目标大小
    void bind() const;

    // 恢复默认帧缓冲（窗口）。视口需要由调用方重新设置
    static void unbind() noexcept;

    [[nodiscard]] const Texture2D &colorTexture() const noexcept {
        return color_;
    }
    [[nodiscard]] int width() const noexcept { return width_; }
    [[nodiscard]] int height() const noexcept { return height_; }
    [[nodiscard]] bool isComplete() const { return framebuffer_.isComplete(); }

private:
    void build();

    int width_;
    int height_;
    bool withDepth_;
    Texture2D color_;
    Renderbuffer depth_;
    Framebuffer framebuffer_;
};

}  // namespace Sorender::render

#endif  // RENDER_RENDER_TARGET_H
