// GL 错误检查与调试输出的测试
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "diagnostics/GLDiagnostics.h"
#include "core/SDLOpenGLWindow.h"
#include "glad/glad.h"

namespace diag = Sorender::diagnostics;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

bool contains(const std::string &text, const std::string &needle) {
    return text.find(needle) != std::string::npos;
}

}  // namespace

int main() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_2", 320, 240)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    std::cout << "GL_VERSION: " << glGetString(GL_VERSION) << '\n';

    // 没有错误时不应抛出异常
    bool threw = false;
    try {
        diag::checkError();
    } catch (const std::exception &) {
        threw = true;
    }
    check(!threw, "无错误时 checkError 不抛出异常");

    // glUseProgram 传入不存在的程序对象会产生 GL_INVALID_VALUE
    glUseProgram(0x7FFFFFFF);
    std::string error;
    try {
        diag::checkError();
    } catch (const std::exception &e) {
        error = e.what();
    }
    check(contains(error, "GL_INVALID_VALUE"), "错误名称被报告");
    check(contains(error, "test_2.cpp"), "错误信息包含调用位置");

    // 调试输出：捕获驱动发出的消息
    std::vector<std::string> messages;
    diag::setDebugCallback([&](diag::DebugSeverity, std::string_view message) {
        messages.emplace_back(message);
    });
    const bool enabled = diag::enableDebugOutput();
    check(enabled, "调试输出可用（核心或 KHR_debug）");
    if (enabled) {
        messages.clear();
        glUseProgram(0x7FFFFFFF);
        glGetError();  // 清除上面产生的错误标志

        bool reported = false;
        for (const std::string &m : messages) {
            if (contains(m, "[GL API/ERROR")) reported = true;
        }
        check(reported, "调试回调收到 API 错误消息");
    }

    if (failures == 0) std::cout << "test_2: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
