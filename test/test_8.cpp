// 窗口尺寸变化、viewport 更新与版本查询的测试
#include <array>
#include <exception>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "SDL3/SDL_events.h"
#include "SDL3/SDL_video.h"
#include "core/SDLOpenGLWindow.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "render/RenderTarget.h"

namespace render = Sorender::render;

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 240;
constexpr int kNewWidth = 400;
constexpr int kNewHeight = 300;

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

std::array<GLint, 4> currentViewport() {
    std::array<GLint, 4> viewport{};
    glGetIntegerv(GL_VIEWPORT, viewport.data());
    return viewport;
}

int runTests() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_8", kWidth, kHeight)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    // 初始尺寸与 viewport
    check(window.framebufferWidth() == kWidth && window.framebufferHeight() == kHeight,
          "初始帧缓冲尺寸与窗口一致");
    const auto initial = currentViewport();
    check(initial[2] == kWidth && initial[3] == kHeight, "初始 viewport 已设置");

    // 版本查询：至少为 3.3，并且与 supportsVersion 一致
    check(window.supportsVersion(3, 3), "上下文至少为 3.3");
    check(window.supportsVersion(window.contextMajor(), window.contextMinor()),
          "supportsVersion 与实际版本一致");
    check(!window.supportsVersion(window.contextMajor() + 1, 0),
          "supportsVersion 拒绝更高的主版本");
    std::cout << "context: " << window.contextMajor() << '.' << window.contextMinor() << '\n';

    // 依赖尺寸的离屏目标：通过回调随窗口一起重建
    render::RenderTarget target(kWidth, kHeight);
    std::vector<std::pair<int, int>> resizes;
    window.setResizeCallback([&](int width, int height) {
        resizes.emplace_back(width, height);
        target.resize(width, height);
    });

    SDL_SetWindowSize(window.getWindow(), kNewWidth, kNewHeight);

    // 事件是异步的，等待并分发直到帧缓冲尺寸更新
    bool ours = false;
    for (int attempt = 0; attempt < 50 && window.framebufferWidth() != kNewWidth; ++attempt) {
        SDL_Event event{};
        if (SDL_WaitEventTimeout(&event, 100)) {
            ours = window.processEvent(event) || ours;
        }
    }

    check(ours, "尺寸变化事件属于本窗口");
    check(window.framebufferWidth() == kNewWidth && window.framebufferHeight() == kNewHeight,
          "帧缓冲尺寸更新");
    check(!resizes.empty() && resizes.back() == std::make_pair(kNewWidth, kNewHeight),
          "回调收到新的像素尺寸");
    const auto resized = currentViewport();
    check(resized[2] == kNewWidth && resized[3] == kNewHeight, "viewport 随窗口更新");
    check(target.width() == kNewWidth && target.height() == kNewHeight,
          "回调中的离屏目标已重建");
    check(target.isComplete(), "重建后的离屏目标完整");

    // 其他窗口的事件被忽略，不触发回调
    const std::size_t beforeForeign = resizes.size();
    SDL_Event foreign{};
    foreign.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    foreign.window.windowID = 0;
    check(!window.processEvent(foreign), "其他窗口的事件被忽略");
    check(resizes.size() == beforeForeign, "忽略的事件不触发回调");

    // 尺寸相同的事件不重复触发回调
    const std::size_t count = resizes.size();
    SDL_Event same{};
    same.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    same.window.windowID = SDL_GetWindowID(window.getWindow());
    window.processEvent(same);
    check(resizes.size() == count, "尺寸未变化时不重复调用回调");

    try {
        Sorender::diagnostics::checkError();
    } catch (const std::exception &e) {
        check(false, std::string("GL 错误：") + e.what());
    }

    if (failures == 0) std::cout << "test_8: all checks passed\n";
    return failures == 0 ? 0 : 1;
}

}  // namespace

int main() {
    try {
        return runTests();
    } catch (const std::exception &e) {
        std::cerr << "Uncaught exception: " << e.what() << '\n';
        return 1;
    }
}
