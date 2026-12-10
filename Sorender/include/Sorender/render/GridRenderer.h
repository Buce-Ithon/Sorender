#ifndef RENDER_GRID_RENDERER_H
#define RENDER_GRID_RENDERER_H

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "core/Shader.h"
#include "glm/glm.hpp"
#include "render/FullscreenQuad.h"

namespace Sorender::render {

// 矩形的种类：普通矩形，或玩家（颜色不同）
enum class RectRole { Box, Player };

// 矩形（网格坐标，单位为格）。min 为左下角，max 为右上角。
// group 为合并组号（-1 表示没有合并）：同组矩形之间的公共边界不绘制，组的外边框保留
struct RectPrimitive {
    glm::vec2 min{0.0f};
    glm::vec2 max{0.0f};
    int group = -1;
    RectRole role = RectRole::Box;
};

// 一帧要绘制的场景。全部使用网格坐标（单位为格），缩放与平移由渲染器换算。
// 超过渲染器上限的数量会被截断
struct GridScene {
    std::vector<glm::vec2> markers;         // 点标记（网格交点）
    std::vector<glm::ivec2> cellMarks;      // 网格标记（格子的整数索引）
    std::vector<RectPrimitive> rects;       // 矩形
    int selected = -1;                      // 选中的矩形在 rects 中的索引，-1 表示没有
    std::optional<RectPrimitive> preview;   // 正在绘制的矩形（预览）
    std::vector<glm::vec4> collisionBoxes;  // 碰撞箱：xy 为左下角，zw 为右上角
    std::optional<glm::vec2> cursor;        // 光标所在的网格坐标，有值时高亮光标所在的格子
};

// 视图：窗口的像素尺寸、平移量（像素，y 向上，原点在窗口中心）与缩放倍数
struct GridView {
    glm::vec2 resolution{1.0f};
    glm::vec2 pan{0.0f};
    float zoom = 1.0f;
};

// 外观参数（单位：格的宽高为像素，未缩放）。提供 inspect()，
// 可以用 SorenderParams 的 inspectInto 直接注册为参数
struct GridStyle {
    float cellWidth = 60.0f;
    float cellHeight = 60.0f;
    float lineWidth = 1.0f;
    glm::vec4 background{0.10f, 0.11f, 0.13f, 1.0f};
    glm::vec4 line{0.30f, 0.32f, 0.36f, 1.0f};
    glm::vec4 axis{0.55f, 0.80f, 1.00f, 1.0f};         // 坐标轴（淡蓝色）
    glm::vec4 cellHighlight{0.25f, 0.55f, 0.90f, 0.25f};
    glm::vec4 marker{0.95f, 0.85f, 0.25f, 1.0f};
    glm::vec4 cellMark{0.55f, 0.55f, 0.55f, 0.45f};
    glm::vec4 rectFill{0.20f, 0.50f, 0.95f, 0.35f};
    glm::vec4 rectLine{0.35f, 0.65f, 1.00f, 1.0f};
    glm::vec4 rectSelect{1.00f, 1.00f, 1.00f, 1.0f};
    glm::vec4 playerFill{0.20f, 0.90f, 0.35f, 0.75f};
    glm::vec4 playerLine{0.45f, 1.00f, 0.55f, 1.0f};
    glm::vec4 collisionColor{1.00f, 0.35f, 0.25f, 0.9f};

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
        in.field("rectFill", rectFill, {.isColor = true});
        in.field("rectLine", rectLine, {.isColor = true});
        in.field("rectSelect", rectSelect, {.isColor = true});
        in.field("playerFill", playerFill, {.isColor = true});
        in.field("playerLine", playerLine, {.isColor = true});
        in.field("collisionColor", collisionColor, {.isColor = true});
    }
};

// 背景网格渲染器：用一个全屏的片段着色器绘制网格、坐标轴、标记、矩形与碰撞箱。
// 不需要顶点数据，也不需要调用方编写着色器。需要有效的 OpenGL 上下文
class GridRenderer {
public:
    static constexpr std::size_t kMaxMarkers = 64;
    static constexpr std::size_t kMaxCellMarks = 128;
    static constexpr std::size_t kMaxRects = 64;
    static constexpr std::size_t kMaxCollisionBoxes = 64;

    // 编译着色器。失败时返回 false，错误信息写入 error（如果不为空）
    [[nodiscard]] bool initialize(std::string *error = nullptr);
    [[nodiscard]] bool initialized() const noexcept { return shader_.has_value(); }

    [[nodiscard]] GridStyle &style() noexcept { return style_; }
    [[nodiscard]] const GridStyle &style() const noexcept { return style_; }

    // 绘制整个窗口（覆盖全部像素，不需要先清屏）
    void draw(const GridView &view, const GridScene &scene) const;

private:
    GridStyle style_;
    std::optional<Shader> shader_;
    FullscreenQuad quad_;
};

}  // namespace Sorender::render

#endif  // RENDER_GRID_RENDERER_H
