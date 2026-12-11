// 图像加载（stb_image）的测试
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "TestImage.h"
#include "core/Image.h"

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

int runTests() {
    const fs::path dir = fs::temp_directory_path() / "sorender_test_image";
    fs::remove_all(dir);

    // 3x2 纯红色
    const fs::path red = dir / "red.bmp";
    std::vector<unsigned char> redPixels;
    for (int i = 0; i < 3 * 2; ++i) {
        redPixels.insert(redPixels.end(), {255, 0, 0});
    }
    writeBmp(red, 3, 2, redPixels);

    // 保持原始通道数
    const auto image = Sorender::io::loadImage(red);
    check(image.width == 3 && image.height == 2, "图像尺寸正确");
    check(image.channels == 3, "保持原始通道数");
    check(image.pixels.size() == 3 * 2 * 3, "像素数据大小正确");
    bool allRed = true;
    for (std::size_t i = 0; i < image.pixels.size(); i += 3) {
        if (image.pixels[i] != 255 || image.pixels[i + 1] != 0 ||
            image.pixels[i + 2] != 0) {
            allRed = false;
        }
    }
    check(allRed, "像素值为红色");

    // 转换为 RGBA，alpha 应为不透明
    const auto rgba = Sorender::io::loadImage(red, 4);
    check(rgba.channels == 4 && rgba.pixels.size() == 3 * 2 * 4, "转换为 4 通道");
    check(rgba.pixels[0] == 255 && rgba.pixels[3] == 255, "转换后 alpha 为 255");

    // 方向：文件中第一行存储的是图像底部。1x2 图像上方为红、下方为蓝
    const fs::path oriented = dir / "oriented.bmp";
    writeBmp(oriented, 1, 2, {255, 0, 0, 0, 0, 255});

    // 不翻转时，第一行是图像顶部（红色）
    const auto topFirst = Sorender::io::loadImage(oriented);
    check(topFirst.pixels[0] == 255 && topFirst.pixels[2] == 0,
          "未翻转时第一行为图像顶部（红色）");

    // 翻转后，第一行为图像底部（蓝色），与 OpenGL 纹理坐标一致
    const auto bottomFirst = Sorender::io::loadImage(oriented, 0, true);
    check(bottomFirst.pixels[0] == 0 && bottomFirst.pixels[2] == 255,
          "翻转后第一行为图像底部（蓝色）");

    // 文件不存在时抛出异常，并包含文件路径
    std::string error;
    try {
        Sorender::io::loadImage(dir / "missing.png");
    } catch (const std::exception &e) {
        error = e.what();
    }
    check(error.find("missing.png") != std::string::npos,
          "加载失败时报告文件路径");

    if (failures == 0) std::cout << "test_5: all checks passed\n";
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
