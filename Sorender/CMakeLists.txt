add_library(Sorender STATIC)
add_library(Sorender::Sorender ALIAS Sorender)

target_sources(Sorender
    PRIVATE
        src/core/file_utils.cpp
        src/core/Image.cpp
        src/core/SDLOpenGLWindow.cpp
        src/core/Shader.cpp
        src/core/ShaderCache.cpp
        src/core/ShaderPreprocessor.cpp
        src/core/ShaderUniforms.cpp
        src/core/Texture2D.cpp
        src/core/Texture3D.cpp
        src/core/TextureBinder.cpp
        src/core/TextureCube.cpp
        src/diagnostics/GLDiagnostics.cpp
        src/event/mouse_event.cpp
        src/render/FullscreenQuad.cpp
        src/render/GridRenderer.cpp
        src/render/Mesh.cpp
        src/render/PostProcessPass.cpp
        src/render/RenderState.cpp
        src/render/RenderTarget.cpp
        src/render/ShaderSizing.cpp
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS include/Sorender
        FILES
            include/Sorender/core/file_utils.h
            include/Sorender/core/GLBuffer.h
            include/Sorender/core/GLObjectsBetter.h
            include/Sorender/core/Image.h
            include/Sorender/core/RedrawScheduler.h
            include/Sorender/core/Sampler.h
            include/Sorender/core/SDLOpenGLWindow.h
            include/Sorender/core/Shader.h
            include/Sorender/core/ShaderCache.h
            include/Sorender/core/ShaderPreprocessor.h
            include/Sorender/core/Texture.h
            include/Sorender/core/Texture2D.h
            include/Sorender/core/Texture3D.h
            include/Sorender/core/TextureBinder.h
            include/Sorender/core/TextureCube.h
            include/Sorender/core/UniformBlock.h
            include/Sorender/core/VertexLayout.h
            include/Sorender/diagnostics/GLDiagnostics.h
            include/Sorender/event/mouse_event.h
            include/Sorender/render/FullscreenQuad.h
            include/Sorender/render/GridRenderer.h
            include/Sorender/render/Mesh.h
            include/Sorender/render/PostProcessPass.h
            include/Sorender/render/RenderState.h
            include/Sorender/render/RenderTarget.h
            include/Sorender/render/ShaderSizing.h
)

target_compile_features(Sorender PUBLIC cxx_std_20)
target_link_libraries(Sorender PUBLIC glad glm::glm SDL3::SDL3)
target_link_libraries(Sorender PRIVATE stb::stb)
