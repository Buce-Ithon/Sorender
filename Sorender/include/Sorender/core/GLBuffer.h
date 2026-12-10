#ifndef CORE_GL_BUFFER_H
#define CORE_GL_BUFFER_H

#include <cstddef>
#include <span>
#include <stdexcept>
#include <utility>

#include "glad/glad.h"

namespace Sorender {

enum class BufferTarget : GLenum {
    Array = GL_ARRAY_BUFFER,                  // VBO
    ElementArray = GL_ELEMENT_ARRAY_BUFFER,   // EBO
    Uniform = GL_UNIFORM_BUFFER,              // UBO
    ShaderStorage = GL_SHADER_STORAGE_BUFFER  // SSBO
};

// 析构时恢复调用前绑定到指定目标的缓冲，使操作不改变调用方的绑定状态
class BufferBindingGuard {
public:
    explicit BufferBindingGuard(BufferTarget target) : target_(target) {
        glGetIntegerv(query(target_), &previous_);
    }
    ~BufferBindingGuard() {
        glBindBuffer(static_cast<GLenum>(target_), static_cast<GLuint>(previous_));
    }

    BufferBindingGuard(const BufferBindingGuard &) = delete;
    BufferBindingGuard &operator=(const BufferBindingGuard &) = delete;

private:
    static GLenum query(BufferTarget target) {
        switch (target) {
            case BufferTarget::Array: return GL_ARRAY_BUFFER_BINDING;
            case BufferTarget::ElementArray: return GL_ELEMENT_ARRAY_BUFFER_BINDING;
            case BufferTarget::Uniform: return GL_UNIFORM_BUFFER_BINDING;
            case BufferTarget::ShaderStorage: return GL_SHADER_STORAGE_BUFFER_BINDING;
        }
        throw std::logic_error("BufferBindingGuard: 未知的缓冲目标");
    }

    BufferTarget target_;
    GLint previous_ = 0;
};

class Buffer {
public:
    explicit Buffer(BufferTarget target) : target_(target) {
        glGenBuffers(1, &id_);
    }
    ~Buffer() { reset(); }

    Buffer(const Buffer &) = delete;
    Buffer &operator=(const Buffer &) = delete;

    Buffer(Buffer &&other) noexcept
        : id_(std::exchange(other.id_, 0)),
          target_(other.target_),
          size_(std::exchange(other.size_, 0)) {}

    Buffer &operator=(Buffer &&other) noexcept {
        if (this != &other) {
            reset();
            id_ = std::exchange(other.id_, 0);
            target_ = other.target_;
            size_ = std::exchange(other.size_, 0);
        }
        return *this;
    }

    [[nodiscard]] GLuint id() const noexcept { return id_; }
    [[nodiscard]] BufferTarget target() const noexcept { return target_; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }  // 字节数

    // 绑定到目标，会改变全局绑定状态。只在需要持续绑定时使用，例如 VAO 的设置或 glDraw 前
    void bind() const { glBindBuffer(static_cast<GLenum>(target_), id_); }

    // 绑定到指定的索引点，用于 UBO/SSBO
    void bindBase(GLuint index) const {
        glBindBufferBase(static_cast<GLenum>(target_), index, id_);
    }

    // 重新分配存储并上传全部数据。调用后恢复原来的绑定
    template <typename T>
    void upload(std::span<const T> data, GLenum usage = GL_STATIC_DRAW) {
        BufferBindingGuard restore(target_);
        bind();
        size_ = data.size_bytes();
        glBufferData(static_cast<GLenum>(target_),
                     static_cast<GLsizeiptr>(size_), data.data(), usage);
    }

    // 覆盖已有存储中的一段数据，不重新分配，也不改变缓冲区大小。调用后恢复原来的绑定
    template <typename T>
    void update(std::size_t byteOffset, std::span<const T> data) {
        if (byteOffset + data.size_bytes() > size_) {
            throw std::out_of_range("Buffer::update: 写入范围超出缓冲区大小");
        }
        BufferBindingGuard restore(target_);
        bind();
        glBufferSubData(static_cast<GLenum>(target_),
                        static_cast<GLintptr>(byteOffset),
                        static_cast<GLsizeiptr>(data.size_bytes()), data.data());
    }

    void reset() noexcept {
        if (id_ != 0) {
            glDeleteBuffers(1, &id_);
        }
        id_ = 0;
        size_ = 0;
    }

private:
    GLuint id_ = 0;
    BufferTarget target_;
    std::size_t size_ = 0;
};

}  // namespace Sorender

#endif  // CORE_GL_BUFFER_H
