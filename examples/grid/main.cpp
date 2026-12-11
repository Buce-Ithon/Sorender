// 示例：平面网格背景。网格的坐标原点位于窗口正中央（可平移），x 轴向右为正，y 轴向上为正。
// 单个网格的宽度与高度（像素）由控制面板调节。
//
// 交互（均可在"视图"面板中开启或关闭）：
//   高亮：鼠标移动时高亮光标所在的网格，并显示网格坐标（"坐标"面板）
//   标记：开启时鼠标左键在最近的网格交点添加标记（最多 64 个）；右键随时清除
//   拖拽模式：开启后左键拖动可以平移背景网格，标记跟随网格移动；"复位视图"把网格平移回中心
//
// 空闲时不绘制：窗口只在鼠标事件、其他窗口事件或参数改动时重绘（Sorender::RedrawScheduler）。
//
// 用法：example_grid [--frames N]
// 操作（渲染窗口获得焦点时）：/ 显示或隐藏控制面板，ESC 退出。

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "SDL3/SDL.h"
#include "SorenderParams/Inspect.h"
#include "SorenderParams/ParameterSet.h"
#include "SorenderParams/ShaderBinding.h"
#include "SorenderUI/UIWindow.h"
#include "SorenderUI/Widgets.h"
#include "core/RedrawScheduler.h"
#include "core/SDLOpenGLWindow.h"
#include "core/Shader.h"
#include "diagnostics/GLDiagnostics.h"
#include "glad/glad.h"
#include "glm/glm.hpp"
#include "imgui.h"
#include "render/FullscreenQuad.h"

namespace params = Sorender::params;
namespace render = Sorender::render;

namespace {

constexpr int kWidth = 900;
constexpr int kHeight = 600;
constexpr std::size_t kMaxMarkers = 64;
constexpr std::size_t kMaxCellMarks = 128;

// 覆盖窗口的顶点着色器（与 example_paper 相同，不需要顶点数据）
constexpr std::string_view kVertexSource = R"(#version 330 core
void main() {
    ivec2 p = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(vec2(p) * 2.0 - 1.0, 0.0, 1.0);
}
)";

// 所有坐标都是相对窗口中心的像素坐标（y 向上）。gl_FragCoord 的原点在左下角，减去半个窗口尺寸即可。
// uPan 是网格的平移量：减去它之后，p 就是网格坐标系中的像素位置
constexpr std::string_view kFragmentSource = R"(#version 330 core
uniform vec2 uResolution;
uniform vec2 uPan;
uniform vec2 uCell;
uniform float uLineWidth;
uniform vec4 uBackground;
uniform vec4 uLineColor;
uniform vec4 uAxisColor;
uniform vec4 uCellHighlight;
uniform vec4 uMarkerColor;
uniform bool uHasCursor;
uniform vec2 uCursor;
uniform int uMarkerCount;
uniform vec2 uMarkers[64];
uniform int uCellMarkCount;
uniform vec2 uCellMarks[128];
uniform vec4 uCellMarkColor;
out vec4 fragColor;

// 距离 d 处的线的透明度，线宽为 w 像素
float lineAlpha(float d, float w) {
    return 1.0 - smoothstep(w * 0.5, w * 0.5 + 1.0, d);
}

void main() {
    vec2 p = gl_FragCoord.xy - uResolution * 0.5 - uPan;

    // 到最近的竖线、横线的距离
    vec2 distance = abs(p - uCell * round(p / uCell));
    float grid = max(lineAlpha(distance.x, uLineWidth), lineAlpha(distance.y, uLineWidth));
    float axis = max(lineAlpha(abs(p.x), 2.0), lineAlpha(abs(p.y), 2.0));

    vec4 color = uBackground;
    vec2 cellIndex = floor(p / uCell);
    for (int i = 0; i < uCellMarkCount; ++i) {
        if (all(equal(cellIndex, uCellMarks[i]))) {
            color = mix(color, uCellMarkColor, uCellMarkColor.a);
            break;
        }
    }
    color = mix(color, uLineColor, grid * uLineColor.a);
    if (uHasCursor && all(equal(floor(p / uCell), floor(uCursor / uCell)))) {
        color = mix(color, uCellHighlight, uCellHighlight.a);
    }
    color = mix(color, uAxisColor, axis * uAxisColor.a);

    for (int i = 0; i < uMarkerCount; ++i) {
        float d = length(p - uMarkers[i]);
        color = mix(color, uMarkerColor, (1.0 - smoothstep(5.5, 6.5, d)) * uMarkerColor.a);
    }
    fragColor = color;
}
)";

