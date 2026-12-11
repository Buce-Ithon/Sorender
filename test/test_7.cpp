// 全屏绘制、离屏渲染目标、后处理与纹理上传的集成测试
#include <array>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "TestImage.h"
#include "core/Image.h"
#include "core/Sampler.h"
#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "core/Texture2D.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "render/FullscreenQuad.h"
#include "render/PostProcessPass.h"
#include "render/RenderTarget.h"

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

std::array<unsigned char, 4> pixelAt(int x, int y) {
    std::array<unsigned char, 4> pixel{};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    return pixel;
}

bool near(const std::array<unsigned char, 4> &pixel, int r, int g, int b,
          int tolerance = 2) {
    return std::abs(pixel[0] - r) <= tolerance &&
           std::abs(pixel[1] - g) <= tolerance &&
           std::abs(pixel[2] - b) <= tolerance;
}

int runTests() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_7", kWidth, kHeight)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    const render::FullscreenQuad quad;
    const Sorender::Sampler linear;

    // 1. 场景渲染到离屏目标：输出固定颜色 (0.2, 0.4, 0.6)
    render::RenderTarget target(kWidth, kHeight);
    check(target.isComplete(), "离屏渲染目标完整");

    const auto scene = Sorender::Shader::fromSource(
        render::FullscreenQuad::vertexSource(),
        "#version 330 core\n"
        "out vec4 FragColor;\n"
        "void main() { FragColor = vec4(0.2, 0.4, 0.6, 1.0); }\n");
    target.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    scene.useShader();
    quad.draw();
    render::RenderTarget::unbind();
    glViewport(0, 0, kWidth, kHeight);

    // 2. 后处理：互换红蓝通道，从离屏目标采样绘制到窗口
    const render::PostProcessPass swizzle(R"(#version 330 core
in vec2 vUV;
uniform sampler2D uInput;
out vec4 FragColor;
void main() { FragColor = vec4(texture(uInput, vUV).bgr, 1.0); }
)");
    glClear(GL_COLOR_BUFFER_BIT);
    swizzle.draw(target.colorTexture(), linear);
    // 期望 (0.6, 0.4, 0.2) => (153, 102, 51)
    check(near(pixelAt(kWidth / 2, kHeight / 2), 153, 102, 51),
          "后处理从离屏目标采样并互换通道");

    // 3. 改变尺寸后附件重新分配，仍然完整
    target.resize(160, 120);
    check(target.width() == 160 && target.height() == 120, "resize 更新尺寸");
    check(target.colorTexture().width() == 160 && target.colorTexture().height() == 120,
          "resize 后颜色纹理尺寸一致");
    check(target.isComplete(), "resize 后帧缓冲完整");

    // 4. 加载图像并上传为纹理。图像顶部为红、底部为蓝
    const fs::path dir = fs::temp_directory_path() / "sorender_test_postprocess";
    fs::remove_all(dir);
    const fs::path oriented = dir / "oriented.bmp";
    writeBmp(oriented, 1, 2, {255, 0, 0, 0, 0, 255});

    const auto image = Sorender::io::loadImage(oriented, 0, true);
    Sorender::Texture2D texture;
    texture.upload(image);
    check(texture.width() == 1 && texture.height() == 2, "上传后纹理尺寸正确");

    // CLAMP_TO_EDGE 保证边缘行不与对侧环绕混合
    Sorender::Sampler clamped;
    clamped.setWrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);

    const render::PostProcessPass passthrough(R"(#version 330 core
in vec2 vUV;
uniform sampler2D uInput;
out vec4 FragColor;
void main() { FragColor = texture(uInput, vUV); }
)");
    glViewport(0, 0, kWidth, kHeight);
    glClear(GL_COLOR_BUFFER_BIT);
    passthrough.draw(texture, clamped);

    // 窗口坐标原点在左下角：底部应为蓝色，顶部应为红色，图像方向正确
    check(near(pixelAt(kWidth / 2, 10), 0, 0, 255), "纹理底部方向正确（蓝色）");
    check(near(pixelAt(kWidth / 2, kHeight - 10), 255, 0, 0),
          "纹理顶部方向正确（红色）");

    try {
        Sorender::diagnostics::checkError();
    } catch (const std::exception &e) {
        check(false, std::string("GL 错误：") + e.what());
    }

    if (failures == 0) std::cout << "test_7: all checks passed\n";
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
