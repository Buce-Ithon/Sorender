#include "render/RenderTarget.h"

#include <stdexcept>

namespace Sorender::render {

RenderTarget::RenderTarget(int width, int height, bool withDepth)
    : width_(width), height_(height), withDepth_(withDepth) {
    build();
}

void RenderTarget::resize(int width, int height) {
    width_ = width;
    height_ = height;
    build();
}

void RenderTarget::bind() const {
    framebuffer_.bind();
    glViewport(0, 0, width_, height_);
}

void RenderTarget::unbind() noexcept { glBindFramebuffer(GL_FRAMEBUFFER, 0); }

void RenderTarget::build() {
    color_.allocate(width_, height_, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    framebuffer_.attachTexture(GL_COLOR_ATTACHMENT0, color_);

    if (withDepth_) {
        depth_.storage(width_, height_, GL_DEPTH_COMPONENT24);
        framebuffer_.attachRenderbuffer(GL_DEPTH_ATTACHMENT, depth_);
    }

    if (!framebuffer_.isComplete()) {
        throw std::runtime_error("RenderTarget: 帧缓冲不完整");
    }
}

}  // namespace Sorender::render
