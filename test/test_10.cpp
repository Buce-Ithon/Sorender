// 立方体贴图与 3D 纹理的采样测试
#include <array>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/Image.h"
#include "core/Sampler.h"
#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "core/Texture3D.h"
#include "core/TextureBinder.h"
#include "core/TextureCube.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "render/FullscreenQuad.h"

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

// 2x2 的纯色图像，3 通道
Sorender::io::Image solidFace(unsigned char r, unsigned char g, unsigned char b) {
    Sorender::io::Image image;
    image.width = 2;
    image.height = 2;
    image.channels = 3;
    for (int i = 0; i < 4; ++i) image.pixels.insert(image.pixels.end(), {r, g, b});
    return image;
}

std::array<unsigned char, 4> pixelAtCenter() {
    std::array<unsigned char, 4> pixel{};
    glReadPixels(kWidth / 2, kHeight / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    return pixel;
}

bool isColor(const std::array<unsigned char, 4> &p, int r, int g, int b) {
    return p[0] == r && p[1] == g && p[2] == b;
}

int runTests() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_10", kWidth, kHeight)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    const render::FullscreenQuad quad;
    const Sorender::Sampler linear;

    // 立方体贴图：+X 红、-X 绿、+Y 蓝、-Y 白、+Z 黄、-Z 青
    const std::array<Sorender::io::Image, 6> faces = {
        solidFace(255, 0, 0), solidFace(0, 255, 0), solidFace(0, 0, 255),
        solidFace(255, 255, 255), solidFace(255, 255, 0), solidFace(0, 255, 255)};

    Sorender::TextureCube cube;
    cube.upload(faces);
    cube.generateMipmap();
    check(cube.size() == 2, "立方体贴图的面尺寸正确");

    const auto sky = Sorender::Shader::fromSource(
        render::FullscreenQuad::vertexSource(),
        "#version 330 core\n"
        "uniform samplerCube uSky;\n"
        "uniform vec3 uDir;\n"
        "out vec4 FragColor;\n"
        "void main() { FragColor = texture(uSky, uDir); }\n");

    Sorender::TextureBinder skyBinder;
    skyBinder.set("uSky", cube.id(), &linear, GL_TEXTURE_CUBE_MAP);
    skyBinder.apply(sky);

    struct Direction {
        float x, y, z;
        int r, g, b;
        const char *name;
    };
    const std::vector<Direction> directions = {
        {1, 0, 0, 255, 0, 0, "+X"},   {-1, 0, 0, 0, 255, 0, "-X"},
        {0, 1, 0, 0, 0, 255, "+Y"},   {0, -1, 0, 255, 255, 255, "-Y"},
        {0, 0, 1, 255, 255, 0, "+Z"}, {0, 0, -1, 0, 255, 255, "-Z"},
    };
    sky.useShader();
    for (const Direction &d : directions) {
        sky.setVec3("uDir", d.x, d.y, d.z);
        glClear(GL_COLOR_BUFFER_BIT);
        quad.draw();
        check(isColor(pixelAtCenter(), d.r, d.g, d.b),
              std::string("立方体贴图面的顺序正确：") + d.name);
    }
    skyBinder.unbind();

    // 3D 纹理：2x2x2，只有体素 (x=0, y=0, z=1) 为绿色，其余为黑色
    std::vector<unsigned char> voxels(2 * 2 * 2 * 3, 0);
    const std::size_t index = ((1 * 2 + 0) * 2 + 0) * 3;  // z=1, y=0, x=0
    voxels[index + 1] = 255;

    Sorender::Texture3D volume;
    volume.upload(2, 2, 2, 3, voxels);
    check(volume.width() == 2 && volume.height() == 2 && volume.depth() == 2,
          "3D 纹理尺寸正确");

    bool sizeRejected = false;
    try {
        volume.upload(2, 2, 2, 3, std::vector<unsigned char>(5, 0));
    } catch (const std::invalid_argument &) {
        sizeRejected = true;
    }
    check(sizeRejected, "3D 纹理数据大小不一致时拒绝上传");

    const auto volumeShader = Sorender::Shader::fromSource(
        render::FullscreenQuad::vertexSource(),
        "#version 330 core\n"
        "uniform sampler3D uVolume;\n"
        "uniform vec3 uCoord;\n"
        "out vec4 FragColor;\n"
        "void main() { FragColor = texture(uVolume, uCoord); }\n");

    Sorender::TextureBinder volumeBinder;
    volumeBinder.set("uVolume", volume.id(), &linear, GL_TEXTURE_3D);
    volumeBinder.apply(volumeShader);
    volumeShader.useShader();

    // 体素中心位于 0.25 与 0.75，采样这两个坐标即得到各自体素的颜色
    volumeShader.setVec3("uCoord", 0.25f, 0.25f, 0.75f);
    glClear(GL_COLOR_BUFFER_BIT);
    quad.draw();
    check(isColor(pixelAtCenter(), 0, 255, 0), "3D 纹理采样到体素 (0,0,1) 的颜色");

    volumeShader.setVec3("uCoord", 0.75f, 0.75f, 0.25f);
    glClear(GL_COLOR_BUFFER_BIT);
    quad.draw();
    check(isColor(pixelAtCenter(), 0, 0, 0), "3D 纹理采样到其他体素得到黑色");
    volumeBinder.unbind();

    // 面数不一致或非正方形时拒绝上传
    std::array<Sorender::io::Image, 6> mismatched = faces;
    mismatched[3] = solidFace(0, 0, 0);
    mismatched[3].width = 1;
    bool rejected = false;
    try {
        Sorender::TextureCube other;
        other.upload(mismatched);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    check(rejected, "立方体贴图各面尺寸不一致时拒绝上传");

    try {
        Sorender::diagnostics::checkError();
    } catch (const std::exception &e) {
        check(false, std::string("GL 错误：") + e.what());
    }

    if (failures == 0) std::cout << "test_10: all checks passed\n";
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
