// ShaderBinding 的测试：映射检查、增量推送、热重载后的全量推送与类型变化的处理
#include <chrono>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

#include "SorenderParams/ParameterSet.h"
#include "SorenderParams/ShaderBinding.h"
#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "glad/glad.h"
#include "render/FullscreenQuad.h"

namespace fs = std::filesystem;
namespace params = Sorender::params;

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

template <typename Fn>
bool throwsInvalidArgument(Fn &&fn) {
    try {
        fn();
    } catch (const std::invalid_argument &) {
        return true;
    }
    return false;
}

void writeFile(const fs::path &path, const std::string &content) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
}

// 文件修改时间向后推 2 秒，保证热重载能检测到变化
void touch(const fs::path &path) {
    fs::last_write_time(path, fs::last_write_time(path) + std::chrono::seconds(2));
}

// 所有版本都包含同样的 uniform；v2 改变输出，v3 把 uTint 改为 float（类型变化）
// uDerived 由派生 uniform 写入；乘以极小的系数使它参与计算，避免被编译器优化掉
std::string fragmentV1() {
    return "#version 330 core\n"
           "uniform float uAngle;\nuniform vec3 uTint;\nuniform int uMode;\nuniform bool uClip;\n"
           "uniform float uDerived;\n"
           "out vec4 FragColor;\n"
           "void main() { FragColor = vec4(uTint * uAngle * float(uMode) + vec3(uDerived * 1e-9), uClip ? 1.0 : 0.0); }\n";
}

std::string fragmentV2() {
    return "#version 330 core\n"
           "uniform float uAngle;\nuniform vec3 uTint;\nuniform int uMode;\nuniform bool uClip;\n"
           "uniform float uDerived;\n"
           "out vec4 FragColor;\n"
           "void main() { FragColor = vec4(0.5 * uTint * uAngle * float(uMode) + vec3(uDerived * 1e-9), uClip ? 1.0 : 0.0); }\n";
}

std::string fragmentWithFloatTint() {
    return "#version 330 core\n"
           "uniform float uAngle;\nuniform float uTint;\nuniform int uMode;\nuniform bool uClip;\n"
           "uniform float uDerived;\n"
           "out vec4 FragColor;\n"
           "void main() { FragColor = vec4(uTint * uAngle * float(uMode) + uDerived * 1e-9, uClip ? 1.0 : 0.0, 0.0, 1.0); }\n";
}

GLint location(GLuint program, const char *name) { return glGetUniformLocation(program, name); }

float readFloat(GLuint program, const char *name) {
    float value = 0.0f;
    glGetUniformfv(program, location(program, name), &value);
    return value;
}

GLint readInt(GLuint program, const char *name) {
    GLint value = 0;
    glGetUniformiv(program, location(program, name), &value);
    return value;
}

