// VertexLayout、Mesh 与属性绑定的测试
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/GLObjectsBetter.h"
#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "core/VertexLayout.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "glm/glm.hpp"
#include "render/Mesh.h"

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

struct Vertex {
    glm::vec2 position;
    glm::vec3 color;
    int tag;
};

std::array<unsigned char, 4> pixelAt(int x, int y) {
    std::array<unsigned char, 4> pixel{};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    return pixel;
}

bool near(const std::array<unsigned char, 4> &p, int r, int g, int b, int tol = 3) {
    return std::abs(p[0] - r) <= tol && std::abs(p[1] - g) <= tol &&
           std::abs(p[2] - b) <= tol;
}

int runTests() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_11", kWidth, kHeight)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    // 布局：偏移与步长由结构体自动得出
    Sorender::VertexLayout<Vertex> layout;
    layout.attribute<&Vertex::position>(0)
        .attribute<&Vertex::color>(1)
        .attribute<&Vertex::tag>(2);
    check(layout.stride() == sizeof(Vertex), "布局步长等于结构体大小");
    const auto &attributes = layout.attributes();
    check(attributes.size() == 3, "布局包含三个属性");
    check(attributes[0].offset == offsetof(Vertex, position) &&
              attributes[1].offset == offsetof(Vertex, color) &&
              attributes[2].offset == offsetof(Vertex, tag),
          "属性偏移与 offsetof 一致");
    check(attributes[2].integer && attributes[2].type == GL_INT, "int 字段映射为整数属性");
    check(!attributes[0].integer && attributes[0].components == 2,
          "vec2 字段映射为 2 分量浮点属性");

    const auto shader = Sorender::Shader::fromSource(
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "layout(location = 1) in vec3 aColor;\n"
        "layout(location = 2) in int aTag;\n"
        "out vec3 vColor;\n"
        "flat out int vTag;\n"
        "void main() {\n"
        "    vColor = aColor;\n"
        "    vTag = aTag;\n"
        "    gl_Position = vec4(aPosition, 0.0, 1.0);\n"
        "}\n",
        "#version 330 core\n"
        "in vec3 vColor;\n"
        "flat in int vTag;\n"
        "out vec4 FragColor;\n"
        "void main() { FragColor = vec4(vColor * float(vTag), 1.0); }\n");
    shader.useShader();

    // 创建网格不得改变调用方的缓冲绑定
    GLint arrayBefore = 0;
    GLint elementBefore = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBefore);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elementBefore);

    // 非索引三角形：(-1,-1) 红、(3,-1) 绿、(-1,3) 蓝，tag = 1
    // 屏幕中心的重心坐标为 (0.5, 0.25, 0.25)，颜色为 (0.5, 0.25, 0.25) => (128, 64, 64)
    const std::vector<Vertex> triangle = {
        {{-1.0f, -1.0f}, {1.0f, 0.0f, 0.0f}, 1},
        {{3.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, 1},
        {{-1.0f, 3.0f}, {0.0f, 0.0f, 1.0f}, 1},
    };
    render::Mesh triangleMesh(layout, std::span<const Vertex>(triangle));
    check(!triangleMesh.indexed() && triangleMesh.vertexCount() == 3,
          "非索引网格的顶点数正确");

    GLint arrayAfter = 0;
    GLint elementAfter = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayAfter);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elementAfter);
    check(arrayAfter == arrayBefore, "创建网格不改变 GL_ARRAY_BUFFER 绑定");
    check(elementAfter == elementBefore, "创建网格不改变 GL_ELEMENT_ARRAY_BUFFER 绑定");

    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    triangleMesh.draw();
    check(near(pixelAt(kWidth / 2, kHeight / 2), 128, 64, 64),
          "非索引网格的颜色插值与整数属性正确");

    // 索引四边形：4 个顶点，两个三角形 {0,1,2} 与 {2,1,3}
    // (-1,-1) 红、(1,-1) 绿、(-1,1) 蓝、(1,1) 白
    const std::vector<Vertex> quad = {
        {{-1.0f, -1.0f}, {1.0f, 0.0f, 0.0f}, 1},
        {{1.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, 1},
        {{-1.0f, 1.0f}, {0.0f, 0.0f, 1.0f}, 1},
        {{1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, 1},
    };
    const std::vector<std::uint32_t> indices = {0, 1, 2, 2, 1, 3};
    render::Mesh quadMesh(layout, std::span<const Vertex>(quad),
                          std::span<const std::uint32_t>(indices));
    check(quadMesh.indexed() && quadMesh.indexCount() == 6, "索引网格的索引数正确");

    // (-0.5,-0.5) 位于第一个三角形：颜色 (0.5, 0.25, 0.25) => (128, 64, 64)
    // (0.5,0.5) 位于第二个三角形：颜色 (0.5, 0.75, 0.75) => (128, 191, 191)
    glClear(GL_COLOR_BUFFER_BIT);
    quadMesh.draw();
    check(near(pixelAt(kWidth / 4, kHeight / 4), 128, 64, 64),
          "索引网格第一个三角形颜色正确");
    check(near(pixelAt(3 * kWidth / 4, 3 * kHeight / 4), 128, 191, 191),
          "索引网格第二个三角形颜色正确");

    // 移动后的网格仍然可以绘制
    render::Mesh moved(std::move(quadMesh));
    glClear(GL_COLOR_BUFFER_BIT);
    moved.draw();
    check(near(pixelAt(kWidth / 4, kHeight / 4), 128, 64, 64), "移动后的网格可以绘制");

    try {
        Sorender::diagnostics::checkError();
    } catch (const std::exception &e) {
        check(false, std::string("GL 错误：") + e.what());
    }

    if (failures == 0) std::cout << "test_11: all checks passed\n";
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
