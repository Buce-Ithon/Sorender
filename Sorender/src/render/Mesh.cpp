#include "render/Mesh.h"

#include <stdexcept>

namespace Sorender::render {

Mesh::Mesh(const std::vector<VertexAttribute> &attributes, std::size_t stride,
           const void *vertices, std::size_t vertexBytes,
           std::span<const std::uint32_t> indices)
    : vertexCount_(vertexBytes / stride),
      indexCount_(indices.size()),
      indexed_(!indices.empty()) {
    GLint maxAttributes = 0;
    glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxAttributes);
    for (const VertexAttribute &attribute : attributes) {
        if (attribute.location >= static_cast<GLuint>(maxAttributes)) {
            throw std::out_of_range("Mesh: 属性位置超过 GL_MAX_VERTEX_ATTRIBS");
        }
    }

    vertexBuffer_.upload(std::span<const std::byte>(
        static_cast<const std::byte *>(vertices), vertexBytes));
    if (indexed_) indexBuffer_.upload(indices);

    const auto strideBytes = static_cast<GLsizei>(stride);
    if (glVertexAttribFormat != nullptr) {
        // GL 4.3：一个绑定点，所有属性共享同一块顶点缓冲
        vao_.bindVertexBuffer(0, vertexBuffer_, 0, strideBytes);
        for (const VertexAttribute &a : attributes) {
            vao_.setAttributeFormat(a.location, 0, a.components, a.type, false,
                                    a.integer, a.offset);
        }
    } else {
        // 旧版本：逐个属性记录指针
        for (const VertexAttribute &a : attributes) {
            vao_.setAttributePointer(a.location, a.components, a.type, false,
                                     a.integer, strideBytes, a.offset,
                                     vertexBuffer_);
        }
    }

    if (indexed_) vao_.setElementBuffer(indexBuffer_);
}

void Mesh::draw(GLenum mode) const {
    vao_.bind();
    if (indexed_) {
        glDrawElements(mode, static_cast<GLsizei>(indexCount_), GL_UNSIGNED_INT,
                       nullptr);
    } else {
        glDrawArrays(mode, 0, static_cast<GLsizei>(vertexCount_));
    }
    glBindVertexArray(0);
}

}  // namespace Sorender::render
