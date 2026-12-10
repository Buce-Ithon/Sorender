#ifndef CORE_SHADER_PREPROCESSOR_H
#define CORE_SHADER_PREPROCESSOR_H

#include <filesystem>
#include <string>
#include <vector>

namespace Sorender::detail {

// 展开 #include 与注入宏之后的 GLSL 源码。
// 源码中的 #line 指令以 sourceNames 的下标作为文件编号。
struct PreprocessedShader {
    std::string source;
    std::vector<std::string> sourceNames;
};

// 展开 #include：路径相对于包含它的文件，同一文件只展开一次（无需 include guard）。
// 在 #version 之后注入 defines，每一项形如 "NAME" 或 "NAME VALUE"。
PreprocessedShader preprocessShader(const std::filesystem::path &path,
                                    const std::vector<std::string> &defines);

// 把驱动编译日志中的 "编号(行)" 或 "编号:行" 替换为 "文件名:行"
std::string mapShaderLog(const std::string &log,
                         const PreprocessedShader &shader);

}  // namespace Sorender::detail

#endif  // CORE_SHADER_PREPROCESSOR_H
