// 示例：平面网格上的图形绘制。网格原点位于窗口正中央（可平移），x 轴向右为正，y 轴向上为正。
// 背景网格、矩形、玩家、碰撞箱等的绘制由 Sorender::render::GridRenderer 完成，本示例只负责：
//   - 交互（鼠标、滚轮、按键）与对象数据（SorenderObject::Scene）；
//   - 把对象转换为 GridScene 交给渲染器；
//   - 控制面板（SorenderUI）。
//
// 左键功能（视图面板中选择，互斥）：
//   添加点标记：在最近的网格交点添加点标记（最多 64 个）
//   标记网格：  单击切换光标所在格子的标记（最多 128 个）
//   绘制矩形：  按住拖动绘制矩形，松开完成并自动选中（最多 64 个）；角点可以吸附到网格交点
//   选择与移动：点击选中矩形（重叠时选中最上层的），拖动移动；合并后的组整体移动；点击空白处取消选中
//   拖拽平移：  拖动平移背景网格
// 玩家用 WASD 或方向键移动，与实体碰撞；"图形"面板列出所有矩形，可以勾选后合并为一组，
// 也可以调节坐标、尺寸、实体、重力与碰撞箱边距。Delete 键或面板按钮删除选中的矩形。
// 右键清除全部标记和图形（玩家保留）。
//
// 空闲时不绘制：窗口只在鼠标、滚轮、按键、其他窗口事件、参数改动或物体下落时重绘（Sorender::RedrawScheduler）。
//
// 用法：example_shape [--frames N]
// 操作（渲染窗口获得焦点时）：/ 显示或隐藏控制面板，Delete 删除选中的矩形，ESC 退出。

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SDL3/SDL.h"
#include "SorenderObject/PlayerObject.h"
#include "SorenderObject/RectObject.h"
#include "SorenderObject/Scene.h"
#include "SorenderParams/Inspect.h"
#include "SorenderParams/ParameterSet.h"
#include "SorenderUI/UIWindow.h"
#include "SorenderUI/Widgets.h"
#include "core/RedrawScheduler.h"
#include "core/SDLOpenGLWindow.h"
#include "diagnostics/GLDiagnostics.h"
#include "glm/glm.hpp"
#include "imgui.h"
#include "render/GridRenderer.h"

namespace params = Sorender::params;
namespace render = Sorender::render;
namespace obj = SorenderObject;

namespace {

constexpr int kWidth = 900;
constexpr int kHeight = 600;
constexpr std::size_t kMaxMarkers = render::GridRenderer::kMaxMarkers;
constexpr std::size_t kMaxCellMarks = render::GridRenderer::kMaxCellMarks;
constexpr std::size_t kMaxRects = render::GridRenderer::kMaxRects;
constexpr float kMinZoom = 0.25f;
constexpr float kMaxZoom = 8.0f;
constexpr float kZoomStep = 1.1f;
constexpr float kSliderRange = 50.0f;  // 面板中坐标滑条的范围（格）
constexpr float kMinRectSize = 0.25f;  // 不吸附时矩形的最小宽高（格）

// 左键的功能，在"视图"面板中选择
enum class LeftTool { Point, Cell, Rect, Select, Pan };

// 视图选项：由面板直接修改，不作为参数
struct ViewOptions {
    bool highlight = true;            // 高亮光标所在的网格
    bool markers = true;              // 显示点标记
    bool showCellMarks = true;        // 显示网格标记
    bool showShapes = true;           // 显示图形
    bool showCollisionBoxes = false;  // 显示实体的碰撞箱
    bool zoomEnabled = true;          // 滚轮缩放
    bool snapRects = true;            // 矩形角点吸附到网格交点
    LeftTool tool = LeftTool::Point;
};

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
    if (!window.initialize("Sorender 示例：网格图形", kWidth, kHeight)) {
        std::cerr << "窗口创建失败: " << window.getError() << '\n';
        return 1;
    }

