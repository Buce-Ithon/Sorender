// ShaderSizing 的数学测试：不需要窗口，只检查窗口坐标到内容坐标的映射
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

#include "glm/glm.hpp"
#include "render/ShaderSizing.h"

namespace render = Sorender::render;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

// 用矩阵把窗口归一化坐标映射到内容坐标
glm::vec2 map(const glm::mat3 &m, glm::vec2 n) { return glm::vec2(m * glm::vec3(n, 1.0f)); }

bool near(glm::vec2 a, glm::vec2 b, float tol = 1e-4f) {
    return std::abs(a.x - b.x) < tol && std::abs(a.y - b.y) < tol;
}

bool throws(auto &&fn) {
    try {
        fn();
    } catch (const std::invalid_argument &) {
        return true;
    }
    return false;
}

int runTests() {
    // 画布 200x100，内容为正方形（宽高比 1）
    render::ShaderSizing sizing;

    // contain：内容盒为 100x100，居中于 x 50..150，内容 0..1 恰好对应 n.x 0.25..0.75
    auto m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.25f, 0.5f}), {0.0f, 0.5f}), "contain：左边缘");
    check(near(map(m, {0.75f, 0.5f}), {1.0f, 0.5f}), "contain：右边缘");
    check(near(map(m, {0.5f, 0.0f}), {0.5f, 0.0f}), "contain：下边缘居中");
    check(near(map(m, {0.5f, 1.0f}), {0.5f, 1.0f}), "contain：上边缘居中");

    // cover：内容盒为 200x200，上下各裁掉 50 像素
    sizing.fit = render::ShaderFit::Cover;
    m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.0f, 0.0f}), {0.0f, 0.25f}), "cover：左下角被裁剪");
    check(near(map(m, {1.0f, 1.0f}), {1.0f, 0.75f}), "cover：右上角被裁剪");

    // origin 为 (0,0)：内容盒贴左下角
    sizing = render::ShaderSizing{};
    sizing.originX = 0.0f;
    sizing.originY = 0.0f;
    m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.0f, 0.0f}), {0.0f, 0.0f}), "origin (0,0)：内容左下角贴窗口左下角");
    check(near(map(m, {0.5f, 0.5f}), {1.0f, 0.5f}), "origin (0,0)：内容盒右边缘在 x=100 像素");

    // scale = 2：内容放大一倍，中心保持不变，距离中心 25% 处的内容坐标为 0.25
    sizing = render::ShaderSizing{};
    sizing.scale = 2.0f;
    m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.5f, 0.5f}), {0.5f, 0.5f}), "scale：中心不变");
    check(near(map(m, {0.25f, 0.5f}), {0.25f, 0.5f}), "scale：内容放大后左边缘向中心收缩");

    // rotation = 90 度（逆时针）：屏幕右侧显示内容的下边缘
    sizing = render::ShaderSizing{};
    sizing.rotation = 90.0f;
    m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.75f, 0.5f}), {0.5f, 0.0f}), "rotation：逆时针 90 度");

    // offsetX = 1：内容向右移动半个内容盒（50 像素），屏幕中心显示内容右边缘的中点
    sizing = render::ShaderSizing{};
    sizing.offsetX = 1.0f;
    m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.75f, 0.5f}), {0.5f, 0.5f}), "offset：水平偏移");

    // offsetY = 1：内容向上移动，屏幕中心显示内容下边缘
    sizing = render::ShaderSizing{};
    sizing.offsetY = 1.0f;
    m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.5f, 0.5f}), {0.5f, 0.0f}), "offset：竖直偏移");

    // none + 参考盒 400x400：内容按参考盒等比放置，可大于画布
    sizing = render::ShaderSizing{};
    sizing.fit = render::ShaderFit::None;
    sizing.worldWidth = 400.0f;
    sizing.worldHeight = 400.0f;
    m = sizing.uvMatrix(200, 100, 1.0f);
    check(near(map(m, {0.0f, 0.0f}), {0.25f, 0.375f}), "none：参考盒大于画布时裁剪");

    // 非法参数应当抛出异常
    sizing = render::ShaderSizing{};
    check(throws([&] { sizing.uvMatrix(0, 100, 1.0f); }), "画布宽度为 0 时抛出异常");
    check(throws([&] { sizing.uvMatrix(200, 100, 0.0f); }), "宽高比为 0 时抛出异常");
    sizing.scale = 0.0f;
    check(throws([&] { sizing.uvMatrix(200, 100, 1.0f); }), "scale 为 0 时抛出异常");

    if (failures == 0) std::cout << "test_12: all checks passed\n";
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
