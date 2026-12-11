// 示例：在纹理图上叠加玻璃栅着色器效果，窗口可缩放。参数由 SorenderParams 管理，控制面板由 SorenderUI 提供。
//
// 使用的核心模块：
//   Shader::fromSource          运行时编译着色器（模板占位符在加载时替换）
//   io::loadImage / Texture2D   加载图片并上传
//   Sampler / TextureBinder     纹理采样与绑定
//   render::FullscreenQuad      覆盖窗口的绘制
//   SDLOpenGLWindow             窗口缩放事件与 viewport
//   ParameterSet / ShaderBinding 参数的唯一数据源与 uniform 同步；派生 uniform（uCover、u_resolution、u_imageAspectRatio）
//   Preset                      保存与加载参数设置（运行时参数不进入预设）
//   SorenderUI::UIWindow        独立的控制面板窗口
//
// 资源：examples/assets/textures/flowers.png（由 flowers.webp 转换）、
//       examples/assets/shaders/fluted-glass.frag
// 操作（渲染窗口获得焦点时）：/ 显示或隐藏控制面板，ESC 退出，拖动窗口边缘改变大小。
// 用法：example_flutedglass [--frames N]

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <string_view>

#include "SDL3/SDL.h"
#include "SorenderParams/Inspect.h"
#include "SorenderParams/ParameterSet.h"
#include "SorenderParams/Preset.h"
#include "SorenderParams/ShaderBinding.h"
#include "SorenderUI/UIWindow.h"
#include "SorenderUI/Widgets.h"
#include "core/file_utils.h"
#include "core/Image.h"
#include "core/RedrawScheduler.h"
#include "core/Sampler.h"
#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "core/Texture2D.h"
#include "core/TextureBinder.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "render/FullscreenQuad.h"

namespace fs = std::filesystem;
namespace render = Sorender::render;
namespace params = Sorender::params;

namespace {

constexpr int kWidth = 1000;
constexpr int kHeight = 700;
const char *const kPresetFile = "glass_preset.txt";

// 覆盖窗口的顶点着色器。v_imageUV 按 uCover 缩放，使图片以"填充"方式显示且不变形
constexpr std::string_view kVertexSource = R"(#version 330 core
uniform vec2 uCover;
out vec2 v_imageUV;
void main() {
    ivec2 p = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vec2 pos = vec2(p) * 2.0 - 1.0;
    vec2 uv = pos * 0.5 + 0.5;
    v_imageUV = (uv - 0.5) * uCover + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

// fluted-glass.frag 中的模板占位符所对应的内容
constexpr std::string_view kDeclarePI =
    "#define PI 3.14159265358979\n"
    "#define TWO_PI 6.28318530717959\n";

// 将二维向量绕原点旋转
constexpr std::string_view kRotation2 = R"(
vec2 rotate(vec2 uv, float th) {
  return mat2(cos(th), sin(th), -sin(th), cos(th)) * uv;
}
)";

// 基于小数运算的哈希，不依赖 sin，结果在不同 GPU 上更一致
constexpr std::string_view kHash21 = R"(
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
)";

void replaceAll(std::string &text, std::string_view from, std::string_view to) {
    for (std::size_t pos = text.find(from); pos != std::string::npos;
         pos = text.find(from, pos + to.size())) {
        text.replace(pos, from.size(), to);
    }
}

// 读取 fluted-glass.frag，替换模板占位符，并转换为桌面 GL 可编译的版本
std::string loadPaperFragment(const fs::path &path) {
    std::string text = Sorender::io::readTextFile(path.string());
    replaceAll(text, "#version 300 es", "#version 330 core");
    replaceAll(text, "${ declarePI }", kDeclarePI);
    replaceAll(text, "${ rotation2 }", kRotation2);
    replaceAll(text, "${ proceduralHash21 }", kHash21);
    return text;
}

// 50x50 的可平铺随机噪声，作为 u_noiseTexture
Sorender::io::Image makeNoise() {
    constexpr int size = 50;
    Sorender::io::Image image;
    image.width = size;
    image.height = size;
    image.channels = 4;
    image.pixels.resize(static_cast<std::size_t>(size) * size * 4);
    std::mt19937 random(42);
    for (unsigned char &byte : image.pixels) {
        byte = static_cast<unsigned char>(random());
    }
    return image;
}

