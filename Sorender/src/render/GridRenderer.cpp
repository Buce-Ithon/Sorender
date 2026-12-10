#include "render/GridRenderer.h"

#include <exception>

namespace Sorender::render {
namespace {

// 所有坐标都是相对窗口中心的像素坐标（y 向上）。uPan 是平移量，uCell 是缩放后单个网格的宽高。
// 减去平移量后得到网格坐标系中的位置 p，图形与标记的坐标都在这个坐标系中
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
uniform vec4 uCellMarkColor;
uniform vec4 uRectFill;
uniform vec4 uRectLine;
uniform vec4 uRectSelect;
uniform vec4 uPlayerFill;
uniform vec4 uPlayerLine;
uniform vec4 uCollisionColor;
uniform int uSelected;
uniform int uRectGroups[64];
uniform int uRectKinds[64];
uniform bool uHasCursor;
uniform vec2 uCursor;
uniform int uMarkerCount;
uniform vec2 uMarkers[64];
uniform int uCellMarkCount;
uniform vec2 uCellMarks[128];
uniform int uRectCount;
uniform vec4 uRects[64];
uniform int uCollisionCount;
uniform vec4 uCollisionBoxes[64];
uniform bool uHasPreview;
uniform vec4 uPreview;
out vec4 fragColor;

// 距离 d 处的线的透明度，线宽为 w 像素
float lineAlpha(float d, float w) {
    return 1.0 - smoothstep(w * 0.5, w * 0.5 + 1.0, d);
}

bool insideRect(vec2 p, vec4 r) {
    return all(greaterThanEqual(p, r.xy)) && all(lessThanEqual(p, r.zw));
}

// 矩形 i 在点 p 处的边框强度。同组矩形之间的公共边界不显示：若边外侧仍被同组矩形覆盖，则不是组的外边框
float outlineAt(vec2 p, int i, float w) {
    vec4 r = uRects[i];
    vec2 low = p - r.xy;
    vec2 high = r.zw - p;
    float edge = min(min(low.x, high.x), min(low.y, high.y));
    float alpha = lineAlpha(edge, w);
    int group = uRectGroups[i];
    if (alpha > 0.0 && group >= 0) {
        vec2 normal;
        if (edge == low.x) normal = vec2(-1.0, 0.0);
        else if (edge == high.x) normal = vec2(1.0, 0.0);
        else if (edge == low.y) normal = vec2(0.0, -1.0);
        else normal = vec2(0.0, 1.0);
        vec2 beyond = p + normal * (w + 1.0);
        for (int j = 0; j < uRectCount; ++j) {
            if (j != i && uRectGroups[j] == group && insideRect(beyond, uRects[j])) {
                return 0.0;
            }
        }
    }
    return alpha;
}

// 第 i 个矩形的填充与边框叠加到颜色上。玩家使用玩家颜色，选中的矩形使用白色粗边框
vec4 drawRect(vec4 color, vec2 p, int i, bool selected) {
    if (!insideRect(p, uRects[i])) return color;
    bool player = uRectKinds[i] == 1;
    vec4 fill = player ? uPlayerFill : uRectFill;
    vec4 line = selected ? uRectSelect : (player ? uPlayerLine : uRectLine);
    color = mix(color, fill, fill.a);
    return mix(color, line, outlineAt(p, i, selected ? 3.0 : 2.0) * line.a);
}

// 碰撞箱只画轮廓
vec4 drawCollisionBox(vec4 color, vec2 p, vec4 r) {
    if (!insideRect(p, r)) return color;
    float edge = min(min(p.x - r.x, r.z - p.x), min(p.y - r.y, r.w - p.y));
    return mix(color, uCollisionColor, lineAlpha(edge, 1.5) * uCollisionColor.a);
}

// 预览中的矩形：没有组，直接绘制
vec4 drawPreview(vec4 color, vec2 p, vec4 r) {
    if (!insideRect(p, r)) return color;
    float edge = min(min(p.x - r.x, r.z - p.x), min(p.y - r.y, r.w - p.y));
    color = mix(color, uRectFill, uRectFill.a);
    return mix(color, uRectLine, lineAlpha(edge, 2.0) * uRectLine.a);
}

void main() {
    vec2 p = gl_FragCoord.xy - uResolution * 0.5 - uPan;

    // 到最近的竖线、横线的距离
    vec2 distance = abs(p - uCell * round(p / uCell));
    float grid = max(lineAlpha(distance.x, uLineWidth), lineAlpha(distance.y, uLineWidth));
    float axis = max(lineAlpha(abs(p.x), 2.0), lineAlpha(abs(p.y), 2.0));
    vec2 cellIndex = floor(p / uCell);

    vec4 color = uBackground;
    for (int i = 0; i < uCellMarkCount; ++i) {
        if (all(equal(cellIndex, uCellMarks[i]))) {
            color = mix(color, uCellMarkColor, uCellMarkColor.a);
            break;
        }
    }
    color = mix(color, uLineColor, grid * uLineColor.a);

    for (int i = 0; i < uRectCount; ++i) {
        color = drawRect(color, p, i, i == uSelected);
    }
    for (int i = 0; i < uCollisionCount; ++i) {
        color = drawCollisionBox(color, p, uCollisionBoxes[i]);
    }
    if (uHasPreview) {
        color = drawPreview(color, p, uPreview);
    }

    if (uHasCursor && all(equal(cellIndex, floor(uCursor / uCell)))) {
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

}  // namespace

bool GridRenderer::initialize(std::string *error) {
    try {
        shader_.emplace(Shader::fromSource(FullscreenQuad::vertexSource(), kFragmentSource,
                                           "Sorender::render::GridRenderer"));
        return true;
    } catch (const std::exception &e) {
        shader_.reset();
        if (error) *error = e.what();
        return false;
    }
}

void GridRenderer::draw(const GridView &view, const GridScene &scene) const {
    if (!shader_) return;
    const Shader &s = *shader_;
    const glm::vec2 cell = glm::vec2(style_.cellWidth, style_.cellHeight) * view.zoom;

    s.useShader();
    s.setVec2("uResolution", view.resolution);
    s.setVec2("uPan", view.pan);
    s.setVec2("uCell", cell);
    s.setFloat("uLineWidth", style_.lineWidth);
    s.setVec4("uBackground", style_.background);
    s.setVec4("uLineColor", style_.line);
    s.setVec4("uAxisColor", style_.axis);
    s.setVec4("uCellHighlight", style_.cellHighlight);
    s.setVec4("uMarkerColor", style_.marker);
    s.setVec4("uCellMarkColor", style_.cellMark);
    s.setVec4("uRectFill", style_.rectFill);
    s.setVec4("uRectLine", style_.rectLine);
    s.setVec4("uRectSelect", style_.rectSelect);
    s.setVec4("uPlayerFill", style_.playerFill);
    s.setVec4("uPlayerLine", style_.playerLine);
    s.setVec4("uCollisionColor", style_.collisionColor);

    s.setBool("uHasCursor", scene.cursor.has_value());
    s.setVec2("uCursor", scene.cursor ? *scene.cursor * cell : glm::vec2(0.0f));

    std::vector<glm::vec2> markers;
    for (const glm::vec2 &marker : scene.markers) {
        if (markers.size() >= kMaxMarkers) break;
        markers.push_back(marker * cell);
    }
    s.setInt("uMarkerCount", static_cast<int>(markers.size()));
    s.setVec2Array("uMarkers", markers);

    std::vector<glm::vec2> cellMarks;
    for (const glm::ivec2 &index : scene.cellMarks) {
        if (cellMarks.size() >= kMaxCellMarks) break;
        cellMarks.push_back(glm::vec2(index));
    }
    s.setInt("uCellMarkCount", static_cast<int>(cellMarks.size()));
    s.setVec2Array("uCellMarks", cellMarks);

    std::vector<glm::vec4> rects;
    std::vector<int> groups;
    std::vector<int> kinds;
    int selected = -1;
    for (std::size_t i = 0; i < scene.rects.size() && rects.size() < kMaxRects; ++i) {
        const RectPrimitive &rect = scene.rects[i];
        if (static_cast<int>(i) == scene.selected) selected = static_cast<int>(rects.size());
        rects.emplace_back(rect.min * cell, rect.max * cell);
        groups.push_back(rect.group);
        kinds.push_back(rect.role == RectRole::Player ? 1 : 0);
    }
    s.setInt("uRectCount", static_cast<int>(rects.size()));
    s.setVec4Array("uRects", rects);
    s.setIntArray("uRectGroups", groups);
    s.setIntArray("uRectKinds", kinds);
    s.setInt("uSelected", selected);

    s.setBool("uHasPreview", scene.preview.has_value());
    glm::vec4 preview(0.0f);
    if (scene.preview) preview = glm::vec4(scene.preview->min * cell, scene.preview->max * cell);
    s.setVec4("uPreview", preview);

    std::vector<glm::vec4> collisionBoxes;
    for (const glm::vec4 &box : scene.collisionBoxes) {
        if (collisionBoxes.size() >= kMaxCollisionBoxes) break;
        collisionBoxes.emplace_back(glm::vec2(box.x, box.y) * cell, glm::vec2(box.z, box.w) * cell);
    }
    s.setInt("uCollisionCount", static_cast<int>(collisionBoxes.size()));
    s.setVec4Array("uCollisionBoxes", collisionBoxes);

    quad_.draw();
}

}  // namespace Sorender::render