int runTests() {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_14", kWidth, kHeight)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }

    const fs::path dir = fs::temp_directory_path() / "sorender_test_params";
    fs::remove_all(dir);
    const fs::path vertex = dir / "quad.vert";
    const fs::path fragment = dir / "scene.frag";
    writeFile(vertex, std::string(Sorender::render::FullscreenQuad::vertexSource()));
    writeFile(fragment, fragmentV1());

    auto shader = std::make_shared<Sorender::Shader>(vertex.string().c_str(),
                                                     fragment.string().c_str());

    params::ParameterSet set;
    set.add("angle", 2.0f);
    set.add("tint", glm::vec3(1.0f, 0.5f, 0.25f));
    set.add("mode", 1);
    set.add("clip", true);
    set.add("ghost", 0.0f);  // 不在着色器中的参数

    params::ShaderBinding binding(shader, set);
    binding.map("angle", "uAngle");
    binding.map("tint", "uTint");
    binding.map("mode", "uMode");
    binding.map("clip", "uClip");
    binding.map("ghost", "uNotThere");

    // 映射检查
    check(binding.state("ghost") == params::ShaderBinding::MappingState::Missing,
          "不存在的 uniform 记录为 Missing");
    check(binding.state("angle") == params::ShaderBinding::MappingState::Active,
          "类型一致的映射为 Active");
    check(throwsInvalidArgument([&] { binding.map("angle", "uTint"); }),
          "参数类型与 uniform 类型不一致时拒绝映射");
    check(throwsInvalidArgument([&] { binding.map("missing", "uAngle"); }),
          "映射不存在的参数时抛出异常");
    check(!binding.issues().empty(), "issues 报告缺失的 uniform");

    // 首次同步：推送全部 Active 映射（4 个）
    check(binding.sync() == 4, "首次同步推送全部 Active 映射");
    GLuint program = shader->getShaderID();
    check(readFloat(program, "uAngle") == 2.0f, "float 值已写入着色器");
    glm::vec3 tintValue(0.0f);
    glGetUniformfv(program, location(program, "uTint"), &tintValue.x);
    check(tintValue.x == 1.0f && tintValue.y == 0.5f && tintValue.z == 0.25f,
          "vec3 值已写入着色器");
    check(readInt(program, "uMode") == 1, "int 值已写入着色器");
    check(readInt(program, "uClip") == 1, "bool 值已写入着色器");

    // 增量推送：没有变化时不推送
    check(binding.sync() == 0, "未变化的参数不重复推送");

    // 只改一个参数：只推送一个 uniform
    set.set("angle", 3.0f);
    check(binding.sync() == 1, "只推送变化的参数");
    check(readFloat(program, "uAngle") == 3.0f, "变化后的值已写入着色器");

    // 热重载：程序对象改变，全部参数重新推送，并保留参数集合中的值
    writeFile(fragment, fragmentV2());
    touch(fragment);
    check(shader->reload(), "重载成功");
    const GLuint reloaded = shader->getShaderID();
    check(reloaded != program, "重载后程序对象改变");
    check(binding.sync() == 4, "程序改变后全部映射重新推送");
    check(readFloat(reloaded, "uAngle") == 3.0f, "重载后 float 值仍然生效");
    check(readInt(reloaded, "uMode") == 1, "重载后 int 值仍然生效");
    check(binding.issues().size() == 1, "重载后映射不变，只报告缺失的 uniform");

    // 类型变化：uTint 从 vec3 变为 float，映射降级为 Mismatch，不抛出异常，也不推送
    writeFile(fragment, fragmentWithFloatTint());
    touch(fragment);
    check(shader->reload(), "类型变化后的重载成功");
    std::size_t pushed = 0;
    check(
        [&] {
            try {
                pushed = binding.sync();
                return true;
            } catch (const std::exception &) {
                return false;
            }
        }(),
        "类型变化时 sync 不抛出异常");
    check(binding.state("tint") == params::ShaderBinding::MappingState::Mismatch,
          "类型变化后映射标记为 Mismatch");
    check(pushed == 3, "Mismatch 的映射不推送");
    bool reportsMismatch = false;
    for (const std::string &issue : binding.issues()) {
        if (issue.find("uTint") != std::string::npos) reportsMismatch = true;
    }
    check(reportsMismatch, "issues 报告类型不一致的 uniform");

    // 恢复为 vec3：映射重新变为 Active，并重新推送
    writeFile(fragment, fragmentV1());
    touch(fragment);
    check(shader->reload(), "恢复后的重载成功");
    check(binding.sync() == 4, "类型恢复后映射重新推送");
    check(binding.state("tint") == params::ShaderBinding::MappingState::Active,
          "类型恢复后映射重新变为 Active");

    // 重载失败：保留原来的程序，错误信息可读取
    writeFile(fragment, "#version 330 core\nthis is not glsl\n");
    touch(fragment);
    check(!shader->reload(), "编译错误时重载失败");
    check(!shader->lastError().empty(), "失败时记录错误信息");
    check(binding.sync() == 0, "重载失败后程序不变，参数不重复推送");

    // 派生 uniform：由参数计算得出，输入不变时不重算
    writeFile(fragment, fragmentV1());
    touch(fragment);
    check(shader->reload(), "恢复为正确的着色器");

    params::ParameterSet derivedSet;
    derivedSet.add("angle", 2.0f);
    derivedSet.add("gain", 1.0f);
    auto derivedShader = std::make_shared<Sorender::Shader>(vertex.string().c_str(),
                                                            fragment.string().c_str());
    params::ShaderBinding derivedBinding(derivedShader, derivedSet);
    int writes = 0;
    const auto writer = [&writes](const Sorender::Shader &s, const params::ParameterSet &p) {
        ++writes;
        s.setFloat("uDerived", p.get<float>("angle") * p.get<float>("gain"));
    };
    derivedBinding.derive("uDerived", {"angle", "gain"}, writer);
    check(derivedBinding.sync() == 1, "派生 uniform 在首次同步时计算");
    check(writes == 1, "派生的写入函数被调用一次");
    const GLuint derivedProgram = derivedShader->getShaderID();
    check(readFloat(derivedProgram, "uDerived") == 2.0f, "派生 uniform 的值正确");
    check(derivedBinding.sync() == 0 && writes == 1, "输入不变时不重新计算");

    derivedSet.set("gain", 3.0f);
    check(derivedBinding.sync() == 1 && writes == 2, "输入改变时重新计算");
    check(readFloat(derivedProgram, "uDerived") == 6.0f, "派生 uniform 随输入更新");

    check(throwsInvalidArgument([&] { derivedBinding.derive("uDerived", {"nothere"}, writer); }),
          "派生的输入参数不存在时抛出异常");
    check(throwsInvalidArgument([&] { derivedBinding.derive("uDerived", {}, writer); }),
          "派生没有输入参数时抛出异常");

    derivedBinding.derive("uNope", {"angle"}, writer);
    bool reportsNope = false;
    for (const std::string &issue : derivedBinding.issues()) {
        if (issue.find("uNope") != std::string::npos) reportsNope = true;
    }
    check(reportsNope, "不存在的派生 uniform 被报告");

    // 参数被移除：派生跳过，映射变为 Missing，不访问已删除的参数
    derivedSet.removePrefix("gain");
    const int writesBeforeRemoval = writes;
    check(derivedBinding.sync() == 0 && writes == writesBeforeRemoval,
          "派生的输入被移除后跳过计算");
    bool reportsGain = false;
    for (const std::string &issue : derivedBinding.issues()) {
        if (issue.find("gain") != std::string::npos) reportsGain = true;
    }
    check(reportsGain, "被移除的输入参数被报告");

    derivedBinding.map("angle", "uAngle");
    check(derivedBinding.sync() == 1 && readFloat(derivedProgram, "uAngle") == 2.0f,
          "映射的参数可以正常推送");
    derivedSet.removePrefix("angle");
    derivedBinding.sync();
    check(derivedBinding.state("angle") == params::ShaderBinding::MappingState::Missing,
          "映射的参数被移除后映射变为 Missing");

    if (failures == 0) std::cout << "test_14: all checks passed\n";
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
