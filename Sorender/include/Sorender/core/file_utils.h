#ifndef CORE_FILE_UTILS_H
#define CORE_FILE_UTILS_H

#include <filesystem>
#include <string>

namespace Sorender::io {

std::string readTextFile(const std::string &path);

std::filesystem::path getBasePath();

template <typename... Parts>
std::filesystem::path resolvePath(Parts &&...parts) {
    std::filesystem::path p = getBasePath();
    ((p /= std::filesystem::path(std::forward<Parts>(parts))), ...);
    return p;
};

}  // namespace Sorender::io

#endif  // CORE_FILE_UTILS_H
