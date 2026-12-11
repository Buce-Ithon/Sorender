// GridRenderer 的测试：背景网格、坐标轴、矩形、玩家、网格标记的像素颜色与计算值一致
#include <cstdlib>
#include <iostream>
#include <string>

#include "core/SDLOpenGLWindow.h"
#include "glad/glad.h"
#include "render/GridRenderer.h"

namespace render = Sorender::render;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

// 读取窗口坐标 (x, y) 处的颜色（原点在左下角）
glm::ivec3 pixel(int x, int y) {
    unsigned char px[4] = {};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return {px[0], px[1], px[2]};
}

bool near(glm::ivec3 actual, glm::ivec3 expected) {
    return std::abs(actual.x - expected.x) <= 3 && std::abs(actual.y - expected.y) <= 3 &&
           std::abs(actual.z - expected.z) <= 3;
}

}  // namespace

int main() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("GridRenderer 测试", 320, 240)) {
        std::cerr << "窗口创建失败: " << window.getError() << '\n';
        return 1;
    }

    render::GridRenderer renderer;
    std::string error;
    if (!renderer.initialize(&error)) {
        std::cerr << "GridRenderer 初始化失败: " << error << '\n';
        return 1;
    }
    check(renderer.initialized(), "初始化后渲染器可用");

    // 场景（网格坐标）：一个矩形、一个玩家、一个网格标记
    render::GridScene scene;
    scene.rects.push_back({glm::vec2(1.0f, 1.0f), glm::vec2(3.0f, 2.0f), -1, render::RectRole::Box});
    scene.rects.push_back({glm::vec2(-2.0f, -1.0f), glm::vec2(-1.0f, 0.0f), -1, render::RectRole::Player});
    scene.cellMarks.push_back(glm::ivec2(0, 0));

    const render::GridView view{glm::vec2(320.0f, 240.0f), glm::vec2(0.0f), 1.0f};
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    renderer.draw(view, scene);
    check(glGetError() == GL_NO_ERROR, "绘制时没有 GL 错误");

    // 窗口中心为 (160, 120)，单格 60 像素，y 向上
    check(near(pixel(260, 210), glm::ivec3(34, 63, 106)), "矩形内部为蓝色填充（与背景混合）");
    check(near(pixel(260, 120), glm::ivec3(140, 204, 255)), "坐标轴为淡蓝色");
    check(near(pixel(70, 90), glm::ivec3(45, 179, 75)), "玩家为绿色");
    check(near(pixel(190, 150), glm::ivec3(77, 78, 81)), "网格标记为灰色（格子 (0, 0)）");

    // 平移 60 像素：矩形随网格向右移动，原来位于 x = 260 的点在矩形内部的位置变为 x = 290
    const render::GridView panned{glm::vec2(320.0f, 240.0f), glm::vec2(60.0f, 0.0f), 1.0f};
    renderer.draw(panned, scene);
    check(near(pixel(290, 210), glm::ivec3(34, 63, 106)), "平移后矩形随网格移动");
    check(near(pixel(260, 210), glm::ivec3(25, 28, 33)), "平移后原来的位置不再属于矩形");

    // 没有初始化的渲染器不做任何绘制
    render::GridRenderer uninitialized;
    uninitialized.draw(view, scene);
    check(!uninitialized.initialized(), "未初始化的渲染器不绘制");

    if (failures == 0) {
        std::cout << "GridRenderer 测试全部通过\n";
        return 0;
    }
    std::cerr << failures << " 项测试失败\n";
    return 1;
}
