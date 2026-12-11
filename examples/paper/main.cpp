// 示例：在纹理图上叠加纸张着色器效果，窗口可缩放。参数由 SorenderParams 管理。
//
// 使用的模块：
//   Shader::fromSource          运行时编译着色器（模板占位符在加载时替换）
//   io::loadImage / Texture2D   加载图片并上传
//   Sampler / TextureBinder     纹理采样与绑定
//   render::ShaderSizing        内容的适配、缩放、偏移与旋转（由派生 uniform 写入 uSizing）
//   ParameterSet                参数的唯一数据源；结构体通过 inspect() 注册
//   ShaderBinding               参数到 uniform 的映射与增量同步，派生 uniform
//   Preset                      保存与加载参数设置
//   SDLOpenGLWindow             窗口缩放事件与 viewport
//   SorenderUI::UIWindow        独立的控制面板窗口（ImGui docking + 多视口）
//
// 操作（渲染窗口获得焦点时）：
//   1/2/3 适配 none/contain/cover，方向键偏移，Z/X 缩放，Q/E 旋转，0 恢复摆放默认值
//   P 保存参数到 paper_preset.txt，L 加载，[ / ] 切换内置预设
//   / 显示或隐藏控制面板（切换键可在面板的"界面"中修改），ESC 退出，拖动窗口边缘改变大小。
// 用法：example_paper [--frames N]

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "SDL3/SDL.h"
#include "SorenderParams/Inspect.h"
#include "SorenderParams/ParameterSet.h"
#include "SorenderParams/Preset.h"
#include "SorenderParams/ShaderBinding.h"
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
#include "render/ShaderSizing.h"
#include "SorenderUI/UIWindow.h"
#include "SorenderUI/Widgets.h"

namespace fs = std::filesystem;
namespace render = Sorender::render;
namespace params = Sorender::params;

namespace {

constexpr int kWidth = 1000;
constexpr int kHeight = 700;
const char *const kPresetFile = "paper_preset.txt";

// 覆盖窗口的顶点着色器。uSizing 由派生 uniform 写入，把窗口坐标映射为图片坐标
constexpr std::string_view kVertexSource = R"(#version 330 core
uniform mat3 uSizing;
out vec2 v_imageUV;
void main() {
    ivec2 p = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vec2 pos = vec2(p) * 2.0 - 1.0;
    vec2 uv = pos * 0.5 + 0.5;
    v_imageUV = (uSizing * vec3(uv, 1.0)).xy;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

// paper-texture.frag 中的模板占位符所对应的内容
constexpr std::string_view kDeclarePI =
    "#define PI 3.14159265358979\n"
    "#define TWO_PI 6.28318530717959\n";

// 基于小数运算的哈希，不依赖 sin，结果在不同 GPU 上更一致
constexpr std::string_view kHash21 = R"(
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
)";

constexpr std::string_view kHash22 = R"(
vec2 hash22(vec2 p) {
    float n = hash21(p);
    return vec2(n, hash21(p + n + 17.7));
}
)";

void replaceAll(std::string &text, std::string_view from, std::string_view to) {
    for (std::size_t pos = text.find(from); pos != std::string::npos;
         pos = text.find(from, pos + to.size())) {
        text.replace(pos, from.size(), to);
    }
}

