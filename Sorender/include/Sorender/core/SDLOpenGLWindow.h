#ifndef CORE_SDL_OPENGL_WINDOW_H
#define CORE_SDL_OPENGL_WINDOW_H

#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include "SDL3/SDL_events.h"
#include "SDL3/SDL_video.h"

namespace Sorender {

// 窗口与 OpenGL 上下文的管理。
// 约定：initialize 成功后，OpenGL 上下文已经是当前上下文，且 glad 已加载全部函数指针；
// 之后的所有 GL 调用都应在同一线程中进行。
class SDLOpenGLWindow {
public:
    // 参数为帧缓冲的像素尺寸
    using ResizeCallback = std::function<void(int width, int height)>;

private:
    SDL_Window *sdlWindow_ = nullptr;
    SDL_GLContext glContext_ = nullptr;

    bool sdlInitialized_ = false;
    bool sdlOwned_ = false;
    std::string error_;

    int framebufferWidth_ = 0;
    int framebufferHeight_ = 0;
    int contextMajor_ = 0;
    int contextMinor_ = 0;
    ResizeCallback resizeCallback_;

    void updateFramebufferSize();

public:
    // 默认构造和析构函数
    SDLOpenGLWindow() = default;
    ~SDLOpenGLWindow();

    // 显示禁用，防止多个对象共享同一个底层窗口/上下文导致重复释放
    SDLOpenGLWindow(const SDLOpenGLWindow &) = delete;
    SDLOpenGLWindow &operator=(const SDLOpenGLWindow &) = delete;

    // Optional: 启用移动语义，支持所有权转移(std::move, std::vector等)
    SDLOpenGLWindow(SDLOpenGLWindow &&other) noexcept;
    SDLOpenGLWindow &operator=(SDLOpenGLWindow &&other) noexcept;

    // 初始化、交换缓冲区、获取窗口与上下文、清理、错误捕获等常用函数
    [[nodiscard]] bool initialize(std::string_view title, int width, int height);
    void swapBuffers() const;
    void cleanup() noexcept;

    // 处理一个事件。若是本窗口的像素尺寸变化，则更新 viewport 并调用回调，
    // 返回 true 表示该事件属于本窗口。事件由调用方从事件队列中取出后传入。
    // 窗口最小化（尺寸为 0）时保持原有的 viewport，不调用回调。
    bool processEvent(const SDL_Event &event);

    // 设置尺寸变化回调，用于重建依赖尺寸的资源（如 RenderTarget::resize）
    void setResizeCallback(ResizeCallback callback) {
        resizeCallback_ = std::move(callback);
    }

    [[nodiscard]] int framebufferWidth() const noexcept {
        return framebufferWidth_;
    }
    [[nodiscard]] int framebufferHeight() const noexcept {
        return framebufferHeight_;
    }

    // 实际创建成功的上下文版本（4.3 或回退的 3.3），initialize 之后有效
    [[nodiscard]] int contextMajor() const noexcept { return contextMajor_; }
    [[nodiscard]] int contextMinor() const noexcept { return contextMinor_; }
    [[nodiscard]] bool supportsVersion(int major, int minor) const noexcept {
        return contextMajor_ > major ||
               (contextMajor_ == major && contextMinor_ >= minor);
    }

    [[nodiscard]] SDL_Window *getWindow() const noexcept { return sdlWindow_; }
    [[nodiscard]] SDL_GLContext getContext() const noexcept {
        return glContext_;
    }
    [[nodiscard]] const std::string &getError() const noexcept {
        return error_;
    }
};

}  // namespace Sorender

#endif  // CORE_SDL_OPENGL_WINDOW_H