// 网格的外观参数。对象拥有自己的数据，参数通过 inspect() 注册为 grid.*
// 视图开关（高亮、标记、拖拽）由"视图"面板直接修改，不作为参数
struct GridLook {
    float cellWidth = 60.0f;   // 单个网格的宽度（像素）
    float cellHeight = 60.0f;  // 单个网格的高度（像素）
    float lineWidth = 1.0f;
    glm::vec4 background{0.10f, 0.11f, 0.13f, 1.0f};
    glm::vec4 line{0.30f, 0.32f, 0.36f, 1.0f};
    glm::vec4 axis{0.85f, 0.45f, 0.20f, 1.0f};
    glm::vec4 cellHighlight{0.25f, 0.55f, 0.90f, 0.25f};
    glm::vec4 marker{0.95f, 0.85f, 0.25f, 1.0f};
    glm::vec4 cellMark{0.20f, 0.75f, 0.45f, 0.45f};

    bool highlight = true;      // 高亮光标所在的网格
    bool markers = true;        // 显示点标记，开启时左键添加点标记
    bool showCellMarks = true;  // 显示网格标记，开启时左键可以标记网格
    bool markCells = false;     // 左键标记网格（否则左键添加点标记）
    bool dragMode = false;      // 拖拽模式：左键拖动平移网格

    template <typename I>
    void inspect(I &in) {
        in.field("cellWidth", cellWidth, {.description = "单个网格的宽度（像素）", .min = 5.0f, .max = 400.0f, .step = 1.0f});
        in.field("cellHeight", cellHeight, {.description = "单个网格的高度（像素）", .min = 5.0f, .max = 400.0f, .step = 1.0f});
        in.field("lineWidth", lineWidth, {.description = "网格线宽度（像素）", .min = 0.5f, .max = 6.0f});
        in.field("background", background, {.isColor = true});
        in.field("line", line, {.isColor = true});
        in.field("axis", axis, {.isColor = true});
        in.field("cellHighlight", cellHighlight, {.isColor = true});
        in.field("marker", marker, {.isColor = true});
        in.field("cellMark", cellMark, {.isColor = true});
    }
};

// 参数名与 uniform 名的对应关系。uCell 由宽高派生
struct Mapping {
    const char *param;
    const char *uniform;
};
constexpr std::array<Mapping, 7> kLookMappings = {{
    {"grid.lineWidth", "uLineWidth"},
    {"grid.background", "uBackground"},
    {"grid.line", "uLineColor"},
    {"grid.axis", "uAxisColor"},
    {"grid.cellHighlight", "uCellHighlight"},
    {"grid.marker", "uMarkerColor"},
    {"grid.cellMark", "uCellMarkColor"},
}};

// 窗口坐标（左上角为原点，y 向下，单位为点）转换为以窗口中心为原点、y 向上的像素坐标
glm::vec2 toCenteredPixels(glm::vec2 windowPos, glm::vec2 windowSize, glm::vec2 framebufferSize) {
    const glm::vec2 scale = windowSize.x > 0.0f && windowSize.y > 0.0f
                                ? framebufferSize / windowSize
                                : glm::vec2(1.0f);
    const glm::vec2 pixel = windowPos * scale;
    return {pixel.x - framebufferSize.x * 0.5f, framebufferSize.y * 0.5f - pixel.y};
}

// 切换格子的标记：已标记则取消，否则添加（超过上限时移除最早的标记）
void toggleCellMark(std::vector<glm::ivec2> &cellMarks, glm::ivec2 cell) {
    const auto found = std::find(cellMarks.begin(), cellMarks.end(), cell);
    if (found != cellMarks.end()) {
        cellMarks.erase(found);
        return;
    }
    if (cellMarks.size() >= kMaxCellMarks) cellMarks.erase(cellMarks.begin());
    cellMarks.push_back(cell);
}

