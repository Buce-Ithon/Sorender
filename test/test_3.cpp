// Uniform 设置（结构体、数组、矩阵、采样器）与类型检查的测试
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "glad/glad.h"

namespace fs = std::filesystem;

namespace {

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

GLint location(GLuint program, const char *name) {
    return glGetUniformLocation(program, name);
}

// 回读 N 个 float，N 必须与 uniform 的实际分量数一致，否则 GL 会越界写入
template <std::size_t N>
std::array<float, N> readFloats(GLuint program, const char *name) {
    std::array<float, N> values{};
    glGetUniformfv(program, location(program, name), values.data());
    return values;
}

float readFloat(GLuint program, const char *name) {
    return readFloats<1>(program, name)[0];
}

GLint readInt(GLuint program, const char *name) {
    GLint value = 0;
    glGetUniformiv(program, location(program, name), &value);
    return value;
}

}  // namespace

int runTests() {
    const fs::path dir = fs::temp_directory_path() / "sorender_test_uniforms";
    fs::remove_all(dir);
    writeFile(dir / "u.vert",
              "#version 330 core\n"
              "layout(location = 0) in vec3 aPos;\n"
              "void main() { gl_Position = vec4(aPos, 1.0); }\n");
    writeFile(dir / "u.frag",
              "#version 330 core\n"
              "struct Light { vec3 color; float intensity; };\n"
              "uniform Light uLight;\n"
              "uniform Light uLights[2];\n"
              "uniform float uWeights[3];\n"
              "uniform vec3 uTint;\n"
              "uniform mat4 uMatrices[2];\n"
              "uniform sampler2D uAlbedo;\n"
              "uniform int uMode;\n"
              "out vec4 FragColor;\n"
              "void main() {\n"
              "    vec3 c = uLight.color * uLight.intensity +\n"
              "             uLights[0].color * uLights[1].intensity;\n"
              "    c += vec3(uWeights[0] + uWeights[1] + uWeights[2]) + uTint;\n"
              "    c += vec3(uMatrices[1][0][0]);\n"
              "    FragColor = vec4(c, 1.0) * texture(uAlbedo, vec2(0.0)) *\n"
              "                float(uMode);\n"
              "}\n");

    const std::string vertex = (dir / "u.vert").string();
    const std::string fragment = (dir / "u.frag").string();

    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_3", 320, 240)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    Sorender::Shader shader(vertex.c_str(), fragment.c_str());
    const GLuint program = shader.getShaderID();

    // 设置 uniform 无需先绑定程序，且不改变当前绑定的程序
    GLint boundBefore = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &boundBefore);
    shader.setFloat("uLight.intensity", 2.5f);
    GLint boundAfter = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &boundAfter);
    check(boundBefore == boundAfter, "设置 uniform 不改变当前绑定的程序");
    check(readFloat(program, "uLight.intensity") == 2.5f, "未绑定程序时设置 uniform 生效");

    // 结构体成员
    shader.setFloat("uLight.intensity", 2.5f);
    check(readFloat(program, "uLight.intensity") == 2.5f, "结构体成员 float");
    shader.setVec3("uLight.color", 0.1f, 0.2f, 0.3f);
    check(readFloats<3>(program, "uLight.color")[0] == 0.1f, "结构体成员 vec3");

    // 结构体数组成员：GL 只列出元素 0，元素 1 通过惰性查询设置
    shader.setVec3("uLights[1].color", glm::vec3(7.0f, 8.0f, 9.0f));
    check(readFloats<3>(program, "uLights[1].color")[2] == 9.0f,
          "结构体数组元素 vec3");

    // 普通数组
    const std::vector<float> weights = {1.0f, 2.0f, 3.0f};
    shader.setFloatArray("uWeights", weights);
    check(readFloat(program, "uWeights[2]") == 3.0f, "float 数组");

    // 矩阵数组
    const std::vector<glm::mat4> matrices = {glm::mat4(1.0f),
                                             glm::mat4(7.0f)};
    shader.setMat4Array("uMatrices", matrices);
    check(readFloats<16>(program, "uMatrices[1]")[0] == 7.0f, "mat4 数组");

    // 采样器与 int
    shader.setSampler("uAlbedo", 3);
    check(readInt(program, "uAlbedo") == 3, "sampler 设置为纹理单元");
    shader.setBool("uMode", true);
    check(readInt(program, "uMode") == 1, "bool 写入 int uniform");

    // 类型错误：应抛出 invalid_argument 并包含 uniform 名称
    std::string error = errorOf([&] { shader.setVec3("uWeights", 1, 2, 3); });
    check(contains(error, "uWeights"), "类型错误信息包含名称");
    check(!error.empty(), "vec3 写入 float 数组时抛出异常");
    check(!errorOf([&] { shader.setInt("uAlbedo", 1); }).empty(),
          "int 写入 sampler 时抛出异常");
    check(!errorOf([&] { shader.setSampler("uTint", 0); }).empty(),
          "sampler 写入 vec3 时抛出异常");

    // 数组越界：应抛出 out_of_range
    const std::vector<float> tooMany = {1.0f, 2.0f, 3.0f, 4.0f};
    check(!errorOf([&] { shader.setFloatArray("uWeights", tooMany); }).empty(),
          "数组写入数量超过声明长度时抛出异常");

    // 未知名称被忽略，不抛出异常
    check(errorOf([&] { shader.setFloat("noSuchUniform", 1.0f); }).empty(),
          "未知 uniform 被忽略");

    // 移动后仍然可以按内省信息检查类型
    Sorender::Shader moved(std::move(shader));
    check(errorOf([&] { moved.setSampler("uAlbedo", 1); }).empty(),
          "移动后 sampler 设置正常");
    check(!errorOf([&] { moved.setInt("uAlbedo", 1); }).empty(),
          "移动后类型检查仍然有效");

    if (failures == 0) std::cout << "test_3: all checks passed\n";
    return failures == 0 ? 0 : 1;
}

int main() {
    try {
        return runTests();
    } catch (const std::exception &e) {
        std::cerr << "Uncaught exception: " << e.what() << '\n';
        return 1;
    }
}