// 玻璃栅的外观参数。对象拥有自己的数据，参数通过 inspect() 注册为 glass.*
struct GlassLook {
    glm::vec4 colorBack{0.0f, 0.0f, 0.0f, 0.0f};
    glm::vec4 colorShadow{0.0f, 0.0f, 0.0f, 1.0f};
    glm::vec4 colorHighlight{0.0f, 0.0f, 0.0f, 1.0f};
    float size = 0.5f;
    float shadows = 0.25f;
    float angle = 0.0f;
    float stretch = 0.0f;
    float shape = 1.0f;
    float distortion = 0.5f;
    float highlights = 0.1f;
    float distortionShape = 1.0f;
    float shift = 0.0f;
    float blur = 0.0f;
    float edges = 1.0f;
    float marginLeft = 0.0f;
    float marginRight = 0.0f;
    float marginTop = 0.0f;
    float marginBottom = 0.0f;
    float grainMixer = 0.0f;
    float grainOverlay = 0.0f;

    template <typename I>
    void inspect(I &in) {
        in.field("colorBack", colorBack, {.isColor = true});
        in.field("colorShadow", colorShadow, {.isColor = true});
        in.field("colorHighlight", colorHighlight, {.isColor = true});
        in.field("size", size, {.min = 0.0f, .max = 1.0f});
        in.field("shadows", shadows, {.min = 0.0f, .max = 1.0f});
        in.field("angle", angle, {.min = 0.0f, .max = 360.0f, .step = 1.0f});
        in.field("stretch", stretch, {.min = 0.0f, .max = 1.0f});
        in.field("shape", shape, {.min = 0.0f, .max = 2.0f});
        in.field("distortion", distortion, {.min = -1.0f, .max = 1.0f});
        in.field("highlights", highlights, {.min = 0.0f, .max = 1.0f});
        in.field("distortionShape", distortionShape, {.min = 0.0f, .max = 2.0f});
        in.field("shift", shift, {.min = -1.0f, .max = 1.0f});
        in.field("blur", blur, {.min = 0.0f, .max = 1.0f});
        in.field("edges", edges, {.min = 0.0f, .max = 1.0f});
        in.field("marginLeft", marginLeft, {.min = 0.0f, .max = 1.0f});
        in.field("marginRight", marginRight, {.min = 0.0f, .max = 1.0f});
        in.field("marginTop", marginTop, {.min = 0.0f, .max = 1.0f});
        in.field("marginBottom", marginBottom, {.min = 0.0f, .max = 1.0f});
        in.field("grainMixer", grainMixer, {.min = 0.0f, .max = 1.0f});
        in.field("grainOverlay", grainOverlay, {.min = 0.0f, .max = 1.0f});
    }
};

// 参数名与 uniform 名的对应关系
struct Mapping {
    const char *param;
    const char *uniform;
};
constexpr std::array<Mapping, 20> kLookMappings = {{
    {"glass.colorBack", "u_colorBack"},
    {"glass.colorShadow", "u_colorShadow"},
    {"glass.colorHighlight", "u_colorHighlight"},
    {"glass.size", "u_size"},
    {"glass.shadows", "u_shadows"},
    {"glass.angle", "u_angle"},
    {"glass.stretch", "u_stretch"},
    {"glass.shape", "u_shape"},
    {"glass.distortion", "u_distortion"},
    {"glass.highlights", "u_highlights"},
    {"glass.distortionShape", "u_distortionShape"},
    {"glass.shift", "u_shift"},
    {"glass.blur", "u_blur"},
    {"glass.edges", "u_edges"},
    {"glass.marginLeft", "u_marginLeft"},
    {"glass.marginRight", "u_marginRight"},
    {"glass.marginTop", "u_marginTop"},
    {"glass.marginBottom", "u_marginBottom"},
    {"glass.grainMixer", "u_grainMixer"},
    {"glass.grainOverlay", "u_grainOverlay"},
}};

// 运行时参数（窗口尺寸、图片信息）不属于预设
bool isRuntimeParameter(const std::string &name) {
    return name.rfind("canvas.", 0) == 0 || name.rfind("image.", 0) == 0;
}

