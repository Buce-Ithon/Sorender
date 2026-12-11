// 渲染状态缓存的测试：只对变化的字段调用 GL，并验证 invalidate 的行为
#include <exception>
#include <iostream>
#include <string>

#include "core/SDLOpenGLWindow.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "render/RenderState.h"

namespace render = Sorender::render;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

}  // namespace

int main() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_6", 320, 240)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    render::RenderStateCache cache;

    // 默认状态与 GL 默认状态一致，不应产生任何调用
    cache.apply(render::RenderState{});
    check(cache.callCount() == 0, "默认状态不产生 GL 调用");

    // 开启深度测试并修改比较函数：两个字段都改变，应产生两次调用
    render::RenderState depth;
    depth.depthTest = true;
    depth.depthFunc = GL_LEQUAL;
    cache.apply(depth);
    check(cache.callCount() == 2, "两个变化的字段各产生一次调用");
    check(glIsEnabled(GL_DEPTH_TEST) == GL_TRUE, "深度测试已开启");
    GLint depthFunc = 0;
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    check(depthFunc == GL_LEQUAL, "深度比较函数已设置");

    // 重复应用相同状态：不应产生新的调用
    const std::size_t before = cache.callCount();
    cache.apply(depth);
    check(cache.callCount() == before, "相同状态不产生冗余调用");

    // 开启混合：启用与混合因子两次调用
    render::RenderState blended = depth;
    blended.blend = true;
    blended.blendSrc = GL_SRC_ALPHA;
    blended.blendDst = GL_ONE_MINUS_SRC_ALPHA;
    cache.apply(blended);
    check(cache.callCount() == before + 2, "混合开启与混合因子各产生一次调用");
    check(glIsEnabled(GL_BLEND) == GL_TRUE, "混合已开启");

    // 其他代码直接修改 GL 状态（如 ImGui 的做法）
    glDisable(GL_DEPTH_TEST);

    // 没有 invalidate：缓存认为深度测试仍然开启，不会重新设置，GL 状态与缓存不一致
    const std::size_t beforeStale = cache.callCount();
    cache.apply(blended);
    check(cache.callCount() == beforeStale, "未 invalidate 时缓存不感知外部修改");
    check(glIsEnabled(GL_DEPTH_TEST) == GL_FALSE, "外部修改后 GL 状态确实被改变");

    // invalidate 后重新从 GL 读取，发现深度测试被关闭，并重新开启
    cache.invalidate();
    cache.apply(blended);
    check(glIsEnabled(GL_DEPTH_TEST) == GL_TRUE, "invalidate 后恢复深度测试");
    check(cache.current() == blended, "current 与应用的状态一致");

    try {
        Sorender::diagnostics::checkError();
    } catch (const std::exception &e) {
        check(false, std::string("GL 错误：") + e.what());
    }

    if (failures == 0) std::cout << "test_6: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
