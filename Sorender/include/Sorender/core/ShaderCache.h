#ifndef CORE_SHADER_CACHE_H
#define CORE_SHADER_CACHE_H

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/Shader.h"

namespace Sorender {

// Shader 缓存：相同的源文件与 defines 只编译一次，返回共享的 Shader。
// 配合 reloadOutdated 使用，可以在文件修改后统一重载所有使用中的着色器。
class ShaderCache {
public:
    // 查找或创建。键由规范化后的路径与 defines 组成，不同的 defines 得到不同的程序
    [[nodiscard]] std::shared_ptr<Shader> load(
        const std::filesystem::path &vertexPath,
        const std::filesystem::path &fragmentPath,
        const std::vector<std::string> &defines = {});

    // 重载所有已过期的着色器，返回成功重载的数量。
    // 失败的着色器保留原来的程序，错误通过 SDL 日志输出，下次调用时会再次尝试
    std::size_t reloadOutdated();

    [[nodiscard]] std::size_t size() const noexcept { return shaders_.size(); }

    void clear() noexcept { shaders_.clear(); }

private:
    std::unordered_map<std::string, std::shared_ptr<Shader>> shaders_;
};

}  // namespace Sorender

#endif  // CORE_SHADER_CACHE_H
