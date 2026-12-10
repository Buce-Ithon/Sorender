#include "core/ShaderCache.h"

#include "SDL3/SDL_log.h"

namespace Sorender {
namespace {

std::string makeKey(const std::filesystem::path &vertexPath,
                    const std::filesystem::path &fragmentPath,
                    const std::vector<std::string> &defines) {
    std::string key = vertexPath.lexically_normal().string();
    key += '\n';
    key += fragmentPath.lexically_normal().string();
    for (const std::string &define : defines) {
        key += '\n';
        key += define;
    }
    return key;
}

}  // namespace

std::shared_ptr<Shader> ShaderCache::load(
    const std::filesystem::path &vertexPath,
    const std::filesystem::path &fragmentPath,
    const std::vector<std::string> &defines) {
    const std::string key = makeKey(vertexPath, fragmentPath, defines);
    if (auto it = shaders_.find(key); it != shaders_.end()) {
        return it->second;
    }

    auto shader = std::make_shared<Shader>(vertexPath.string().c_str(),
                                           fragmentPath.string().c_str(), defines);
    shaders_.emplace(key, shader);
    return shader;
}

std::size_t ShaderCache::reloadOutdated() {
    std::size_t reloaded = 0;
    for (const auto &[key, shader] : shaders_) {
        if (!shader->isOutdated()) continue;

        if (shader->reload()) {
            ++reloaded;
        } else {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Shader 重载失败（%s）：%s", key.c_str(),
                         shader->lastError().c_str());
        }
    }
    return reloaded;
}

}  // namespace Sorender
