// Shader 热重载、依赖追踪与缓存的测试
#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "core/SDLOpenGLWindow.h"
#include "core/ShaderCache.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "render/FullscreenQuad.h"

namespace fs = std::filesystem;
namespace render = Sorender::render;

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 240;

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

void writeFile(const fs::path &path, const std::string &content) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
}

// 文件的修改时间向后推 2 秒，保证时间戳变化可以被检测到
void touch(const fs::path &path) {
    fs::last_write_time(path, fs::last_write_time(path) + std::chrono::seconds(2));
}

std::array<unsigned char, 4> drawCenter(const Sorender::Shader &shader) {
    const render::FullscreenQuad quad;
    glViewport(0, 0, kWidth, kHeight);
    glClear(GL_COLOR_BUFFER_BIT);
    shader.useShader();
    quad.draw();

    std::array<unsigned char, 4> pixel{};
    glReadPixels(kWidth / 2, kHeight / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    return pixel;
}

bool isColor(const std::array<unsigned char, 4> &p, int r, int g, int b) {
    return p[0] == r && p[1] == g && p[2] == b;
}

std::string fragmentColor(const char *vec4Expression) {
    return std::string("#version 330 core\nout vec4 FragColor;\n"
                       "void main() { FragColor = ") +
           vec4Expression + "; }\n";
}

int runTests() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_9", kWidth, kHeight)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    const fs::path dir = fs::temp_directory_path() / "sorender_test_hot_reload";
    fs::remove_all(dir);
    const fs::path vertex = dir / "quad.vert";
    const fs::path fragment = dir / "scene.frag";
    writeFile(vertex, std::string(render::FullscreenQuad::vertexSource()));
    writeFile(fragment, fragmentColor("vec4(1.0, 0.0, 0.0, 1.0)"));

    Sorender::ShaderCache cache;
    auto shader = cache.load(vertex, fragment);
    check(cache.size() == 1, "首次加载后缓存中有一个着色器");
    check(cache.load(vertex, fragment) == shader, "相同参数返回同一个着色器");
    check(cache.size() == 1, "相同参数不产生新的缓存项");
    check(isColor(drawCenter(*shader), 255, 0, 0), "初始着色器输出红色");

    // 未修改：不应重载
    check(!shader->isOutdated(), "未修改的文件不是过期状态");
    check(cache.reloadOutdated() == 0, "未修改时不重载");

    // 修改源文件：重载并输出新颜色
    writeFile(fragment, fragmentColor("vec4(0.0, 1.0, 0.0, 1.0)"));
    touch(fragment);
    check(shader->isOutdated(), "修改后被识别为过期");
    check(cache.reloadOutdated() == 1, "过期的着色器被重载");
    check(isColor(drawCenter(*shader), 0, 255, 0), "重载后输出绿色");

    // 编译错误：保留旧程序，记录错误，不影响绘制
    writeFile(fragment, "#version 330 core\nthis is not glsl\n");
    touch(fragment);
    check(cache.reloadOutdated() == 0, "编译错误时重载失败");
    check(!shader->lastError().empty(), "失败时记录错误信息");
    check(shader->lastError().find("scene.frag") != std::string::npos,
          "错误信息包含文件名");
    check(isColor(drawCenter(*shader), 0, 255, 0), "失败后保留旧程序");

    // 修复后恢复
    writeFile(fragment, fragmentColor("vec4(0.0, 0.0, 1.0, 1.0)"));
    touch(fragment);
    check(shader->reloadIfOutdated(), "修复后重载成功");
    check(shader->lastError().empty(), "成功后清除错误信息");
    check(isColor(drawCenter(*shader), 0, 0, 255), "修复后输出蓝色");

    // 依赖追踪：主文件 #include 的文件修改时同样触发重载
    const fs::path common = dir / "common.glsl";
    writeFile(common, "vec4 tint() { return vec4(1.0, 1.0, 0.0, 1.0); }\n");
    const fs::path including = dir / "including.frag";
    writeFile(including,
              "#version 330 core\n#include \"common.glsl\"\n"
              "out vec4 FragColor;\nvoid main() { FragColor = tint(); }\n");
    auto dependent = cache.load(vertex, including);
    check(isColor(drawCenter(*dependent), 255, 255, 0), "包含的文件参与编译");

    writeFile(common, "vec4 tint() { return vec4(0.0, 1.0, 1.0, 1.0); }\n");
    touch(common);
    check(dependent->isOutdated(), "被包含的文件修改后主着色器过期");
    check(!shader->isOutdated(), "无关的着色器不过期");
    check(cache.reloadOutdated() == 1, "只重载受影响的着色器");
    check(isColor(drawCenter(*dependent), 0, 255, 255), "依赖修改后输出青色");

    // defines 不同则是不同的程序
    const fs::path defined = dir / "defined.frag";
    writeFile(defined,
              "#version 330 core\nout vec4 FragColor;\n"
              "void main() {\n#ifdef USE_MAGENTA\n"
              "    FragColor = vec4(1.0, 0.0, 1.0, 1.0);\n#else\n"
              "    FragColor = vec4(0.0, 0.0, 0.0, 1.0);\n#endif\n}\n");
    auto plain = cache.load(vertex, defined);
    auto magenta = cache.load(vertex, defined, {"USE_MAGENTA"});
    check(plain != magenta, "不同 defines 得到不同的着色器");
    check(cache.size() == 4, "缓存项数量正确");
    check(isColor(drawCenter(*plain), 0, 0, 0), "无 define 时输出黑色");
    check(isColor(drawCenter(*magenta), 255, 0, 255), "有 define 时输出洋红色");

    // 内置着色器没有文件来源，不支持热重载
    auto builtin = Sorender::Shader::fromSource(
        render::FullscreenQuad::vertexSource(),
        fragmentColor("vec4(1.0)"));
    check(!builtin.isOutdated() && !builtin.reload(), "内置着色器不支持重载");
    check(!builtin.lastError().empty(), "内置着色器的重载错误被记录");

    try {
        Sorender::diagnostics::checkError();
    } catch (const std::exception &e) {
        check(false, std::string("GL 错误：") + e.what());
    }

    if (failures == 0) std::cout << "test_9: all checks passed\n";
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