    // 网格渲染器：外观参数（grid.*）就是它的 style()，直接注册为参数
    render::GridRenderer renderer;
    std::string rendererError;
    if (!renderer.initialize(&rendererError)) {
        std::cerr << "网格渲染器初始化失败: " << rendererError << '\n';
        return 1;
    }
    params::ParameterSet parameters;
    params::inspectInto(parameters, "grid", renderer.style());

    // 按需重绘：空闲时阻塞等待事件；鼠标、滚轮、按键、窗口事件与参数改动才会触发绘制
    Sorender::RedrawScheduler redraw;
    redraw.request();
    parameters.addListener([&redraw](std::string_view, const params::ParamValue &) { redraw.request(); });

    ViewOptions options;

    // 图形对象。对象属性注册到参数集合（object.<id>.*），显示在"参数"面板中
    obj::Scene scene;
    const obj::ObjectId playerId = scene.add(std::make_unique<obj::PlayerObject>(glm::vec2(0.0f), glm::vec2(1.0f)));
    scene.bindParameters(parameters);
    obj::Selection &selection = scene.selection();
    auto isPlayer = [&scene](obj::ObjectId id) {
        return dynamic_cast<const obj::PlayerObject *>(scene.find(id)) != nullptr;
    };

    // 玩家的移动键状态（WASD 与方向键）
    bool keyUp = false;
    bool keyDown = false;
    bool keyLeft = false;
    bool keyRight = false;
    auto movementKey = [&](SDL_Keycode key) -> bool * {
        switch (key) {
            case SDLK_W: case SDLK_UP: return &keyUp;
            case SDLK_S: case SDLK_DOWN: return &keyDown;
            case SDLK_A: case SDLK_LEFT: return &keyLeft;
            case SDLK_D: case SDLK_RIGHT: return &keyRight;
            default: return nullptr;
        }
    };
    std::uint32_t lastMoveTicks = SDL_GetTicks();

    // 交互状态。鼠标位置保存为窗口坐标，绘制时再换算，窗口改变大小后位置仍然正确
    glm::vec2 mouseWindow{0.0f};
    bool hasMouse = false;
    bool dragging = false;
    glm::vec2 dragLastWindow{0.0f};
    glm::vec2 pan{0.0f};  // 平移量（像素，y 向上）
    float zoom = 1.0f;

    std::vector<glm::ivec2> markers;    // 点标记：网格交点的整数坐标
    std::vector<glm::ivec2> cellMarks;  // 网格标记：被标记格子的整数索引

    bool drawingRect = false;
    glm::vec2 rectStart{0.0f};
    glm::vec2 rectCurrent{0.0f};

    std::optional<obj::ObjectId> movingId;  // 正在移动的对象（整组一起移动）
    glm::vec2 moveStartUnits{0.0f};
    glm::vec2 moveApplied{0.0f};  // 已经应用到对象上的位移（格）

    // 绘制时更新，供面板显示
    glm::vec2 cursorGrid{0.0f};
    glm::ivec2 cursorCell{0};

    // 删除选中的矩形（玩家不能删除）
    auto deleteSelected = [&] {
        if (const auto primary = selection.primary(); primary && !isPlayer(*primary)) {
            scene.remove(*primary);
        }
        movingId.reset();
        redraw.request();
    };
    // 删除全部图形，保留玩家
    auto removeShapes = [&] {
        for (const obj::ObjectId id : scene.ids()) {
            if (!isPlayer(id)) scene.remove(id);
        }
        selection.clearMarks();
        drawingRect = false;
        movingId.reset();
    };
    // 矩形的数量（不包括玩家）
    auto shapeCount = [&] { return scene.size() - 1; };
    // 当前缩放后单个网格的宽高（像素）
    auto cellSize = [&] { return glm::vec2(renderer.style().cellWidth, renderer.style().cellHeight) * zoom; };

