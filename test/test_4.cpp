// UBO 封装、binding point 连接与 std140 布局检查的测试
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "core/UniformBlock.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"

namespace fs = std::filesystem;
namespace diag = Sorender::diagnostics;

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 240;

// 与 GLSL 中 layout(std140) uniform Camera 对应
struct Camera {
    glm::mat4 view;
    glm::mat4 projection;
    alignas(16) glm::vec3 position;
};
static_assert(sizeof(Camera) == 144, "Camera 应为 144 字节");

const Sorender::Shader::BlockMember kMembers[] = {
    {"view", offsetof(Camera, view)},
    {"projection", offsetof(Camera, projection)},
    {"position", offsetof(Camera, position)},
};

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

template <typename Fn>
std::string errorOf(Fn &&fn) {
    try {
        fn();
    } catch (const std::exception &e) {
        return e.what();
    }
    return "";
}

bool contains(const std::string &text, const std::string &needle) {
    return text.find(needle) != std::string::npos;
}

void writeFile(const fs::path &path, const std::string &content) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
}

// 用 gl_VertexID 生成覆盖屏幕的三角形，不需要顶点缓冲区
const char *kVertexSource =
    "#version 330 core\n"
    "void main() {\n"
    "    ivec2 p = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
    "    gl_Position = vec4(vec2(p) * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

// 两个着色器都读取同一个 UBO。view/projection 参与计算（取单位矩阵时结果为 0），
// 保证它们不会被优化掉，从而布局检查覆盖全部成员
const char *kFragmentA =
    "#version 330 core\n"
    "layout(std140) uniform Camera {\n"
    "    mat4 view;\n"
    "    mat4 projection;\n"
    "    vec3 position;\n"
    "};\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    float keep = view[0][0] + projection[0][0] - 2.0;\n"
    "    FragColor = vec4(position + vec3(keep), 1.0);\n"
    "}\n";

const char *kFragmentB =
    "#version 330 core\n"
    "layout(std140) uniform Camera {\n"
    "    mat4 view;\n"
    "    mat4 projection;\n"
    "    vec3 position;\n"
    "};\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    float keep = view[0][0] + projection[0][0] - 2.0;\n"
    "    FragColor = vec4(1.0 - position + vec3(keep), 1.0);\n"
    "}\n";

// 绘制一帧并读取屏幕中心的像素
std::array<unsigned char, 4> drawAndRead(const Sorender::Shader &shader) {
    shader.useShader();
    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    std::array<unsigned char, 4> pixel{};
    glReadPixels(kWidth / 2, kHeight / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                 pixel.data());
    return pixel;
}

bool isColor(const std::array<unsigned char, 4> &pixel, unsigned char r,
             unsigned char g, unsigned char b) {
    return pixel[0] == r && pixel[1] == g && pixel[2] == b;
}

}  // namespace

int main() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_4", kWidth, kHeight)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    GLuint vao = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    const fs::path dir = fs::temp_directory_path() / "sorender_test_ubo";
    fs::remove_all(dir);
    writeFile(dir / "v.vert", kVertexSource);
    writeFile(dir / "a.frag", kFragmentA);
    writeFile(dir / "b.frag", kFragmentB);
    const std::string vertex = (dir / "v.vert").string();
    const std::string fragmentA = (dir / "a.frag").string();
    const std::string fragmentB = (dir / "b.frag").string();

    Sorender::Shader shaderA(vertex.c_str(), fragmentA.c_str());
    Sorender::Shader shaderB(vertex.c_str(), fragmentB.c_str());

    // 一个 UBO 连接到 binding point 0，两个着色器共享它
    Sorender::UniformBlock<Camera> camera(0);
    camera.set(Camera{glm::mat4(1.0f), glm::mat4(1.0f), glm::vec3(1.0f, 0.0f, 1.0f)});
    camera.attach(shaderA, "Camera", kMembers);
    camera.attach(shaderB, "Camera", kMembers);
    camera.bind();

    // 初始 position = (1,0,1)：A 输出 (1,0,1)，B 输出 (0,1,0)
    check(isColor(drawAndRead(shaderA), 255, 0, 255), "着色器 A 读取 UBO 初始值");
    check(isColor(drawAndRead(shaderB), 0, 255, 0), "着色器 B 读取同一个 UBO");

    // 更新 UBO 后，两个着色器都应看到新值，无需重新设置 uniform
    camera.set(Camera{glm::mat4(1.0f), glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f)});
    check(isColor(drawAndRead(shaderA), 0, 255, 0), "更新后着色器 A 读取新值");
    check(isColor(drawAndRead(shaderB), 255, 0, 255), "更新后着色器 B 读取新值");

    // 布局不一致：offset 与 GLSL std140 不同，应抛出异常并包含成员名
    const Sorender::Shader::BlockMember wrong[] = {{"projection", 0}};
    const std::string layoutError =
        errorOf([&] { camera.attach(shaderA, "Camera", wrong); });
    check(contains(layoutError, "projection"), "布局不一致时报告成员名");

    // 数据大小不足：GLSL 块需要约 140 字节以上，这里只提供 16 字节
    const std::string sizeError =
        errorOf([&] { shaderA.bindUniformBlock("Camera", 0, 16); });
    check(contains(sizeError, "Camera"), "块大小不足时抛出异常");

    // 不存在的 block 被忽略
    check(errorOf([&] { shaderA.bindUniformBlock("NoSuchBlock", 1, 144); }).empty(),
          "未知 uniform block 被忽略");

    glDeleteVertexArrays(1, &vao);

    try {
        diag::checkError();
    } catch (const std::exception &e) {
        check(false, std::string("GL 错误：") + e.what());
    }

    if (failures == 0) std::cout << "test_4: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
