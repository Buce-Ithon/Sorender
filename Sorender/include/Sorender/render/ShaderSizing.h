#ifndef RENDER_SHADER_SIZING_H
#define RENDER_SHADER_SIZING_H

#include <string_view>

#include "glm/glm.hpp"
#include "core/Shader.h"

namespace Sorender::render {

// 内容（纹理、图案）相对于画布的适配方式
enum class ShaderFit {
    None,     // 内容按参考盒（worldWidth/worldHeight，未设置时为画布）等比适配，不铺满画布
    Contain,  // 等比放入画布，四周可能留空
    Cover,    // 等比铺满画布，超出部分裁剪
};

// 内容在窗口中的摆放参数，数值与 paper-shaders 的约定一致
struct ShaderSizing {
    ShaderFit fit = ShaderFit::Contain;
    float scale = 1.0f;          // 缩放倍数，大于 0；大于 1 时放大内容
    float rotation = 0.0f;       // 旋转角度（度），逆时针为正
    float originX = 0.5f;       // 对齐点，0 为左，1 为右（内容盒相对画布的位置）
    float originY = 0.5f;       // 对齐点，0 为下，1 为上
    float offsetX = 0.0f;       // 偏移，-1 到 1，1 表示移动半个内容盒
    float offsetY = 0.0f;
    float worldWidth = 0.0f;    // 参考盒宽度（像素），0 表示使用画布宽度
    float worldHeight = 0.0f;   // 参考盒高度（像素），0 表示使用画布高度

    // 返回从窗口归一化坐标 [0,1]^2（原点在左下）到内容纹理坐标的仿射变换，
    // 列主序 mat3，作用于 vec3(uv, 1)。内容之外的区域会映射到 [0,1] 之外，
    // 由着色器自行处理（裁剪、边框或留空）。
    [[nodiscard]] glm::mat3 uvMatrix(int canvasWidth, int canvasHeight,
                                     float contentAspect) const;

    // 把变换写入 mat3 uniform
    void apply(const Shader &shader, std::string_view uniformName, int canvasWidth,
               int canvasHeight, float contentAspect) const;
};

}  // namespace Sorender::render

#endif  // RENDER_SHADER_SIZING_H
