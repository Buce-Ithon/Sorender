// Shader 预处理（#include / #define）与编译日志映射的测试
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "core/ShaderPreprocessor.h"

namespace fs = std::filesystem;
namespace detail = Sorender::detail;

namespace {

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

bool contains(const std::string &text, const std::string &needle) {
    return text.find(needle) != std::string::npos;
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

fs::path makeShaderDir() {
    const fs::path dir = fs::temp_directory_path() / "sorender_test_shaders";
    fs::remove_all(dir);
    writeFile(dir / "common" / "base.glsl",
              "vec3 base() { return vec3(1.0); }\n");
    writeFile(dir / "common" / "color.glsl",
              "#include \"base.glsl\"\n"
              "vec3 color() { return base() * 0.5; }\n");
    writeFile(dir / "good.vert",
              "#version 330 core\n"
              "layout(location = 0) in vec3 aPos;\n"
              "void main() { gl_Position = vec4(aPos, 1.0); }\n");
    writeFile(dir / "good.frag",
              "#version 330 core\n"
              "#include \"common/color.glsl\"\n"
              "#include \"common/base.glsl\"\n"
              "out vec4 FragColor;\n"
              "void main() {\n"
              "#ifdef USE_TINT\n"
              "    FragColor = vec4(color(), 1.0);\n"
              "#else\n"
              "    FragColor = vec4(0.0);\n"
              "#endif\n"
              "}\n");
    writeFile(dir / "bad.frag",
              "#version 330 core\n"
              "#include \"common/base.glsl\"\n"
              "out vec4 FragColor;\n"
              "void main() {\n"
              "    FragColor = undefinedSymbol;\n"
              "}\n");
    writeFile(dir / "missing.frag",
              "#version 330 core\n"
              "#include \"nope.glsl\"\n"
              "out vec4 FragColor;\n"
              "void main() { FragColor = vec4(1.0); }\n");
    return dir;
}

void testPreprocess(const fs::path &dir) {
    const auto shader =
        detail::preprocessShader(dir / "good.frag", {"USE_TINT"});

    check(!contains(shader.source, "#include"), "#include 已被展开");
    check(contains(shader.source, "#define USE_TINT"), "注入了 #define");
    check(shader.source.find("#version") < shader.source.find("#define USE_TINT"),
          "#define 位于 #version 之后");
    check(shader.source.find("#version") == 0, "#version 仍在第一行");

    // base.glsl 同时被直接包含和间接包含，只应展开一次
    const auto first = shader.source.find("vec3 base()");
    check(first != std::string::npos &&
              shader.source.find("vec3 base()", first + 1) == std::string::npos,
          "同一文件只展开一次");

    check(shader.sourceNames.size() == 3, "展开了 3 个源文件");
    check(!shader.sourceNames.empty() &&
              contains(shader.sourceNames[0], "good.frag"),
          "编号 0 为根文件");
}

void testMissingInclude(const fs::path &dir) {
    const std::string error = errorOf(
        [&] { detail::preprocessShader(dir / "missing.frag", {}); });
    check(contains(error, "nope.glsl"), "缺失文件的错误信息包含文件名");
    check(contains(error, "missing.frag:2"), "错误信息包含包含处的位置");
}

void testLogMapping(const fs::path &dir) {
    const auto shader = detail::preprocessShader(dir / "bad.frag", {});

    const std::string nvidia = detail::mapShaderLog(
        "0(5) : error C1008: undefined variable", shader);
    check(contains(nvidia, "bad.frag:5 : error"), "NVIDIA 格式日志被映射");

    const std::string mesa = detail::mapShaderLog(
        "ERROR: 0:5: 'undefinedSymbol' : undeclared identifier", shader);
    check(contains(mesa, "ERROR: "), "Mesa 格式保留严重级别");
    check(contains(mesa, "bad.frag:5: 'undefinedSymbol'"),
          "Mesa 格式日志被映射");

    const std::string plain = detail::mapShaderLog("no location here", shader);
    check(plain == "no location here\n", "无位置信息的日志原样保留");
}

void testShaderCompile(const fs::path &dir) {
    const std::string vertex = (dir / "good.vert").string();
    const std::string fragment = (dir / "good.frag").string();
    const std::string badFragment = (dir / "bad.frag").string();

    Sorender::Shader good(vertex.c_str(), fragment.c_str(), {"USE_TINT"});
    check(good.isLinked(), "带 include 与 define 的 Shader 可以链接");

    const std::string error = errorOf([&] {
        Sorender::Shader bad(vertex.c_str(), badFragment.c_str());
    });
    check(contains(error, "bad.frag:5"), "编译错误映射到 bad.frag:5");
}

}  // namespace

int main() {
    const fs::path dir = makeShaderDir();
    testPreprocess(dir);
    testMissingInclude(dir);
    testLogMapping(dir);

    // 着色器编译需要 GL 上下文
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("test_3", 320, 240)) {
        std::cerr << "Window init failed: " << window.getError() << '\n';
        return 1;
    }
    testShaderCompile(dir);

    if (failures == 0) std::cout << "test_3: all checks passed\n";
    return failures == 0 ? 0 : 1;
}