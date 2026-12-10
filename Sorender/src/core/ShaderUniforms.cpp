#include "core/Shader.h"

#include "glm/gtc/type_ptr.hpp"

namespace Sorender {
namespace {

// 每个 setter 接受的 GL 类型。类型不在列表中时抛出异常
constexpr GLenum kIntTypes[] = {GL_INT, GL_BOOL};
constexpr GLenum kFloatTypes[] = {GL_FLOAT};
constexpr GLenum kVec2Types[] = {GL_FLOAT_VEC2};
constexpr GLenum kVec3Types[] = {GL_FLOAT_VEC3};
constexpr GLenum kVec4Types[] = {GL_FLOAT_VEC4};
constexpr GLenum kMat2Types[] = {GL_FLOAT_MAT2};
constexpr GLenum kMat3Types[] = {GL_FLOAT_MAT3};
constexpr GLenum kMat4Types[] = {GL_FLOAT_MAT4};
constexpr GLenum kSamplerTypes[] = {
    GL_SAMPLER_1D,        GL_SAMPLER_2D,
    GL_SAMPLER_3D,        GL_SAMPLER_CUBE,
    GL_SAMPLER_1D_SHADOW, GL_SAMPLER_2D_SHADOW,
    GL_SAMPLER_1D_ARRAY,  GL_SAMPLER_2D_ARRAY,
    GL_SAMPLER_CUBE_MAP_ARRAY,
    GL_INT_SAMPLER_2D,    GL_UNSIGNED_INT_SAMPLER_2D,
    GL_INT_SAMPLER_3D,    GL_UNSIGNED_INT_SAMPLER_3D,
    GL_INT_SAMPLER_CUBE,  GL_UNSIGNED_INT_SAMPLER_CUBE,
};

}  // namespace

template <typename Direct, typename Bound>
void Shader::writeUniform(Direct &&direct, Bound &&bound) const {
    if (shaderID_ == 0) return;

    if (glProgramUniform1f != nullptr) {
        direct(shaderID_);
        return;
    }

    // 旧版本上下文：临时绑定本程序，写入后恢复之前绑定的程序
    GLint previous = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &previous);
    glUseProgram(shaderID_);
    bound();
    glUseProgram(static_cast<GLuint>(previous));
}

void Shader::setInt(std::string_view name, int value) const {
    const GLint location = resolveUniform(name, kIntTypes, 1);
    writeUniform([&](GLuint p) { glProgramUniform1i(p, location, value); },
                 [&] { glUniform1i(location, value); });
}
void Shader::setBool(std::string_view name, bool value) const {
    setInt(name, value ? 1 : 0);
}
void Shader::setFloat(std::string_view name, float value) const {
    const GLint location = resolveUniform(name, kFloatTypes, 1);
    writeUniform([&](GLuint p) { glProgramUniform1f(p, location, value); },
                 [&] { glUniform1f(location, value); });
}
void Shader::setVec2(std::string_view name, const glm::vec2 &value) const {
    const GLint location = resolveUniform(name, kVec2Types, 1);
    writeUniform([&](GLuint p) {
        glProgramUniform2fv(p, location, 1, glm::value_ptr(value));
    }, [&] { glUniform2fv(location, 1, glm::value_ptr(value)); });
}
void Shader::setVec2(std::string_view name, float x, float y) const {
    setVec2(name, glm::vec2(x, y));
}
void Shader::setVec3(std::string_view name, const glm::vec3 &value) const {
    const GLint location = resolveUniform(name, kVec3Types, 1);
    writeUniform([&](GLuint p) {
        glProgramUniform3fv(p, location, 1, glm::value_ptr(value));
    }, [&] { glUniform3fv(location, 1, glm::value_ptr(value)); });
}
void Shader::setVec3(std::string_view name, float x, float y, float z) const {
    setVec3(name, glm::vec3(x, y, z));
}
void Shader::setVec4(std::string_view name, const glm::vec4 &value) const {
    const GLint location = resolveUniform(name, kVec4Types, 1);
    writeUniform([&](GLuint p) {
        glProgramUniform4fv(p, location, 1, glm::value_ptr(value));
    }, [&] { glUniform4fv(location, 1, glm::value_ptr(value)); });
}
void Shader::setVec4(std::string_view name, float x, float y, float z,
                     float w) const {
    setVec4(name, glm::vec4(x, y, z, w));
}
void Shader::setMat2(std::string_view name, const glm::mat2 &matrix) const {
    const GLint location = resolveUniform(name, kMat2Types, 1);
    writeUniform([&](GLuint p) {
        glProgramUniformMatrix2fv(p, location, 1, GL_FALSE,
                                  glm::value_ptr(matrix));
    }, [&] {
        glUniformMatrix2fv(location, 1, GL_FALSE, glm::value_ptr(matrix));
    });
}
void Shader::setMat3(std::string_view name, const glm::mat3 &matrix) const {
    const GLint location = resolveUniform(name, kMat3Types, 1);
    writeUniform([&](GLuint p) {
        glProgramUniformMatrix3fv(p, location, 1, GL_FALSE,
                                  glm::value_ptr(matrix));
    }, [&] {
        glUniformMatrix3fv(location, 1, GL_FALSE, glm::value_ptr(matrix));
    });
}
void Shader::setMat4(std::string_view name, const glm::mat4 &matrix) const {
    const GLint location = resolveUniform(name, kMat4Types, 1);
    writeUniform([&](GLuint p) {
        glProgramUniformMatrix4fv(p, location, 1, GL_FALSE,
                                  glm::value_ptr(matrix));
    }, [&] {
        glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(matrix));
    });
}

