// 小示例：纹理化的旋转立方体，渲染到离屏目标后经过后处理输出到窗口。
//
// 串联的模块：
//   VertexLayout / Mesh          顶点布局与网格（VAO、VBO、EBO 由 Mesh 管理）
//   UniformBlock                 相机数据放在 UBO 中，布局与 std140 对照检查
//   Texture2D / Sampler / TextureBinder   纹理与采样
//   ShaderCache                  着色器缓存与热重载
//   RenderStateCache             渲染状态（深度测试）的缓存式设置
//   RenderTarget / PostProcessPass        离屏渲染与后处理
//   SDLOpenGLWindow              事件分发、viewport 与尺寸变化回调
//
// 操作：ESC 退出。修改 assets 目录中的 scene.frag，约 1 秒内自动生效。
// 用法：example_postprocess [--frames N]（N 帧后退出，用于冒烟测试）

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include "SDL3/SDL.h"
#include "core/Sampler.h"
#include "core/SDLOpenGLWindow.h"
#include "core/ShaderCache.h"
#include "core/Texture2D.h"
#include "core/TextureBinder.h"
#include "core/UniformBlock.h"
#include "core/VertexLayout.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "render/Mesh.h"
#include "render/PostProcessPass.h"
#include "render/RenderState.h"
#include "render/RenderTarget.h"

namespace fs = std::filesystem;
namespace render = Sorender::render;

namespace {

constexpr int kWidth = 960;
constexpr int kHeight = 600;

struct Vertex {
    glm::vec3 position;
    glm::vec3 color;
    glm::vec2 uv;
};

// 与 scene.vert 中的 Camera 块一一对应
struct Camera {
    glm::mat4 view;
    glm::mat4 projection;
    alignas(16) glm::vec3 position;
};

const Sorender::Shader::BlockMember kCameraMembers[] = {
    {"view", offsetof(Camera, view)},
    {"projection", offsetof(Camera, projection)},
    {"position", offsetof(Camera, position)},
};

// 每个面 4 个顶点，共 24 个顶点，因此可以为每个面设置独立的 UV
std::vector<Vertex> makeCube() {
    struct Face {
        glm::vec3 normal;
        glm::vec3 u;
        glm::vec3 v;
    };
    const Face faces[6] = {
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
    };
    const glm::vec2 corners[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

    std::vector<Vertex> vertices;
    for (const Face &face : faces) {
        for (const glm::vec2 &uv : corners) {
            const glm::vec3 position =
                0.5f * (face.normal + face.u * (2.0f * uv.x - 1.0f) +
                        face.v * (2.0f * uv.y - 1.0f));
            vertices.push_back({position, position + 0.5f, uv});
        }
    }
    return vertices;
}

std::vector<std::uint32_t> makeCubeIndices() {
    std::vector<std::uint32_t> indices;
    for (std::uint32_t face = 0; face < 6; ++face) {
        const std::uint32_t base = face * 4;
        indices.insert(indices.end(), {base, base + 1, base + 2, base + 2, base + 3, base});
    }
    return indices;
}

// 64x64 的棋盘格纹理
Sorender::io::Image makeCheckerboard() {
    Sorender::io::Image image;
    image.width = 64;
    image.height = 64;
    image.channels = 3;
    image.pixels.resize(static_cast<std::size_t>(image.width) * image.height * 3);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const bool light = ((x / 8) + (y / 8)) % 2 == 0;
            const std::size_t i = (static_cast<std::size_t>(y) * image.width + x) * 3;
            image.pixels[i] = light ? 240 : 40;
            image.pixels[i + 1] = light ? 200 : 60;
            image.pixels[i + 2] = light ? 60 : 120;
        }
    }
    return image;
}

int run(int frameLimit) {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("Sorender 示例：后处理", kWidth, kHeight)) {
        std::cerr << "窗口创建失败: " << window.getError() << '\n';
        return 1;
    }

    // 离屏目标随窗口尺寸重建
    render::RenderTarget sceneTarget(window.framebufferWidth(), window.framebufferHeight());
    window.setResizeCallback([&](int width, int height) { sceneTarget.resize(width, height); });

    const fs::path assets = SORENDER_EXAMPLE_ASSETS;
    Sorender::ShaderCache shaders;
    const auto scene = shaders.load(assets / "scene.vert", assets / "scene.frag");
    const auto post = shaders.load(assets / "fullscreen.vert", assets / "post.frag");
    const render::PostProcessPass postPass(post);

    Sorender::VertexLayout<Vertex> layout;
    layout.attribute<&Vertex::position>(0)
        .attribute<&Vertex::color>(1)
        .attribute<&Vertex::uv>(2);
    const auto vertices = makeCube();
    const auto indices = makeCubeIndices();
    const render::Mesh cube(layout, std::span<const Vertex>(vertices),
                            std::span<const std::uint32_t>(indices));

    const auto checkerboard = makeCheckerboard();
    Sorender::Texture2D checker;
    checker.upload(checkerboard, true);  // 颜色贴图使用 sRGB

    const Sorender::Sampler repeatSampler;
    Sorender::Sampler clampSampler;
    clampSampler.setWrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    Sorender::TextureBinder binder;
    binder.set("uChecker", checker.id(), &repeatSampler);

    Sorender::UniformBlock<Camera> camera(0);
    render::RenderStateCache states;
    render::RenderState scenePass;
    scenePass.depthTest = true;
    const render::RenderState overlayPass;  // 默认状态：无深度测试

    // 热重载后程序对象改变，需要重新连接 UBO 的 binding point
    GLuint attachedProgram = 0;
    bool running = true;
    int frame = 0;
    float lastReload = 0.0f;

    while (running && (frameLimit == 0 || frame < frameLimit)) {
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            if (window.processEvent(event)) continue;
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE)) {
                running = false;
            }
        }

        const float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;
        if (time - lastReload >= 1.0f) {
            lastReload = time;
            shaders.reloadOutdated();
        }

        // 相机绕立方体旋转
        const float aspect =
            static_cast<float>(window.framebufferWidth()) / window.framebufferHeight();
        const glm::vec3 eye(3.0f * std::cos(time * 0.5f), 1.5f, 3.0f * std::sin(time * 0.5f));
        camera.set(Camera{glm::lookAt(eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)),
                          glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f),
                          eye});

        // 第一遍：场景渲染到离屏目标
        sceneTarget.bind();
        states.apply(scenePass);
        glClearColor(0.08f, 0.08f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        scene->useShader();
        if (scene->getShaderID() != attachedProgram) {
            camera.attach(*scene, "Camera", kCameraMembers);
            attachedProgram = scene->getShaderID();
        }
        camera.bind();
        scene->setMat4("uModel", glm::rotate(glm::mat4(1.0f), time, glm::vec3(0.3f, 1.0f, 0.2f)));
        binder.apply(*scene);
        cube.draw();
        binder.unbind();

        // 第二遍：后处理输出到窗口
        render::RenderTarget::unbind();
        glViewport(0, 0, window.framebufferWidth(), window.framebufferHeight());
        states.apply(overlayPass);
        glClear(GL_COLOR_BUFFER_BIT);
        postPass.draw(sceneTarget.colorTexture(), clampSampler);

        Sorender::diagnostics::checkError();
        window.swapBuffers();
        ++frame;
    }

    std::cout << "渲染 " << frame << " 帧后退出\n";
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    int frameLimit = 0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--frames") frameLimit = std::atoi(argv[i + 1]);
    }

    try {
        return run(frameLimit);
    } catch (const std::exception &e) {
        std::cerr << "错误: " << e.what() << '\n';
        return 1;
    }
}
