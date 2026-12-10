#include "core/file_utils.h"

#include <memory.h>

#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <stdexcept>

#include "SDL3/SDL.h"
#include "SDL3/SDL_filesystem.h"

namespace Sorender::io {

std::string readTextFile(const std::string &path) {
    // 初始化文件流(缓冲区)
    std::ifstream file(path, std::ios::binary);
    // 文件打开检查
    if (!file) {
        throw std::runtime_error("Unable to open shader file: " + path);
    }

    // 获取文件大小
    file.seekg(0, std::ios::end);
    const std::streamoff size = file.tellg();
    // 文件大小检查
    if (size < 0) {
        throw std::runtime_error(
            "Unable to determine the size of shader file: " + path);
    }
    // 指针拨回文件开头
    file.seekg(0, std::ios::beg);

    // 一次性分配空间并读取
    std::string content(static_cast<std::size_t>(size), '\0');
    // 文件读取检查
    if (size > 0 && !file.read(content.data(), size)) {
        throw std::runtime_error("Failed to read shader file: " + path);
    }

    // 若文件以 UTF-8 BOM 开头，则去掉这三个字节
    if (content.size() >= 3 && content.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        content.erase(0, 3);
    }

    return content;
}

std::filesystem::path getBasePath() {
    // 缓存可执行文件路径
    static const std::filesystem::path cached = [] {
        // 获取可执行文件路径
        const char *base = SDL_GetBasePath();
        if (!base) {
            throw std::runtime_error(
                std::string("Unable to determine application directory: ") +
                SDL_GetError());
        }
        return std::filesystem::path(base);
    }();

    return cached;
}

}  // namespace Sorender::io