void Shader::setSampler(std::string_view name, int unit) const {
    const GLint location = resolveUniform(name, kSamplerTypes, 1);
    writeUniform([&](GLuint p) { glProgramUniform1i(p, location, unit); },
                 [&] { glUniform1i(location, unit); });
}

// 空数组时 glm::value_ptr 不能取 front()，因此先判空；count 为 0 时 GL 不读取指针
void Shader::setIntArray(std::string_view name,
                         std::span<const int> values) const {
    const GLint location = resolveUniform(name, kIntTypes, values.size());
    const auto count = static_cast<GLsizei>(values.size());
    writeUniform([&](GLuint p) {
        glProgramUniform1iv(p, location, count, values.data());
    }, [&] { glUniform1iv(location, count, values.data()); });
}
void Shader::setFloatArray(std::string_view name,
                           std::span<const float> values) const {
    const GLint location = resolveUniform(name, kFloatTypes, values.size());
    const auto count = static_cast<GLsizei>(values.size());
    writeUniform([&](GLuint p) {
        glProgramUniform1fv(p, location, count, values.data());
    }, [&] { glUniform1fv(location, count, values.data()); });
}
void Shader::setVec2Array(std::string_view name,
                          std::span<const glm::vec2> values) const {
    const GLint location = resolveUniform(name, kVec2Types, values.size());
    const auto count = static_cast<GLsizei>(values.size());
    const GLfloat *data = values.empty() ? nullptr : glm::value_ptr(values.front());
    writeUniform([&](GLuint p) {
        glProgramUniform2fv(p, location, count, data);
    }, [&] { glUniform2fv(location, count, data); });
}
void Shader::setVec3Array(std::string_view name,
                          std::span<const glm::vec3> values) const {
    const GLint location = resolveUniform(name, kVec3Types, values.size());
    const auto count = static_cast<GLsizei>(values.size());
    const GLfloat *data = values.empty() ? nullptr : glm::value_ptr(values.front());
    writeUniform([&](GLuint p) {
        glProgramUniform3fv(p, location, count, data);
    }, [&] { glUniform3fv(location, count, data); });
}
void Shader::setVec4Array(std::string_view name,
                          std::span<const glm::vec4> values) const {
    const GLint location = resolveUniform(name, kVec4Types, values.size());
    const auto count = static_cast<GLsizei>(values.size());
    const GLfloat *data = values.empty() ? nullptr : glm::value_ptr(values.front());
    writeUniform([&](GLuint p) {
        glProgramUniform4fv(p, location, count, data);
    }, [&] { glUniform4fv(location, count, data); });
}
void Shader::setMat3Array(std::string_view name,
                          std::span<const glm::mat3> values) const {
    const GLint location = resolveUniform(name, kMat3Types, values.size());
    const auto count = static_cast<GLsizei>(values.size());
    const GLfloat *data = values.empty() ? nullptr : glm::value_ptr(values.front());
    writeUniform([&](GLuint p) {
        glProgramUniformMatrix3fv(p, location, count, GL_FALSE, data);
    }, [&] { glUniformMatrix3fv(location, count, GL_FALSE, data); });
}
void Shader::setMat4Array(std::string_view name,
                          std::span<const glm::mat4> values) const {
    const GLint location = resolveUniform(name, kMat4Types, values.size());
    const auto count = static_cast<GLsizei>(values.size());
    const GLfloat *data = values.empty() ? nullptr : glm::value_ptr(values.front());
    writeUniform([&](GLuint p) {
        glProgramUniformMatrix4fv(p, location, count, GL_FALSE, data);
    }, [&] { glUniformMatrix4fv(location, count, GL_FALSE, data); });
}

}  // namespace Sorender
