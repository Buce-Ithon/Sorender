#ifndef SORENDER_OBJECT_PLAYER_OBJECT_H
#define SORENDER_OBJECT_PLAYER_OBJECT_H

#include <string_view>

#include "SorenderObject/RectObject.h"

namespace SorenderObject {

// 玩家：矩形，由输入控制移动（移动时与其他对象碰撞，见 Scene::moveWithCollision）
class PlayerObject final : public RectObject {
public:
    static constexpr std::string_view kType = "player";

    PlayerObject() = default;
    PlayerObject(glm::vec2 position, glm::vec2 size, float speed = 4.0f)
        : RectObject(position, size), speed(speed) {}

    float speed = 4.0f;  // 每秒移动的格数

    [[nodiscard]] std::string_view type() const noexcept override { return kType; }

    void bindParameters(Sorender::params::ParameterSet &set, const std::string &prefix) override {
        Sorender::params::inspectInto(set, prefix, *this);
    }
    void writeFields(ObjectWriter &out) override { inspect(out); }
    void readFields(ObjectReader &in) override { inspect(in); }

    template <typename I>
    void inspect(I &in) {
        RectObject::inspect(in);
        in.field("speed", speed, {.min = 0.5f, .max = 20.0f, .step = 0.1f});
    }
};

}  // namespace SorenderObject

#endif  // SORENDER_OBJECT_PLAYER_OBJECT_H
