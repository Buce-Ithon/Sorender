#ifndef CORE_GL_OBJECTS_BETTER_H
#define CORE_GL_OBJECTS_BETTER_H

#include <glad/glad.h>

#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

#include "core/GLBuffer.h"
#include "core/Texture2D.h"

namespace Sorender {

// ---------- 策略：描述各对象的创建、删除和绑定 ----------
struct RenderbufferTraits {
    static void create(GLuint &id) { glGenRenderbuffers(1, &id); }
    static void destroy(GLuint id) noexcept { glDeleteRenderbuffers(1, &id); }
    static void bind(GLuint id) { glBindRenderbuffer(GL_RENDERBUFFER, id); }
};

struct FramebufferTraits {
    static void create(GLuint &id) { glGenFramebuffers(1, &id); }
    static void destroy(GLuint id) noexcept { glDeleteFramebuffers(1, &id); }
    static void bind(GLuint id) { glBindFramebuffer(GL_FRAMEBUFFER, id); }
};

struct VertexArrayTraits {
    static void create(GLuint &id) { glGenVertexArrays(1, &id); }
    static void destroy(GLuint id) noexcept { glDeleteVertexArrays(1, &id); }
    static void bind(GLuint id) { glBindVertexArray(id); }
};

// ---------- 通用基类 ----------
template <typename Traits>
class GLObject {
public:
    GLObject() { Traits::create(id_); }
    explicit GLObject(GLuint id) noexcept : id_(id) {}
    ~GLObject() { reset(); }

    GLObject(const GLObject &) = delete;
    GLObject &operator=(const GLObject &) = delete;

    GLObject(GLObject &&other) noexcept : id_(std::exchange(other.id_, 0)) {}
    GLObject &operator=(GLObject &&other) noexcept {
        if (this != &other) {
            reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    [[nodiscard]] GLuint id() const noexcept { return id_; }

    void bind() const {
        if (id_ == 0) throw std::logic_error("GLObject::bind: 对象无效");
        Traits::bind(id_);
    }

    void reset() noexcept {
        if (id_ != 0) Traits::destroy(id_);
        id_ = 0;
    }

private:
    GLuint id_ = 0;
};

// ---------- 具体类型 ----------

class Renderbuffer : public GLObject<RenderbufferTraits> {
public:
    using Base = GLObject<RenderbufferTraits>;
    using Base::Base;

    void storage(GLsizei width, GLsizei height, GLenum internalFormat) {
        bind();
        glRenderbufferStorage(GL_RENDERBUFFER, internalFormat, width, height);
    }
};

// 析构时恢复调用前绑定的帧缓冲，使操作不改变调用方的绑定状态
class FramebufferBindingGuard {
public:
    FramebufferBindingGuard() {
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous_);
    }
    ~FramebufferBindingGuard() {
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous_));
    }

    FramebufferBindingGuard(const FramebufferBindingGuard &) = delete;
    FramebufferBindingGuard &operator=(const FramebufferBindingGuard &) = delete;

private:
    GLint previous_ = 0;
};

class Framebuffer : public GLObject<FramebufferTraits> {
public:
    using Base = GLObject<FramebufferTraits>;
    using Base::Base;

    void attachTexture(GLenum attachment, const Texture2D &texture,
                       GLint level = 0) {
        FramebufferBindingGuard restore;
        bind();
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D,
                               texture.id(), level);
    }

    void attachRenderbuffer(GLenum attachment, const Renderbuffer &rbo) {
        FramebufferBindingGuard restore;
        bind();
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachment, GL_RENDERBUFFER,
                                  rbo.id());
    }

    [[nodiscard]] bool isComplete() const {
        FramebufferBindingGuard restore;
        bind();
        return glCheckFramebufferStatus(GL_FRAMEBUFFER) ==
               GL_FRAMEBUFFER_COMPLETE;
    }
};

