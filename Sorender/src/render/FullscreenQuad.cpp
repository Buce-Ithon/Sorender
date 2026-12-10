#include "render/FullscreenQuad.h"

namespace Sorender::render {
namespace {

constexpr std::string_view kVertexSource = R"(#version 330 core
out vec2 vUV;
void main() {
    ivec2 p = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vec2 pos = vec2(p) * 2.0 - 1.0;
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

}  // namespace

std::string_view FullscreenQuad::vertexSource() noexcept {
    return kVertexSource;
}

void FullscreenQuad::draw() const {
    vao_.bind();
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

}  // namespace Sorender::render
