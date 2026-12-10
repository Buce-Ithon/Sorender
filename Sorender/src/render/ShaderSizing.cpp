#include "render/ShaderSizing.h"

#include <cmath>
#include <stdexcept>

namespace Sorender::render {
namespace {

// 在 size 内等比放入宽高比为 aspect 的内容
glm::vec2 containIn(float aspect, glm::vec2 size) {
    return size.x / size.y > aspect ? glm::vec2(aspect * size.y, size.y)
                                    : glm::vec2(size.x, size.x / aspect);
}

// 等比铺满 size
glm::vec2 coverIn(float aspect, glm::vec2 size) {
    return size.x / size.y > aspect ? glm::vec2(size.x, size.x / aspect)
                                    : glm::vec2(aspect * size.y, size.y);
}

}  // namespace

// 推导（像素坐标，原点在左下）：
//   box     内容盒尺寸，由 fit 决定
//   center  内容盒中心 = 对齐位置 + box/2 + 偏移
//   content = R(-θ) (p - center) / (scale * box) + 0.5
// 其中 R(-θ) 为反向旋转。展开后得到对归一化窗口坐标 n 的仿射变换 uv = M n + t。
glm::mat3 ShaderSizing::uvMatrix(int canvasWidth, int canvasHeight,
                                 float contentAspect) const {
    if (canvasWidth <= 0 || canvasHeight <= 0) {
        throw std::invalid_argument("ShaderSizing: 画布尺寸必须大于 0");
    }
    if (!(contentAspect > 0.0f)) {
        throw std::invalid_argument("ShaderSizing: 内容宽高比必须大于 0");
    }
    if (!(scale > 0.0f)) {
        throw std::invalid_argument("ShaderSizing: scale 必须大于 0");
    }
    if (worldWidth < 0.0f || worldHeight < 0.0f) {
        throw std::invalid_argument("ShaderSizing: worldWidth/worldHeight 不能为负");
    }

    const glm::vec2 canvas(static_cast<float>(canvasWidth), static_cast<float>(canvasHeight));
    const glm::vec2 reference(worldWidth > 0.0f ? worldWidth : canvas.x,
                              worldHeight > 0.0f ? worldHeight : canvas.y);

    glm::vec2 box;
    switch (fit) {
        case ShaderFit::None: box = containIn(contentAspect, reference); break;
        case ShaderFit::Contain: box = containIn(contentAspect, canvas); break;
        case ShaderFit::Cover: box = coverIn(contentAspect, canvas); break;
    }

    const glm::vec2 origin(originX, originY);
    const glm::vec2 boxMin = origin * (canvas - box);
    const glm::vec2 offsetPixels = glm::vec2(offsetX, offsetY) * box * 0.5f;
    const glm::vec2 center = boxMin + box * 0.5f + offsetPixels;

    // 反向旋转（列主序）：R(-θ) = [[c, s], [-s, c]]
    const float radians = glm::radians(rotation);
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    const glm::mat2 undoRotation(glm::vec2(c, -s), glm::vec2(s, c));

    // 除以缩放与内容盒尺寸，得到以内容盒为单位的坐标
    const glm::mat2 unitScale(glm::vec2(1.0f / (scale * box.x), 0.0f),
                              glm::vec2(0.0f, 1.0f / (scale * box.y)));

    // 归一化窗口坐标 -> 像素
    const glm::mat2 toPixels(glm::vec2(canvas.x, 0.0f), glm::vec2(0.0f, canvas.y));

    const glm::mat2 linear = unitScale * undoRotation * toPixels;
    const glm::vec2 translation = glm::vec2(0.5f) - unitScale * undoRotation * center;

    return glm::mat3(glm::vec3(linear[0], 0.0f), glm::vec3(linear[1], 0.0f),
                     glm::vec3(translation, 1.0f));
}

void ShaderSizing::apply(const Shader &shader, std::string_view uniformName,
                         int canvasWidth, int canvasHeight,
                         float contentAspect) const {
    shader.setMat3(uniformName, uvMatrix(canvasWidth, canvasHeight, contentAspect));
}

}  // namespace Sorender::render