// 读取 paper-texture.frag，替换模板占位符，并转换为桌面 GL 可编译的版本
std::string loadPaperFragment(const fs::path &path) {
    std::string text = Sorender::io::readTextFile(path.string());
    replaceAll(text, "#version 300 es", "#version 330 core");
    replaceAll(text, "${declarePI}", kDeclarePI);
    replaceAll(text, "${proceduralHash21}", kHash21);
    replaceAll(text, "${proceduralHash22}", kHash22);
    replaceAll(text, "${paperTextureMeta.maxCrumpleCount}", "8");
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

// 纸张的外观参数。对象拥有自己的数据，参数通过 inspect() 注册为 paper.*
struct PaperLook {
    glm::vec4 colorBack{0.85f, 0.84f, 0.80f, 1.0f};
    glm::vec4 colorPaper{0.98f, 0.97f, 0.94f, 1.0f};
    glm::vec4 colorShadow{0.25f, 0.22f, 0.20f, 0.6f};
    float blending = 0.7f;
    float distortion = 0.5f;
    bool clip = false;
    float angle = 45.0f;
    float seed = 3.0f;
    float roughness = 0.3f;
    float roughnessSize = 0.5f;
    float roughnessRows = 0.2f;
    float fiber = 0.3f;
    float fiberSize = 0.5f;
    float folds = 0.3f;
    float foldSizeX = 0.5f;
    float foldSizeY = 0.5f;
    float foldOffsetX = 0.5f;
    float foldOffsetY = 0.5f;
    float wrinkles = 0.3f;
    float wrinkleSize = 0.5f;
    float crumples = 0.3f;
    float crumpleCount = 4.0f;
    float drops = 0.2f;

    template <typename I>
    void inspect(I &in) {
        in.field("colorBack", colorBack, {.isColor = true});
        in.field("colorPaper", colorPaper, {.isColor = true});
        in.field("colorShadow", colorShadow, {.isColor = true});
        in.field("blending", blending, {.min = 0.0f, .max = 1.0f});
        in.field("distortion", distortion, {.min = -1.0f, .max = 1.0f});
        in.field("clip", clip);
        in.field("angle", angle, {.min = 0.0f, .max = 360.0f, .step = 1.0f});
        in.field("seed", seed, {.min = 0.0f, .max = 1000.0f});
        in.field("roughness", roughness, {.min = 0.0f, .max = 1.0f});
        in.field("roughnessSize", roughnessSize, {.min = 0.0f, .max = 1.0f});
        in.field("roughnessRows", roughnessRows, {.min = 0.0f, .max = 1.0f});
        in.field("fiber", fiber, {.min = 0.0f, .max = 1.0f});
        in.field("fiberSize", fiberSize, {.min = 0.0f, .max = 1.0f});
        in.field("folds", folds, {.min = 0.0f, .max = 1.0f});
        in.field("foldSizeX", foldSizeX, {.min = 0.0f, .max = 1.0f});
        in.field("foldSizeY", foldSizeY, {.min = 0.0f, .max = 1.0f});
        in.field("foldOffsetX", foldOffsetX, {.min = 0.0f, .max = 1.0f});
        in.field("foldOffsetY", foldOffsetY, {.min = 0.0f, .max = 1.0f});
        in.field("wrinkles", wrinkles, {.min = 0.0f, .max = 1.0f});
        in.field("wrinkleSize", wrinkleSize, {.min = 0.0f, .max = 1.0f});
        in.field("crumples", crumples, {.min = 0.0f, .max = 1.0f});
        in.field("crumpleCount", crumpleCount, {.min = 2.0f, .max = 15.0f, .step = 1.0f});
        in.field("drops", drops, {.min = 0.0f, .max = 1.0f});
    }
};

// 内容在窗口中的摆放，对应 render::ShaderSizing 的参数，注册为 placement.*
struct Placement {
    int fit = 1;  // 0 none，1 contain，2 cover
    float scale = 1.0f;
    float rotation = 0.0f;
    float originX = 0.5f;
    float originY = 0.5f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    template <typename I>
    void inspect(I &in) {
        in.field("fit", fit, {.description = "0 none，1 contain，2 cover", .min = 0.0f, .max = 2.0f, .step = 1.0f});
        in.field("scale", scale, {.min = 0.1f, .max = 4.0f});
        in.field("rotation", rotation, {.min = -360.0f, .max = 360.0f, .step = 1.0f});
        in.field("originX", originX, {.min = 0.0f, .max = 1.0f});
        in.field("originY", originY, {.min = 0.0f, .max = 1.0f});
        in.field("offsetX", offsetX, {.min = -1.0f, .max = 1.0f, .step = 0.01f});
        in.field("offsetY", offsetY, {.min = -1.0f, .max = 1.0f, .step = 0.01f});
    }
};

// 参数名与 uniform 名的对应关系：API 名与 shader 名分离
struct Mapping {
    const char *param;
    const char *uniform;
};
constexpr std::array<Mapping, 23> kLookMappings = {{
    {"paper.colorBack", "u_colorBack"},
    {"paper.colorPaper", "u_colorPaper"},
    {"paper.colorShadow", "u_colorShadow"},
    {"paper.blending", "u_blending"},
    {"paper.distortion", "u_distortion"},
    {"paper.clip", "u_clip"},
    {"paper.angle", "u_angle"},
    {"paper.seed", "u_seed"},
    {"paper.roughness", "u_roughness"},
    {"paper.roughnessSize", "u_roughnessSize"},
    {"paper.roughnessRows", "u_roughnessRows"},
    {"paper.fiber", "u_fiber"},
    {"paper.fiberSize", "u_fiberSize"},
    {"paper.folds", "u_folds"},
    {"paper.foldSizeX", "u_foldSizeX"},
    {"paper.foldSizeY", "u_foldSizeY"},
    {"paper.foldOffsetX", "u_foldOffsetX"},
    {"paper.foldOffsetY", "u_foldOffsetY"},
    {"paper.wrinkles", "u_wrinkles"},
    {"paper.wrinkleSize", "u_wrinkleSize"},
    {"paper.crumples", "u_crumples"},
    {"paper.crumpleCount", "u_crumpleCount"},
    {"paper.drops", "u_drops"},
}};

// 运行时参数（窗口尺寸、图片信息）不属于预设，保存与加载时忽略
bool isRuntimeParameter(const std::string &name) {
    return name.rfind("canvas.", 0) == 0 || name.rfind("image.", 0) == 0 ||
           name.rfind("frame.", 0) == 0;
}

params::Preset settingsPreset(const params::ParameterSet &set, std::string name) {
    params::Preset preset = params::capturePreset(set, std::move(name));
    for (auto it = preset.values.begin(); it != preset.values.end();) {
        it = isRuntimeParameter(it->first) ? preset.values.erase(it) : std::next(it);
    }
    return preset;
}

// 内置预设：以默认设置为基础的若干变体
std::vector<params::Preset> builtinPresets(const params::ParameterSet &set) {
    std::vector<params::Preset> presets;
    presets.push_back(settingsPreset(set, "默认"));

    params::Preset flat = settingsPreset(set, "平整");
    flat.values["paper.folds"] = 0.0f;
    flat.values["paper.crumples"] = 0.0f;
    flat.values["paper.wrinkles"] = 0.0f;
    flat.values["paper.fiber"] = 0.6f;
    flat.values["paper.roughness"] = 0.8f;
    flat.values["paper.drops"] = 0.0f;
    presets.push_back(std::move(flat));

    params::Preset creased = settingsPreset(set, "褶皱");
    creased.values["paper.crumples"] = 0.9f;
    creased.values["paper.folds"] = 0.7f;
    creased.values["paper.angle"] = 120.0f;
    presets.push_back(std::move(creased));
    return presets;
}

void printPlacement(const params::ParameterSet &set) {
    const char *fit = set.get<int>("placement.fit") == 0   ? "none"
                      : set.get<int>("placement.fit") == 1 ? "contain"
                                                           : "cover";
    std::cout << "适配=" << fit << " 缩放=" << set.get<float>("placement.scale") << " 偏移=("
              << set.get<float>("placement.offsetX") << ", " << set.get<float>("placement.offsetY")
              << ") 旋转=" << set.get<float>("placement.rotation") << "°\n";
}

// 按键调节摆放参数。参数集合会自动裁剪到范围内。返回 true 表示按键被使用
bool adjustPlacement(params::ParameterSet &set, SDL_Keycode key) {
    constexpr float kOffsetStep = 0.05f;
    switch (key) {
        case SDLK_1: set.set("placement.fit", 0); return true;
        case SDLK_2: set.set("placement.fit", 1); return true;
        case SDLK_3: set.set("placement.fit", 2); return true;
        case SDLK_LEFT:
            set.set("placement.offsetX", set.get<float>("placement.offsetX") - kOffsetStep);
            return true;
        case SDLK_RIGHT:
            set.set("placement.offsetX", set.get<float>("placement.offsetX") + kOffsetStep);
            return true;
        case SDLK_DOWN:
            set.set("placement.offsetY", set.get<float>("placement.offsetY") - kOffsetStep);
            return true;
        case SDLK_UP:
            set.set("placement.offsetY", set.get<float>("placement.offsetY") + kOffsetStep);
            return true;
        case SDLK_Z: set.set("placement.scale", set.get<float>("placement.scale") / 1.1f); return true;
        case SDLK_X: set.set("placement.scale", set.get<float>("placement.scale") * 1.1f); return true;
        case SDLK_Q: set.set("placement.rotation", set.get<float>("placement.rotation") - 5.0f); return true;
        case SDLK_E: set.set("placement.rotation", set.get<float>("placement.rotation") + 5.0f); return true;
        case SDLK_0:
            for (const char *name : {"placement.fit", "placement.scale", "placement.rotation",
                                     "placement.originX", "placement.originY",
                                     "placement.offsetX", "placement.offsetY"}) {
                set.reset(name);
            }
            return true;
        default: return false;
    }
}

int run(int frameLimit) {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("Sorender 示例：纸张效果", kWidth, kHeight)) {
        std::cerr << "窗口创建失败: " << window.getError() << '\n';
        return 1;
    }

    const fs::path assets = SORENDER_EXAMPLE_ASSETS;

    const auto image = Sorender::io::loadImage(assets / "textures" / "flowers.png", 4, true);
    Sorender::Texture2D picture;
    picture.upload(image);
    Sorender::Texture2D noise;
    noise.upload(makeNoise());

    const float imageAspect = static_cast<float>(image.width) / static_cast<float>(image.height);
    const fs::path paperFragment = assets / "shaders" / "paper-texture.frag";
    auto paper = std::make_shared<Sorender::Shader>(Sorender::Shader::fromSource(
        kVertexSource, loadPaperFragment(paperFragment),
        paperFragment.string() + "（已替换模板占位符）"));

    const Sorender::Sampler clampSampler = [] {
        Sorender::Sampler sampler;
        sampler.setWrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        return sampler;
    }();
    const Sorender::Sampler repeatSampler;

    Sorender::TextureBinder textures;
    textures.set("u_image", picture.id(), &clampSampler);
    textures.set("u_noiseTexture", noise.id(), &repeatSampler);

    // 参数的所有者：外观与摆放由结构体拥有，运行时参数由参数集合拥有
    PaperLook look;
    Placement placement;
    params::ParameterSet parameters;
    params::inspectInto(parameters, "paper", look);
    params::inspectInto(parameters, "placement", placement);
    parameters.add("canvas.width", static_cast<float>(window.framebufferWidth()));
    parameters.add("canvas.height", static_cast<float>(window.framebufferHeight()));
    parameters.add("image.aspect", imageAspect);
    parameters.add("image.isImage", true);

    float frameMs = 0.0f;
    parameters.watch("frame.ms", "帧时间（毫秒）", [&frameMs] { return frameMs; }, 240);

    params::ShaderBinding binding(paper, parameters);
    for (const Mapping &mapping : kLookMappings) {
        binding.map(mapping.param, mapping.uniform);
    }
    binding.map("image.isImage", "u_isImage");

    // 派生 uniform：uSizing 由摆放参数与画布尺寸计算，任一输入改变时重算
    binding.derive("uSizing",
                   {"placement.fit", "placement.scale", "placement.rotation", "placement.originX",
                    "placement.originY", "placement.offsetX", "placement.offsetY", "canvas.width",
                    "canvas.height", "image.aspect"},
                   [](const Sorender::Shader &shader, const params::ParameterSet &set) {
                       render::ShaderSizing sizing;
                       sizing.fit = static_cast<render::ShaderFit>(set.get<int>("placement.fit"));
                       sizing.scale = set.get<float>("placement.scale");
                       sizing.rotation = set.get<float>("placement.rotation");
                       sizing.originX = set.get<float>("placement.originX");
                       sizing.originY = set.get<float>("placement.originY");
                       sizing.offsetX = set.get<float>("placement.offsetX");
                       sizing.offsetY = set.get<float>("placement.offsetY");
                       sizing.apply(shader, "uSizing",
                                    static_cast<int>(set.get<float>("canvas.width")),
                                    static_cast<int>(set.get<float>("canvas.height")),
                                    set.get<float>("image.aspect"));
                   });
    // 派生 uniform：图片宽高比
    binding.derive("u_imageAspectRatio", {"image.aspect"},
                   [](const Sorender::Shader &shader, const params::ParameterSet &set) {
                       shader.setFloat("u_imageAspectRatio", set.get<float>("image.aspect"));
                   });

    for (const std::string &issue : binding.issues()) {
        std::cerr << "映射问题: " << issue << '\n';
    }

    std::vector<params::Preset> presets = builtinPresets(parameters);
    std::size_t presetIndex = 0;

    // 控制面板：参数、监控、预设与着色器信息。运行时参数不进入预设
    SorenderUI::PresetPanel presetPanel(kPresetFile, [](const std::string &name) {
        return !isRuntimeParameter(name);
    });
    for (const params::Preset &preset : presets) presetPanel.add(preset);

    SorenderUI::UIWindow ui;
    if (!ui.initialize("Sorender 控制面板", 420, 720)) {
        std::cerr << "控制面板创建失败: " << ui.getError() << '\n';
        return 1;
    }
    ui.addPanel("参数", [&parameters] { SorenderUI::drawParameters(parameters); });
    ui.addPanel("监控", [&parameters] { SorenderUI::drawMonitors(parameters); });
    ui.addPanel("预设", [&] { presetPanel.draw(parameters); });
    ui.addPanel("着色器", [&] {
        SorenderUI::drawShaderInfo(*paper);
        SorenderUI::drawBindings(binding);
    });

    const render::FullscreenQuad quad;
    printPlacement(parameters);

    const std::uint32_t renderWindowId = SDL_GetWindowID(window.getWindow());

    // 按需重绘：空闲时阻塞等待事件；事件与参数改动才会触发绘制
    Sorender::RedrawScheduler redraw;
    redraw.request();
    parameters.addListener([&redraw](std::string_view, const params::ParamValue &) { redraw.request(); });

    bool running = true;
    int frame = 0;
    std::uint32_t lastTicks = SDL_GetTicks();
    while (running && (frameLimit == 0 || frame < frameLimit)) {
        if (frameLimit > 0) redraw.request();  // --frames 模式每轮都绘制
        const bool draw = redraw.pump([&](const SDL_Event &event) {
            redraw.request();
            // 切换键与面板的事件由控制面板处理；场景的按键只来自渲染窗口
            const bool captured = ui.capturingToggleKey();
            ui.processEvent(event);
            if (window.processEvent(event)) return;
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                 event.window.windowID == renderWindowId)) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == renderWindowId &&
                       !captured) {
                if (event.key.key == SDLK_ESCAPE) {
                    running = false;
                    return;
                }
                const SDL_Keycode key = event.key.key;
                if (key == SDLK_P) {
                    params::saveFile(settingsPreset(parameters, "我的预设"), kPresetFile);
                    std::cout << "已保存到 " << kPresetFile << '\n';
                } else if (key == SDLK_L) {
                    try {
                        const auto skipped = params::applyPreset(parameters, params::loadFile(kPresetFile));
                        std::cout << "已加载 " << kPresetFile << "，跳过 " << skipped.size() << " 项\n";
                    } catch (const std::exception &e) {
                        std::cerr << e.what() << '\n';
                    }
                } else if (key == SDLK_LEFTBRACKET || key == SDLK_RIGHTBRACKET) {
                    const std::size_t count = presets.size();
                    presetIndex = key == SDLK_RIGHTBRACKET ? (presetIndex + 1) % count
                                                           : (presetIndex + count - 1) % count;
                    const auto skipped = params::applyPreset(parameters, presets[presetIndex]);
                    std::cout << "预设：" << presets[presetIndex].name << "（跳过 " << skipped.size() << " 项）\n";
                    printPlacement(parameters);
                } else if (adjustPlacement(parameters, key)) {
                    printPlacement(parameters);
                }
            }
        });
        if (!draw) continue;

        const std::uint32_t ticks = SDL_GetTicks();
        frameMs = static_cast<float>(ticks - lastTicks);
        lastTicks = ticks;
        parameters.sample();

        const int width = window.framebufferWidth();
        const int height = window.framebufferHeight();
        if (width <= 0 || height <= 0) {  // 最小化时跳过绘制，恢复时的尺寸事件会再次请求绘制
            redraw.frameDone();
            continue;
        }

        // 窗口尺寸是运行时参数，只有改变时才通知派生 uniform
        parameters.set("canvas.width", static_cast<float>(width));
        parameters.set("canvas.height", static_cast<float>(height));
        binding.sync();

        paper->useShader();
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        textures.apply(*paper);
        quad.draw();
        textures.unbind();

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
