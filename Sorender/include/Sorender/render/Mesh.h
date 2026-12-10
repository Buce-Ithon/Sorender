#ifndef RENDER_MESH_H
#define RENDER_MESH_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "glad/glad.h"
#include "core/GLBuffer.h"
#include "core/GLObjectsBetter.h"
#include "core/VertexLayout.h"

namespace Sorender::render {

// 网格：一块交错的顶点缓冲、可选的 32 位索引缓冲，以及记录二者布局的 VAO。
// 绘制时只需 draw()，不需要分别绑定 VBO、EBO 和 VAO。
// 所有 GL 资源由 Mesh 持有，移动后原对象失效。
class Mesh {
public:
    // 顶点布局由 layout 描述；indices 为空时使用 glDrawArrays，否则使用 glDrawElements
    template <typename Vertex>
    Mesh(const VertexLayout<Vertex> &layout, std::span<const Vertex> vertices,
         std::span<const std::uint32_t> indices = {})
        : Mesh(layout.attributes(), layout.stride(), vertices.data(),
               vertices.size_bytes(), indices) {}

    Mesh(const Mesh &) = delete;
    Mesh &operator=(const Mesh &) = delete;
    Mesh(Mesh &&) noexcept = default;
    Mesh &operator=(Mesh &&) noexcept = default;

    // 绘制。调用前需要绑定好着色器程序
    void draw(GLenum mode = GL_TRIANGLES) const;

    [[nodiscard]] std::size_t vertexCount() const noexcept { return vertexCount_; }
    [[nodiscard]] std::size_t indexCount() const noexcept { return indexCount_; }
    [[nodiscard]] bool indexed() const noexcept { return indexed_; }

private:
    Mesh(const std::vector<VertexAttribute> &attributes, std::size_t stride,
         const void *vertices, std::size_t vertexBytes,
         std::span<const std::uint32_t> indices);

    VertexArray vao_;
    Buffer vertexBuffer_{BufferTarget::Array};
    Buffer indexBuffer_{BufferTarget::ElementArray};
    std::size_t vertexCount_ = 0;
    std::size_t indexCount_ = 0;
    bool indexed_ = false;
};

}  // namespace Sorender::render

#endif  // RENDER_MESH_H