int run(int frameLimit) {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("Sorender 示例：玻璃栅效果", kWidth, kHeight)) {
        std::cerr << "窗口创建失败: " << window.getError() << '\n';
        return 1;
    }

    const fs::path assets = SORENDER_EXAMPLE_ASSETS;

    const auto image = Sorender::io::loadImage(assets / "textures" / "flowers.png", 4, true);
    Sorender::Texture2D picture;
    picture.upload(image);
    Sorender::Texture2D noise;
    noise.upload(makeNoise());

    const fs::path glassFragment = assets / "shaders" / "fluted-glass.frag";
    auto glass = std::make_shared<Sorender::Shader>(Sorender::Shader::fromSource(
        kVertexSource, loadPaperFragment(glassFragment),
        glassFragment.string() + "（已替换模板占位符）"));
    const float imageAspect = static_cast<float>(image.width) / static_cast<float>(image.height);
    const Sorender::Sampler clampSampler = [] {
        Sorender::Sampler sampler;
        sampler.setWrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        return sampler;
    }();
    const Sorender::Sampler repeatSampler;

    Sorender::TextureBinder binder;
    binder.set("u_image", picture.id(), &clampSampler);

    // 参数的所有者：外观由结构体拥有，画布尺寸与图片宽高比由参数集合拥有
    GlassLook look;
    params::ParameterSet parameters;
    params::inspectInto(parameters, "glass", look);
    parameters.add("canvas.width", static_cast<float>(window.framebufferWidth()));
    parameters.add("canvas.height", static_cast<float>(window.framebufferHeight()));
    parameters.add("image.aspect", imageAspect);

    params::ShaderBinding binding(glass, parameters);
    for (const Mapping &mapping : kLookMappings) {
        binding.map(mapping.param, mapping.uniform);
    }

    // 派生 uniform：覆盖比例与分辨率由画布尺寸计算，图片宽高比由图片计算
    binding.derive("uCover", {"canvas.width", "canvas.height", "image.aspect"},
                   [](const Sorender::Shader &shader, const params::ParameterSet &set) {
                       const float width = set.get<float>("canvas.width");
                       const float height = set.get<float>("canvas.height");
                       const float aspect = set.get<float>("image.aspect");
                       // 填充方式：窗口比图片宽则裁剪上下，反之裁剪左右
                       const float windowAspect = width / height;
                       const bool wider = windowAspect > aspect;
                       shader.setVec2("uCover", wider ? 1.0f : windowAspect / aspect,
                                      wider ? aspect / windowAspect : 1.0f);
                   });
    binding.derive("u_resolution", {"canvas.width", "canvas.height"},
                   [](const Sorender::Shader &shader, const params::ParameterSet &set) {
                       shader.setVec2("u_resolution", set.get<float>("canvas.width"),
                                      set.get<float>("canvas.height"));
                   });
    binding.derive("u_imageAspectRatio", {"image.aspect"},
                   [](const Sorender::Shader &shader, const params::ParameterSet &set) {
                       shader.setFloat("u_imageAspectRatio", set.get<float>("image.aspect"));
                   });

    for (const std::string &issue : binding.issues()) {
        std::cerr << "映射问题: " << issue << '\n';
    }

    glass->useShader();
    glass->setFloat("u_pixelRatio", 1.0f);

    params::Preset initial = params::capturePreset(parameters, "默认");
    std::erase_if(initial.values, [](const auto &entry) { return isRuntimeParameter(entry.first); });
    SorenderUI::PresetPanel presetPanel(kPresetFile, [](const std::string &name) {
        return !isRuntimeParameter(name);
    });
    presetPanel.add(std::move(initial));

    SorenderUI::UIWindow ui;
    if (!ui.initialize("Sorender 控制面板", 420, 720)) {
        std::cerr << "控制面板创建失败: " << ui.getError() << '\n';
        return 1;
    }
    ui.addPanel("参数", [&parameters] { SorenderUI::drawParameters(parameters); });
    ui.addPanel("预设", [&] { presetPanel.draw(parameters); });
    ui.addPanel("着色器", [&] {
        SorenderUI::drawShaderInfo(*glass);
        SorenderUI::drawBindings(binding);
    });

    const render::FullscreenQuad quad;

    const std::uint32_t renderWindowId = SDL_GetWindowID(window.getWindow());

    // 按需重绘：空闲时阻塞等待事件；事件与参数改动才会触发绘制
    Sorender::RedrawScheduler redraw;
    redraw.request();
    parameters.addListener([&redraw](std::string_view, const params::ParamValue &) { redraw.request(); });

    bool running = true;
    int frame = 0;
    while (running && (frameLimit == 0 || frame < frameLimit)) {
        if (frameLimit > 0) redraw.request();  // --frames 模式每轮都绘制
        const bool draw = redraw.pump([&](const SDL_Event &event) {
            redraw.request();
            // 切换键与面板的事件由控制面板处理；ESC 只在渲染窗口中退出
            const bool captured = ui.capturingToggleKey();
            ui.processEvent(event);
            if (window.processEvent(event)) return;
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                 event.window.windowID == renderWindowId)) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == renderWindowId &&
                       !captured && event.key.key == SDLK_ESCAPE) {
                running = false;
            }
        });
        if (!draw) continue;

        const int width = window.framebufferWidth();
        const int height = window.framebufferHeight();
        if (width <= 0 || height <= 0) {  // 最小化时跳过绘制，恢复时的尺寸事件会再次请求绘制
            redraw.frameDone();
            continue;
        }

        // 画布尺寸是运行时参数，只有改变时才通知派生 uniform
        parameters.set("canvas.width", static_cast<float>(width));
        parameters.set("canvas.height", static_cast<float>(height));
        glass->useShader();
        binding.sync();

        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        binder.apply(*glass);
        quad.draw();
        binder.unbind();

        Sorender::diagnostics::checkError();
        ui.render();
        window.swapBuffers();
        redraw.frameDone();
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