    SorenderUI::UIWindow ui;
    if (!ui.initialize("Sorender 控制面板", 420, 720)) {
        std::cerr << "控制面板创建失败: " << ui.getError() << '\n';
        return 1;
    }
    ui.addPanel("参数", [&parameters] { SorenderUI::drawParameters(parameters); });
    ui.addPanel("视图", [&] {
        ImGui::TextDisabled("移动玩家：W A S D 或方向键");
        if (ImGui::Checkbox("高亮光标所在的网格", &options.highlight)) redraw.request();
        if (ImGui::Checkbox("显示点标记", &options.markers)) redraw.request();
        if (ImGui::Checkbox("显示网格标记", &options.showCellMarks)) redraw.request();
        if (ImGui::Checkbox("显示图形", &options.showShapes)) redraw.request();
        if (ImGui::Checkbox("显示碰撞箱（实体的碰撞范围）", &options.showCollisionBoxes)) redraw.request();
        ImGui::Separator();
        ImGui::Text("左键功能");
        constexpr std::array<const char *, 5> toolNames{"添加点标记", "标记网格", "绘制矩形", "选择与移动", "拖拽平移"};
        for (std::size_t i = 0; i < toolNames.size(); ++i) {
            const LeftTool tool = static_cast<LeftTool>(i);
            if (ImGui::RadioButton(toolNames[i], options.tool == tool)) {
                options.tool = tool;
                dragging = false;
                drawingRect = false;
                movingId.reset();
                redraw.request();
            }
        }
        ImGui::Separator();
        if (ImGui::Checkbox("滚轮缩放（以光标为中心）", &options.zoomEnabled)) redraw.request();
        ImGui::Text("缩放: %.2f 倍", zoom);
        if (ImGui::Button("复位缩放")) {
            pan *= 1.0f / zoom;  // 以窗口中心为基准复位，中心处的内容保持不动
            zoom = 1.0f;
            redraw.request();
        }
        ImGui::SameLine();
        if (ImGui::Button("复位视图")) {
            pan = glm::vec2(0.0f);
            redraw.request();
        }
        ImGui::Text("平移: (%.0f, %.0f) 像素", pan.x, pan.y);
    });
    ui.addPanel("图形", [&] {
        if (ImGui::Checkbox("矩形角点吸附到网格交点", &options.snapRects)) redraw.request();
        ImGui::Text("矩形: %d / %d", static_cast<int>(shapeCount()), static_cast<int>(kMaxRects));

        // 所有矩形的列表：勾选用于合并，点击编号选中
        const std::vector<obj::ObjectId> ids = scene.ids();
        // 矩形的编号：按添加顺序从 1 开始，不计玩家
        auto ordinalOf = [&](obj::ObjectId id) {
            int ordinal = 1;
            for (const obj::ObjectId other : ids) {
                if (other == id) break;
                if (!isPlayer(other)) ++ordinal;
            }
            return ordinal;
        };
        constexpr ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                               ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable("rects", 6, tableFlags, ImVec2(0.0f, 170.0f))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("勾选");
            ImGui::TableSetupColumn("编号");
            ImGui::TableSetupColumn("组");
            ImGui::TableSetupColumn("实体");
            ImGui::TableSetupColumn("左下角 (x, y)");
            ImGui::TableSetupColumn("宽 × 高");
            ImGui::TableHeadersRow();
            for (const obj::ObjectId id : ids) {
                obj::Object *object = scene.find(id);
                const obj::Bounds bounds = object->bounds();
                bool checked = selection.isMarked(id);
                const bool player = isPlayer(id);
                ImGui::PushID(static_cast<int>(id));
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (player) {
                    ImGui::TextDisabled("-");
                } else if (ImGui::Checkbox("##check", &checked)) {
                    selection.mark(id, checked);
                }
                ImGui::TableSetColumnIndex(1);
                const bool isSelected = selection.primary() == id;
                const std::string label = player ? "玩家" : "#" + std::to_string(ordinalOf(id));
                if (ImGui::Selectable(label.c_str(), isSelected, ImGuiSelectableFlags_SpanAllColumns)) {
                    selection.select(id);
                }
                ImGui::TableSetColumnIndex(2);
                if (object->groupId() >= 0) {
                    ImGui::Text("%d", object->groupId() + 1);
                } else {
                    ImGui::TextDisabled("-");
                }
                ImGui::TableSetColumnIndex(3);
                if (ImGui::Checkbox("##solid", &object->solid)) redraw.request();
                ImGui::TableSetColumnIndex(4);
                ImGui::Text("(%.2f, %.2f)", bounds.min.x, bounds.min.y);
                ImGui::TableSetColumnIndex(5);
                ImGui::Text("%.2f × %.2f", bounds.size().x, bounds.size().y);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        std::vector<obj::ObjectId> mergeable;  // 合并时不包括玩家
        for (const obj::ObjectId id : selection.marked()) {
            if (!isPlayer(id)) mergeable.push_back(id);
        }
        ImGui::BeginDisabled(mergeable.size() < 2);
        if (ImGui::Button("合并勾选的矩形")) {
            scene.group(mergeable);
            selection.clearMarks();
            redraw.request();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        const obj::Object *primaryObject = selection.primary() ? scene.find(*selection.primary()) : nullptr;
        ImGui::BeginDisabled(!primaryObject || primaryObject->groupId() < 0);
        if (ImGui::Button("取消所选矩形的合并")) {
            scene.ungroup(*selection.primary());
            redraw.request();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("清空勾选")) selection.clearMarks();
        ImGui::Separator();

        auto *rect = primaryObject ? dynamic_cast<obj::RectObject *>(scene.find(*selection.primary())) : nullptr;
        if (!rect) {
            ImGui::TextDisabled("点击列表中的编号选中矩形，或在画布上点击矩形。");
            return;
        }
        glm::vec2 corner = rect->position;
        glm::vec2 size = rect->size;
        if (isPlayer(*selection.primary())) {
            ImGui::Text("选中: 玩家（用 WASD 或方向键移动）");
        } else {
            ImGui::Text("选中: 第 %d 个矩形", ordinalOf(*selection.primary()));
        }
        ImGui::Text("左下角坐标: (%.2f, %.2f) 格", corner.x, corner.y);
        ImGui::Text("宽度（x）: %.2f 格，高度（y）: %.2f 格", size.x, size.y);
        ImGui::Separator();
        bool changed = false;
        if (ImGui::SliderFloat("左下角 x", &corner.x, -kSliderRange, kSliderRange, "%.2f")) changed = true;
        if (ImGui::SliderFloat("左下角 y", &corner.y, -kSliderRange, kSliderRange, "%.2f")) changed = true;
        if (ImGui::SliderFloat("宽度", &size.x, kMinRectSize, kSliderRange, "%.2f")) changed = true;
        if (ImGui::SliderFloat("高度", &size.y, kMinRectSize, kSliderRange, "%.2f")) changed = true;
        if (changed) {
            if (options.snapRects) {
                corner = glm::round(corner);
                size = glm::max(glm::round(size), glm::vec2(1.0f));
            } else {
                size = glm::max(size, glm::vec2(kMinRectSize));
            }
            rect->position = corner;
            rect->size = size;
            redraw.request();
        }
        ImGui::Separator();
        if (ImGui::Checkbox("实体（有碰撞箱，阻挡其他实体）", &rect->solid)) redraw.request();
        if (ImGui::SliderFloat("重力（正值向下）", &rect->gravity, -30.0f, 30.0f, "%.2f 格/秒²")) {
            if (rect->gravity == 0.0f) rect->fallSpeed = 0.0f;  // 重力取消后停止下落
            redraw.request();
        }
        if (ImGui::SliderFloat("碰撞箱边距", &rect->collisionPadding, -0.5f, 2.0f, "%.2f 格")) redraw.request();
        ImGui::Separator();
        if (ImGui::Button("删除选中的矩形")) deleteSelected();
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
        if (ImGui::Button("清除全部标记与图形")) {
            markers.clear();
            cellMarks.clear();
            removeShapes();
            redraw.request();
        }
    });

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
    // 光标所在的网格坐标（单位：格，已扣除平移）
    auto unitsAt = [&](glm::vec2 windowPos) { return (centeredPixel(windowPos) - pan) / cellSize(); };
    // 吸附开启时取最近的网格交点
    auto toGrid = [&](glm::vec2 units) { return options.snapRects ? glm::vec2(glm::round(units)) : units; };
    // 以光标为中心缩放：光标下的内容保持不动（没有光标时以窗口中心为准）
    auto zoomAt = [&](float steps) {
        const float oldZoom = zoom;
        zoom = std::clamp(zoom * std::pow(kZoomStep, steps), kMinZoom, kMaxZoom);
        const glm::vec2 anchor = hasMouse ? centeredPixel(mouseWindow) : glm::vec2(0.0f);
        pan = anchor - (anchor - pan) * (zoom / oldZoom);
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
            } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == renderWindowId &&
                       !captured && event.key.key == SDLK_DELETE) {
                deleteSelected();
            } else if ((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
                       event.key.windowID == renderWindowId && movementKey(event.key.key) != nullptr) {
                *movementKey(event.key.key) = event.type == SDL_EVENT_KEY_DOWN;
                redraw.request();
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && event.window.windowID == renderWindowId) {
                keyUp = keyDown = keyLeft = keyRight = false;  // 失去焦点时不会收到松开事件，需要清除
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.windowID == renderWindowId) {
                const glm::vec2 position(event.motion.x, event.motion.y);
                if (dragging) {
                    pan += windowDeltaToPixels(position - dragLastWindow);
                    dragLastWindow = position;
                }
                if (movingId) {
                    glm::vec2 delta = unitsAt(position) - moveStartUnits;
                    if (options.snapRects) delta = glm::round(delta);
                    if (isPlayer(*movingId)) {
                        // 玩家拖动也要碰撞检测；被挡住的部分不会累积，光标回到可行区域后继续移动
                        moveApplied += scene.moveWithCollision(*movingId, delta - moveApplied);
                    } else {
                        scene.translateGroup(*movingId, delta - moveApplied);
                        moveApplied = delta;
                    }
                }
                mouseWindow = position;
                hasMouse = true;
                if (drawingRect) rectCurrent = toGrid(unitsAt(position));
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL && event.wheel.windowID == renderWindowId) {
                if (options.zoomEnabled && event.wheel.y != 0.0f) zoomAt(event.wheel.y);
            } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE &&
                       event.window.windowID == renderWindowId) {
                hasMouse = false;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.windowID == renderWindowId) {
                mouseWindow = {event.button.x, event.button.y};
                hasMouse = true;
                if (event.button.button == SDL_BUTTON_LEFT) {
                    const glm::vec2 units = unitsAt(mouseWindow);
                    switch (options.tool) {
                        case LeftTool::Point:
                            if (options.markers) {
                                if (markers.size() >= kMaxMarkers) markers.erase(markers.begin());
                                markers.push_back(glm::ivec2(glm::round(units)));
                            }
                            break;
                        case LeftTool::Cell:
                            if (options.showCellMarks) {
                                toggleCellMark(cellMarks, glm::ivec2(glm::floor(units)));
                            }
                            break;
                        case LeftTool::Rect:
                            if (options.showShapes) {
                                drawingRect = true;
                                rectStart = toGrid(units);
                                rectCurrent = rectStart;
                            }
                            break;
                        case LeftTool::Select:
                            if (options.showShapes) {
                                if (const auto hit = scene.hitTest(units)) {
                                    selection.select(*hit);
                                    movingId = hit;
                                    moveStartUnits = units;
                                    moveApplied = glm::vec2(0.0f);
                                } else {
                                    selection.deselect();
                                }
                            }
                            break;
                        case LeftTool::Pan:
                            dragging = true;
                            dragLastWindow = mouseWindow;
                            break;
                    }
                } else if (event.button.button == SDL_BUTTON_RIGHT) {
                    markers.clear();
                    cellMarks.clear();
                    removeShapes();
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.windowID == renderWindowId &&
                       event.button.button == SDL_BUTTON_LEFT) {
                dragging = false;
                movingId.reset();
                if (drawingRect) {
                    drawingRect = false;
                    const glm::vec2 lo = glm::min(rectStart, rectCurrent);
                    const glm::vec2 hi = glm::max(rectStart, rectCurrent);
                    if (lo.x != hi.x && lo.y != hi.y && shapeCount() < kMaxRects) {
                        const obj::ObjectId id = scene.add(std::make_unique<obj::RectObject>(lo, hi - lo));
                        selection.select(id);  // 新矩形自动选中，面板显示其信息
                    }
                }
            }
        });
        if (!draw) continue;

