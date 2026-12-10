#ifndef CORE_VERTEX_LAYOUT_H
#define CORE_VERTEX_LAYOUT_H

#include <cstddef>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include "glad/glad.h"
#include "glm/glm.hpp"

namespace Sorender {

// 一个顶点属性：对应 shader 的 location，以及在顶点结构体中的字节偏移
struct VertexAttribute {
    GLuint location;
    GLint components;
    GLenum type;
    bool integer;
    std::size_t offset;
};

namespace detail {

// C++ 字段类型到 GL 属性类型的映射
template <typename T>
struct AttributeTraits;

template <>
struct AttributeTraits<float> {
    static constexpr GLint components = 1;
    static constexpr GLenum type = GL_FLOAT;
    static constexpr bool integer = false;
};
template <>
struct AttributeTraits<glm::vec2> {
    static constexpr GLint components = 2;
    static constexpr GLenum type = GL_FLOAT;
    static constexpr bool integer = false;
};
template <>
struct AttributeTraits<glm::vec3> {
    static constexpr GLint components = 3;
    static constexpr GLenum type = GL_FLOAT;
    static constexpr bool integer = false;
};
template <>
struct AttributeTraits<glm::vec4> {
    static constexpr GLint components = 4;
    static constexpr GLenum type = GL_FLOAT;
    static constexpr bool integer = false;
};
template <>
struct AttributeTraits<int> {
    static constexpr GLint components = 1;
    static constexpr GLenum type = GL_INT;
    static constexpr bool integer = true;
};
template <>
struct AttributeTraits<glm::ivec2> {
    static constexpr GLint components = 2;
    static constexpr GLenum type = GL_INT;
    static constexpr bool integer = true;
};
template <>
struct AttributeTraits<glm::ivec3> {
    static constexpr GLint components = 3;
    static constexpr GLenum type = GL_INT;
    static constexpr bool integer = true;
};
template <>
struct AttributeTraits<glm::ivec4> {
    static constexpr GLint components = 4;
    static constexpr GLenum type = GL_INT;
    static constexpr bool integer = true;
};

// 从成员指针类型 T Vertex::* 中取出字段类型 T
template <typename MemberPointer>
struct MemberType;
template <typename Class, typename T>
struct MemberType<T Class::*> {
    using type = T;
};

}  // namespace detail

// 顶点布局：用成员指针声明每个属性，offset 与 stride 由结构体自动得出，
// 不需要手工计算。Vertex 必须是标准布局，以保证偏移可以被可靠地计算。
template <typename Vertex>
class VertexLayout {
    static_assert(std::is_standard_layout_v<Vertex> &&
                      std::is_trivially_copyable_v<Vertex>,
                  "VertexLayout 的顶点类型必须是标准布局且可平凡复制");

public:
    // 把 Vertex 的字段 Member 绑定到 shader 中的 location
    template <auto Member>
    VertexLayout &attribute(GLuint location) {
        using Field = typename detail::MemberType<decltype(Member)>::type;
        using Traits = detail::AttributeTraits<Field>;

        // 通过一个实例计算字段相对于结构体起始的字节偏移
        const Vertex probe{};
        const auto base = reinterpret_cast<const std::byte *>(&probe);
        const auto field = reinterpret_cast<const std::byte *>(&(probe.*Member));
        const auto offset = static_cast<std::size_t>(field - base);

        if (offset + sizeof(Field) > sizeof(Vertex)) {
            throw std::out_of_range("VertexLayout: 属性超出顶点结构体的范围");
        }
        attributes_.push_back(VertexAttribute{location, Traits::components,
                                              Traits::type, Traits::integer,
                                              offset});
        return *this;
    }

    [[nodiscard]] std::size_t stride() const noexcept { return sizeof(Vertex); }

    [[nodiscard]] const std::vector<VertexAttribute> &attributes() const noexcept {
        return attributes_;
    }

private:
    std::vector<VertexAttribute> attributes_;
};

}  // namespace Sorender

#endif  // CORE_VERTEX_LAYOUT_H
