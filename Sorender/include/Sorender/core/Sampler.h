#ifndef CORE_SAMPLER_H
#define CORE_SAMPLER_H

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <utility>

namespace Sorender {

// Sampler 对象：将过滤方式和环绕方式从纹理中分离，同一纹理可配合不同采样参数
class Sampler {
public:
    Sampler() {
        glGenSamplers(1, &id_);
        setFilter(GL_LINEAR, GL_LINEAR);
        setWrap(GL_REPEAT, GL_REPEAT);
    }
    ~Sampler() { reset(); }

    Sampler(const Sampler &) = delete;
    Sampler &operator=(const Sampler &) = delete;

    Sampler(Sampler &&other) noexcept : id_(std::exchange(other.id_, 0)) {}
    Sampler &operator=(Sampler &&other) noexcept {
        if (this != &other) {
            reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    [[nodiscard]] GLuint id() const noexcept { return id_; }

    void setFilter(GLenum minFilter, GLenum magFilter) {
        glSamplerParameteri(id_, GL_TEXTURE_MIN_FILTER,
                            static_cast<GLint>(minFilter));
        glSamplerParameteri(id_, GL_TEXTURE_MAG_FILTER,
                            static_cast<GLint>(magFilter));
    }

    void setWrap(GLenum wrapS, GLenum wrapT) {
        glSamplerParameteri(id_, GL_TEXTURE_WRAP_S, static_cast<GLint>(wrapS));
        glSamplerParameteri(id_, GL_TEXTURE_WRAP_T, static_cast<GLint>(wrapT));
    }

    // 配合 GL_CLAMP_TO_BORDER 使用
    void setBorderColor(const glm::vec4 &color) {
        glSamplerParameterfv(id_, GL_TEXTURE_BORDER_COLOR, &color[0]);
    }

    // 将本采样器绑定到指定的 texture unit
    void bindToUnit(GLuint unit) const { glBindSampler(unit, id_); }

    // 解除指定 texture unit 上的采样器，恢复纹理自身的采样参数
    static void unbindUnit(GLuint unit) noexcept { glBindSampler(unit, 0); }

    void reset() noexcept {
        if (id_ != 0) glDeleteSamplers(1, &id_);
        id_ = 0;
    }

private:
    GLuint id_ = 0;
};

}  // namespace Sorender

#endif  // CORE_SAMPLER_H