        // 玩家移动：按住移动键时按时间步进，遇到其他对象时停在接触处；移动了才继续请求下一帧
        const std::uint32_t nowTicks = SDL_GetTicks();
        const float dt = std::min(static_cast<float>(nowTicks - lastMoveTicks) / 1000.0f, 0.05f);
        lastMoveTicks = nowTicks;
        const glm::vec2 direction(static_cast<float>(keyRight) - static_cast<float>(keyLeft),
                                  static_cast<float>(keyUp) - static_cast<float>(keyDown));
        if (glm::length(direction) > 0.0f) {
            const auto *player = dynamic_cast<const obj::PlayerObject *>(scene.find(playerId));
            const glm::vec2 step = glm::normalize(direction) * player->speed * dt;
            if (glm::length(scene.moveWithCollision(playerId, step)) > 0.0f) redraw.request();
        }
        // 重力：有对象在下落时继续请求下一帧；全部静止后不再绘制
        if (scene.step(dt)) redraw.request();

        const int width = window.framebufferWidth();
        const int height = window.framebufferHeight();
        if (width <= 0 || height <= 0) {  // 最小化时跳过绘制，恢复时的尺寸事件会再次请求绘制
            redraw.frameDone();
            continue;
        }

        // 面板中的光标读数
        const glm::vec2 cursorUnits = hasMouse ? unitsAt(mouseWindow) : glm::vec2(0.0f);
        cursorGrid = cursorUnits;
        cursorCell = glm::ivec2(glm::floor(cursorUnits));

