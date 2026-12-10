#include "core/TextureBinder.h"

#include <stdexcept>
#include <utility>

#include "core/Shader.h"

namespace Sorender {

void TextureBinder::set(std::string_view uniformName, GLuint texture,
                        const Sampler *sampler, GLenum target) {
    Binding binding{std::string(uniformName), texture, target, sampler};
    for (Binding &existing : bindings_) {
        if (existing.uniformName == uniformName) {
            existing = std::move(binding);
            return;
        }
    }
    bindings_.push_back(std::move(binding));
}

void TextureBinder::apply(const Shader &shader) const {
    const auto count = static_cast<GLint>(bindings_.size());
    if (count > maxUnits()) {
        throw std::runtime_error(
            "TextureBinder::apply: 纹理数量超过 GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS");
    }

    for (GLint i = 0; i < count; ++i) {
        const Binding &binding = bindings_[static_cast<std::size_t>(i)];
        const auto unit = static_cast<GLuint>(i);

        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(binding.target, binding.texture);
        if (binding.sampler != nullptr) {
            binding.sampler->bindToUnit(unit);
        } else {
            Sampler::unbindUnit(unit);
        }
        shader.setSampler(binding.uniformName, static_cast<int>(unit));
    }
}

void TextureBinder::unbind() const {
    for (std::size_t i = 0; i < bindings_.size(); ++i) {
        const auto unit = static_cast<GLuint>(i);
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(bindings_[i].target, 0);
        Sampler::unbindUnit(unit);
    }
    glActiveTexture(GL_TEXTURE0);
}

GLint TextureBinder::maxUnits() {
    GLint units = 0;
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &units);
    return units;
}

}  // namespace Sorender
