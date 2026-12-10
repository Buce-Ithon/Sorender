#include "core/SDLOpenGLWindow.h"

#include <array>
#include <utility>

#include "SDL3/SDL_error.h"
#include "SDL3/SDL_init.h"
#include "SDL3/SDL_video.h"
#include "SDL3/SDL_log.h"
#include "glad/glad.h"

namespace Sorender {

SDLOpenGLWindow::~SDLOpenGLWindow() { cleanup(); }

SDLOpenGLWindow::SDLOpenGLWindow(SDLOpenGLWindow &&other) noexcept
    : sdlWindow_(std::exchange(other.sdlWindow_, nullptr)),
      glContext_(std::exchange(other.glContext_, nullptr)),
      sdlInitialized_(std::exchange(other.sdlInitialized_, false)),
      sdlOwned_(std::exchange(other.sdlOwned_, false)),
      error_(std::move(other.error_)),
      framebufferWidth_(std::exchange(other.framebufferWidth_, 0)),
      framebufferHeight_(std::exchange(other.framebufferHeight_, 0)),
      contextMajor_(std::exchange(other.contextMajor_, 0)),
      contextMinor_(std::exchange(other.contextMinor_, 0)),
      resizeCallback_(std::move(other.resizeCallback_)) {}

SDLOpenGLWindow &SDLOpenGLWindow::operator=(SDLOpenGLWindow &&other) noexcept {
    if (this != &other) {
        cleanup();
        sdlWindow_ = std::exchange(other.sdlWindow_, nullptr);
        glContext_ = std::exchange(other.glContext_, nullptr);
        sdlInitialized_ = std::exchange(other.sdlInitialized_, false);
        sdlOwned_ = std::exchange(other.sdlOwned_, false);
        error_ = std::move(other.error_);
        framebufferWidth_ = std::exchange(other.framebufferWidth_, 0);
        framebufferHeight_ = std::exchange(other.framebufferHeight_, 0);
        contextMajor_ = std::exchange(other.contextMajor_, 0);
        contextMinor_ = std::exchange(other.contextMinor_, 0);
        resizeCallback_ = std::move(other.resizeCallback_);
    }
    return *this;
}

bool SDLOpenGLWindow::initialize(std::string_view title, int width, int height) {
    cleanup();
    SDL_SetAppMetadata("Sorender", "1.0.0",
                       "io.github.buce-ithon.learnopenglsdl3");

    bool alreadyInitialized = SDL_WasInit(0) != 0;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        error_ = SDL_GetError();
        return false;
    }
    sdlInitialized_ = true;
    sdlOwned_ = !alreadyInitialized;

    sdlWindow_ = SDL_CreateWindow(title.data(), width, height,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL);
    if (!sdlWindow_) {
        error_ = SDL_GetError();
        cleanup();
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);

    // 优先请求 4.3 core，驱动不支持时退回 3.3 core。
    // GLSL 版本由着色器源码的 #version 决定，与上下文版本无关，3.3 着色器在 4.3 上下文中可直接使用
    constexpr std::array<std::pair<int, int>, 2> versions{{{4, 3}, {3, 3}}};
    for (const auto [major, minor] : versions) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
        glContext_ = SDL_GL_CreateContext(sdlWindow_);
        if (glContext_) break;
    }
    if (!glContext_ || !gladLoadGLLoader(reinterpret_cast<GLADloadproc>(
                           SDL_GL_GetProcAddress))) {
        error_ = SDL_GetError();
        cleanup();
        return false;
    }

    glGetIntegerv(GL_MAJOR_VERSION, &contextMajor_);
    glGetIntegerv(GL_MINOR_VERSION, &contextMinor_);
    updateFramebufferSize();

    // 为防止测试时帧率飙升，默认开启垂直同步
    if (!SDL_GL_SetSwapInterval(1)) {
        SDL_Log("Failed to enable VSync: %s", SDL_GetError());
    }

    return true;
}

void SDLOpenGLWindow::swapBuffers() const { SDL_GL_SwapWindow(sdlWindow_); }

bool SDLOpenGLWindow::processEvent(const SDL_Event &event) {
    if (!sdlWindow_ || event.type != SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
        event.window.windowID != SDL_GetWindowID(sdlWindow_)) {
        return false;
    }

    int width = 0;
    int height = 0;
    if (!SDL_GetWindowSizeInPixels(sdlWindow_, &width, &height) || width <= 0 ||
        height <= 0) {
        return true;  // 最小化时尺寸为 0，保留原有的 viewport
    }
    if (width == framebufferWidth_ && height == framebufferHeight_) {
        return true;
    }

    framebufferWidth_ = width;
    framebufferHeight_ = height;
    glViewport(0, 0, width, height);
    if (resizeCallback_) resizeCallback_(width, height);
    return true;
}

void SDLOpenGLWindow::updateFramebufferSize() {
    int width = 0;
    int height = 0;
    if (!SDL_GetWindowSizeInPixels(sdlWindow_, &width, &height)) return;

    framebufferWidth_ = width;
    framebufferHeight_ = height;
    glViewport(0, 0, width, height);
}

void SDLOpenGLWindow::cleanup() noexcept {
    if (glContext_ != nullptr) {
        SDL_GL_DestroyContext(glContext_);
        glContext_ = nullptr;
    }
    if (sdlWindow_ != nullptr) {
        SDL_DestroyWindow(sdlWindow_);
        sdlWindow_ = nullptr;
    }
    framebufferWidth_ = 0;
    framebufferHeight_ = 0;
    contextMajor_ = 0;
    contextMinor_ = 0;
    if (sdlInitialized_) {
        // SDL_Quit() force-closes every subsystem regardless of its refcount,
        // so only call it when this object brought SDL up; otherwise release
        // our own reference.
        if (sdlOwned_)
            SDL_Quit();
        else
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        sdlInitialized_ = false;
        sdlOwned_ = false;
    }
}

}  // namespace Sorender