        // 把场景转换为渲染器的数据（网格坐标）
        render::GridScene gridScene;
        if (options.markers) {
            for (const glm::ivec2 &node : markers) gridScene.markers.push_back(glm::vec2(node));
        }
        if (options.showCellMarks) gridScene.cellMarks = cellMarks;
        for (const obj::ObjectId id : scene.ids()) {
            const bool player = isPlayer(id);
            if (!options.showShapes && !player) continue;  // 玩家始终显示
            const obj::Object *object = scene.find(id);
            const obj::Bounds bounds = object->bounds();
            if (selection.primary() == id) gridScene.selected = static_cast<int>(gridScene.rects.size());
            gridScene.rects.push_back({bounds.min, bounds.max, object->groupId(),
                                       player ? render::RectRole::Player : render::RectRole::Box});
        }
        if (options.showShapes && drawingRect) {
            const glm::vec2 lo = glm::min(rectStart, rectCurrent);
            const glm::vec2 hi = glm::max(rectStart, rectCurrent);
            if (lo.x != hi.x && lo.y != hi.y) gridScene.preview = render::RectPrimitive{lo, hi, -1, render::RectRole::Box};
        }
        if (options.showCollisionBoxes) {
            for (const obj::ObjectId id : scene.ids()) {
                const obj::Object *object = scene.find(id);
                if (!object->solid) continue;
                const obj::Bounds box = object->collisionBox();
                gridScene.collisionBoxes.emplace_back(box.min.x, box.min.y, box.max.x, box.max.y);
            }
        }
        if (hasMouse && options.highlight) gridScene.cursor = cursorUnits;

        const render::GridView view{glm::vec2(width, height), pan, zoom};
        renderer.draw(view, gridScene);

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
