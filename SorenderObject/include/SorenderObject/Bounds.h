#ifndef SORENDER_OBJECT_BOUNDS_H
#define SORENDER_OBJECT_BOUNDS_H

#include "glm/glm.hpp"

namespace SorenderObject {

// 轴对齐包围盒：碰撞箱与命中测试的基础。min 为左下角，max 为右上角（单位由调用方决定）
struct Bounds {
    glm::vec2 min{0.0f};
    glm::vec2 max{0.0f};

    [[nodiscard]] glm::vec2 size() const noexcept { return max - min; }

    // 点在包围盒内（边界上也算）
    [[nodiscard]] bool contains(glm::vec2 point) const noexcept {
        return glm::all(glm::greaterThanEqual(point, min)) && glm::all(glm::lessThanEqual(point, max));
    }

    // 两个包围盒相交（只是接触边界也算相交）
    [[nodiscard]] bool overlaps(const Bounds &other) const noexcept {
        return glm::all(glm::lessThanEqual(min, other.max)) && glm::all(glm::lessThanEqual(other.min, max));
    }

    // 包含两者的最小包围盒
    [[nodiscard]] Bounds united(const Bounds &other) const noexcept {
        return {glm::min(min, other.min), glm::max(max, other.max)};
    }
};

}  // namespace SorenderObject

#endif  // SORENDER_OBJECT_BOUNDS_H