// 临时绑定 VAO，析构时恢复调用前的绑定
class VertexArrayBindingGuard {
public:
    explicit VertexArrayBindingGuard(GLuint id) {
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previous_);
        glBindVertexArray(id);
    }
    ~VertexArrayBindingGuard() {
        glBindVertexArray(static_cast<GLuint>(previous_));
    }

    VertexArrayBindingGuard(const VertexArrayBindingGuard &) = delete;
    VertexArrayBindingGuard &operator=(const VertexArrayBindingGuard &) = delete;

private:
    GLint previous_ = 0;
};

// 顶点数组对象：记录属性布局与缓冲关联。
// 布局设置有两条路径：GL 4.3 使用分离式属性（格式、绑定点、缓冲各自设置），
// 旧版本使用 glVertexAttribPointer 直接记录。所有设置函数都会恢复调用前的绑定。
class VertexArray : public GLObject<VertexArrayTraits> {
public:
    using Base = GLObject<VertexArrayTraits>;
    using Base::Base;

    // GL 4.3：设置属性的格式，并把它关联到绑定点 bindingIndex
    void setAttributeFormat(GLuint location, GLuint bindingIndex, GLint components,
                            GLenum type, bool normalized, bool integer,
                            std::size_t relativeOffset) const {
        VertexArrayBindingGuard vao(id());
        if (integer) {
            glVertexAttribIFormat(location, components, type,
                                  static_cast<GLuint>(relativeOffset));
        } else {
            glVertexAttribFormat(location, components, type,
                                 normalized ? GL_TRUE : GL_FALSE,
                                 static_cast<GLuint>(relativeOffset));
        }
        glVertexAttribBinding(location, bindingIndex);
        glEnableVertexAttribArray(location);
    }

    // GL 4.3：把缓冲绑定到绑定点，offset 为缓冲内的起始字节，stride 为顶点步长
    void bindVertexBuffer(GLuint bindingIndex, const Buffer &buffer,
                          std::size_t offset, GLsizei stride) const {
        checkArrayBuffer(buffer, "VertexArray::bindVertexBuffer");
        VertexArrayBindingGuard vao(id());
        glBindVertexBuffer(bindingIndex, buffer.id(),
                           static_cast<GLintptr>(offset), stride);
    }

    // 旧版本（3.3）：直接记录属性指针。缓冲只在调用期间临时绑定
    void setAttributePointer(GLuint location, GLint components, GLenum type,
                             bool normalized, bool integer, GLsizei stride,
                             std::size_t offset, const Buffer &buffer) const {
        checkArrayBuffer(buffer, "VertexArray::setAttributePointer");
        VertexArrayBindingGuard vao(id());
        BufferBindingGuard array(BufferTarget::Array);
        buffer.bind();
        if (integer) {
            glVertexAttribIPointer(location, components, type, stride,
                                   reinterpret_cast<const void *>(offset));
        } else {
            glVertexAttribPointer(location, components, type,
                                  normalized ? GL_TRUE : GL_FALSE, stride,
                                  reinterpret_cast<const void *>(offset));
        }
        glEnableVertexAttribArray(location);
    }

    // 索引缓冲的绑定属于 VAO 状态，因此必须在 VAO 绑定期间设置
    void setElementBuffer(const Buffer &ebo) const {
        if (ebo.target() != BufferTarget::ElementArray) {
            throw std::invalid_argument(
                "VertexArray::setElementBuffer: 需要 ElementArray 类型的缓冲区");
        }
        GLint previousElement = 0;
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &previousElement);
        {
            VertexArrayBindingGuard vao(id());
            ebo.bind();
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(previousElement));
    }

private:
    static void checkArrayBuffer(const Buffer &buffer, const char *where) {
        if (buffer.target() != BufferTarget::Array) {
            throw std::invalid_argument(std::string(where) +
                                        ": 需要 Array 类型的缓冲区");
        }
    }
};

}  // namespace Sorender

#endif  // CORE_GL_OBJECTS_BETTER_H
