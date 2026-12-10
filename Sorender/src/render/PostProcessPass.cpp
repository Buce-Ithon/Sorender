#include "render/PostProcessPass.h"

#include "core/TextureBinder.h"

namespace Sorender::render {

PostProcessPass::PostProcessPass(std::string_view fragmentSource)
    : shader_(std::make_shared<Shader>(Shader::fromSource(
          FullscreenQuad::vertexSource(), fragmentSource))) {}

PostProcessPass::PostProcessPass(std::shared_ptr<Shader> shader)
    : shader_(std::move(shader)) {}

void PostProcessPass::draw(const Texture2D &input,
                           const Sampler &sampler) const {
    TextureBinder binder;
    binder.set("uInput", input.id(), &sampler);
    binder.apply(*shader_);

    shader_->useShader();
    quad_.draw();

    binder.unbind();
}

}  // namespace Sorender::render
