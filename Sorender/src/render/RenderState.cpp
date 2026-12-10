#include "render/RenderState.h"

namespace Sorender::render {
namespace {

void setCapability(GLenum capability, bool enable, std::size_t &calls) {
    if (enable) {
        glEnable(capability);
    } else {
        glDisable(capability);
    }
    ++calls;
}

}  // namespace

void RenderStateCache::apply(const RenderState &state) {
    if (!valid_) {
        readFromGL();
        valid_ = true;
    }

    if (state.depthTest != current_.depthTest) {
        setCapability(GL_DEPTH_TEST, state.depthTest, calls_);
    }
    if (state.depthFunc != current_.depthFunc) {
        glDepthFunc(state.depthFunc);
        ++calls_;
    }
    if (state.depthWrite != current_.depthWrite) {
        glDepthMask(state.depthWrite ? GL_TRUE : GL_FALSE);
        ++calls_;
    }

    if (state.blend != current_.blend) {
        setCapability(GL_BLEND, state.blend, calls_);
    }
    if (state.blendSrc != current_.blendSrc ||
        state.blendDst != current_.blendDst) {
        glBlendFunc(state.blendSrc, state.blendDst);
        ++calls_;
    }

    if (state.cullFace != current_.cullFace) {
        setCapability(GL_CULL_FACE, state.cullFace, calls_);
    }
    if (state.cullMode != current_.cullMode) {
        glCullFace(state.cullMode);
        ++calls_;
    }
    if (state.frontFace != current_.frontFace) {
        glFrontFace(state.frontFace);
        ++calls_;
    }

    current_ = state;
}

void RenderStateCache::readFromGL() {
    GLint value = 0;
    GLboolean mask = GL_TRUE;

    current_.depthTest = glIsEnabled(GL_DEPTH_TEST) == GL_TRUE;
    glGetIntegerv(GL_DEPTH_FUNC, &value);
    current_.depthFunc = static_cast<GLenum>(value);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
    current_.depthWrite = mask == GL_TRUE;

    current_.blend = glIsEnabled(GL_BLEND) == GL_TRUE;
    glGetIntegerv(GL_BLEND_SRC_RGB, &value);
    current_.blendSrc = static_cast<GLenum>(value);
    glGetIntegerv(GL_BLEND_DST_RGB, &value);
    current_.blendDst = static_cast<GLenum>(value);

    current_.cullFace = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
    glGetIntegerv(GL_CULL_FACE_MODE, &value);
    current_.cullMode = static_cast<GLenum>(value);
    glGetIntegerv(GL_FRONT_FACE, &value);
    current_.frontFace = static_cast<GLenum>(value);
}

}  // namespace Sorender::render