int run(int frameLimit) {
    Sorender::SDLOpenGLWindow window;
    if (!window.initialize("Sorender 示例：网格坐标", kWidth, kHeight)) {
        std::cerr << "窗口创建失败: " << window.getError() << '\n';
        return 1;
    }

    auto grid = std::make_shared<Sorender::Shader>(Sorender::Shader::fromSource(
        kVertexSource, kFragmentSource, "内嵌于 examples/grid/main.cpp"));

    GridLook look;
    params::ParameterSet parameters;
    params::inspectInto(parameters, "grid", look);

    params::ShaderBinding binding(grid, parameters);
    for (const Mapping &mapping : kLookMappings) {
        binding.map(mapping.param, mapping.uniform);
    }
    binding.derive("uCell", {"grid.cellWidth", "grid.cellHeight"},
                   [](const Sorender::Shader &shader, const params::ParameterSet &set) {
                       shader.setVec2("uCell", set.get<float>("grid.cellWidth"),
                                      set.get<float>("grid.cellHeight"));
                   });
    for (const std::string &issue : binding.issues()) {
        std::cerr << "映射问题: " << issue << '\n';
    }

    // 按需重绘：空闲时阻塞等待事件；鼠标、窗口事件与参数改动才会触发绘制
    Sorender::RedrawScheduler redraw;
    redraw.request();
    parameters.addListener([&redraw](std::string_view, const params::ParamValue &) { redraw.request(); });

    // 交互状态。鼠标位置保存为窗口坐标，绘制时再换算，窗口改变大小后位置仍然正确
    glm::vec2 mouseWindow{0.0f};
    bool hasMouse = false;
    bool dragging = false;
    glm::vec2 dragLastWindow{0.0f};
    glm::vec2 pan{0.0f};              // 网格平移量（像素，y 向上）
    std::vector<glm::ivec2> markers;     // 点标记：网格交点的整数坐标（网格坐标系）
    std::vector<glm::ivec2> cellMarks;  // 网格标记：被标记格子的整数索引（网格坐标系）

    // 绘制时更新，供面板显示
    glm::vec2 cursorGrid{0.0f};
    glm::ivec2 cursorCell{0};

    SorenderUI::UIWindow ui;
    if (!ui.initialize("Sorender 控制面板", 420, 720)) {
        std::cerr << "控制面板创建失败: " << ui.getError() << '\n';
        return 1;
    }
    ui.addPanel("参数", [&parameters] { SorenderUI::drawParameters(parameters); });
    ui.addPanel("视图", [&] {
        if (ImGui::Checkbox("高亮光标所在的网格", &look.highlight)) redraw.request();
        if (ImGui::Checkbox("显示点标记（开启时左键添加）", &look.markers)) redraw.request();
        if (ImGui::Checkbox("显示网格标记（开启时左键可标记网格）", &look.showCellMarks)) redraw.request();
        if (ImGui::Checkbox("左键标记网格（关闭时左键添加点标记）", &look.markCells)) redraw.request();
        if (ImGui::Checkbox("拖拽模式（左键拖动网格，不添加标记）", &look.dragMode)) {
            dragging = false;
            redraw.request();
        }
        ImGui::Separator();
        ImGui::Text("平移: (%.0f, %.0f) 像素", pan.x, pan.y);
        if (ImGui::Button("复位视图")) {
            pan = glm::vec2(0.0f);
            redraw.request();
        }
    });
    ui.addPanel("坐标", [&] {
        if (hasMouse) {
            ImGui::Text("网格坐标: x = %.2f, y = %.2f", cursorGrid.x, cursorGrid.y);
            ImGui::Text("所在网格: (%d, %d)", cursorCell.x, cursorCell.y);
        } else {
            ImGui::TextDisabled("鼠标不在窗口内");
        }
        ImGui::Separator();
        ImGui::Text("点标记: %d / %d", static_cast<int>(markers.size()), static_cast<int>(kMaxMarkers));
        ImGui::Text("网格标记: %d / %d", static_cast<int>(cellMarks.size()), static_cast<int>(kMaxCellMarks));
        if (ImGui::Button("清除全部标记")) {
            markers.clear();
            cellMarks.clear();
            redraw.request();
        }
    });

    const render::FullscreenQuad quad;
    const std::uint32_t renderWindowId = SDL_GetWindowID(window.getWindow());

    // 窗口坐标转换为当前窗口中的像素坐标（y 向上，原点在中心）
    auto centeredPixel = [&window](glm::vec2 pos) {
        int width = 0;
        int height = 0;
        SDL_GetWindowSize(window.getWindow(), &width, &height);
        return toCenteredPixels(pos, glm::vec2(width, height),
                                glm::vec2(window.framebufferWidth(), window.framebufferHeight()));
    };
    // 窗口坐标的位移转换为像素位移（y 向上）
    auto windowDeltaToPixels = [&window](glm::vec2 delta) {
        int width = 0;
        int height = 0;
        SDL_GetWindowSize(window.getWindow(), &width, &height);
        if (width <= 0 || height <= 0) return glm::vec2(0.0f);
        const glm::vec2 scale = glm::vec2(window.framebufferWidth(), window.framebufferHeight()) /
                                glm::vec2(width, height);
        const glm::vec2 pixels = delta * scale;
        return glm::vec2(pixels.x, -pixels.y);
    };

    bool running = true;
    int frame = 0;
    while (running && (frameLimit == 0 || frame < frameLimit)) {
        if (frameLimit > 0) redraw.request();  // --frames 模式每轮都绘制
        const bool draw = redraw.pump([&](const SDL_Event &event) {
            redraw.request();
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
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.windowID == renderWindowId) {
                const glm::vec2 position(event.motion.x, event.motion.y);
                if (dragging) {
                    pan += windowDeltaToPixels(position - dragLastWindow);
                    dragLastWindow = position;
                }
                mouseWindow = position;
                hasMouse = true;
            } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE &&
                       event.window.windowID == renderWindowId) {
                hasMouse = false;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.windowID == renderWindowId) {
                mouseWindow = {event.button.x, event.button.y};
                hasMouse = true;
                if (event.button.button == SDL_BUTTON_LEFT) {
                    if (look.dragMode) {
                        dragging = true;
                        dragLastWindow = mouseWindow;
                    } else {
                        // 标记位于网格坐标系中，点击位置要先扣除平移量
                        const glm::vec2 cell(look.cellWidth, look.cellHeight);
                        const glm::vec2 world = centeredPixel(mouseWindow) - pan;
                        if (look.markCells) {
                            if (look.showCellMarks) {
                                toggleCellMark(cellMarks, glm::ivec2(glm::floor(world / cell)));
                            }
                        } else if (look.markers) {
                            if (markers.size() >= kMaxMarkers) markers.erase(markers.begin());
                            markers.push_back(glm::ivec2(glm::round(world / cell)));
                        }
                    }
                } else if (event.button.button == SDL_BUTTON_RIGHT) {
                    markers.clear();
                    cellMarks.clear();
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.windowID == renderWindowId &&
                       event.button.button == SDL_BUTTON_LEFT) {
                dragging = false;
            }
        });
        if (!draw) continue;

        const int width = window.framebufferWidth();
        const int height = window.framebufferHeight();
        if (width <= 0 || height <= 0) {  // 最小化时跳过绘制，恢复时的尺寸事件会再次请求绘制
            redraw.frameDone();
            continue;
        }

        const glm::vec2 cell(look.cellWidth, look.cellHeight);
        const glm::vec2 cursor = hasMouse ? centeredPixel(mouseWindow) - pan : glm::vec2(0.0f);
        cursorGrid = cursor / cell;
        cursorCell = glm::ivec2(glm::floor(cursorGrid));

        std::vector<glm::vec2> markerPixels;
        if (look.markers) {
            markerPixels.reserve(markers.size());
            for (const glm::ivec2 &node : markers) markerPixels.push_back(glm::vec2(node) * cell);
        }

        std::vector<glm::vec2> cellPixels;  // 着色器中用浮点数保存格子索引
        if (look.showCellMarks) {
            cellPixels.reserve(cellMarks.size());
            for (const glm::ivec2 &cellIndex : cellMarks) cellPixels.push_back(glm::vec2(cellIndex));
        }

        grid->useShader();
        binding.sync();
        grid->setInt("uCellMarkCount", static_cast<int>(cellPixels.size()));
        grid->setVec2Array("uCellMarks", cellPixels);
        grid->setVec2("uResolution", static_cast<float>(width), static_cast<float>(height));
        grid->setVec2("uPan", pan);
        grid->setBool("uHasCursor", hasMouse && look.highlight);
        grid->setVec2("uCursor", cursor);
        grid->setInt("uMarkerCount", static_cast<int>(markerPixels.size()));
        grid->setVec2Array("uMarkers", markerPixels);

        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        quad.draw();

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
