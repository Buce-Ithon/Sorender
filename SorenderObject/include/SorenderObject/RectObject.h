#ifndef SORENDER_OBJECT_RECT_OBJECT_H
#define SORENDER_OBJECT_RECT_OBJECT_H

#include <string_view>

#include "SorenderObject/Object.h"
#include "SorenderParams/Inspect.h"

namespace SorenderObject {

// 矩形：由左下角 position 与宽高 size 描述（单位由调用方决定，例如网格的格）
class RectObject : public Object {
public:
    static constexpr std::string_view kType = "rect";

    RectObject() = default;
    RectObject(glm::vec2 position, glm::vec2 size) : position(position), size(size) {}

    glm::vec2 position{0.0f};  // 左下角
    glm::vec2 size{1.0f};      // 宽度（x）与高度（y）

    [[nodiscard]] std::string_view type() const noexcept override { return kType; }
    [[nodiscard]] Bounds bounds() const override { return {position, position + size}; }
    void translate(glm::vec2 delta) override { position += delta; }

    void bindParameters(Sorender::params::ParameterSet &set, const std::string &prefix) override {
        Sorender::params::inspectInto(set, prefix, *this);
    }
    void writeFields(ObjectWriter &out) override { inspect(out); }
    void readFields(ObjectReader &in) override { inspect(in); }

    template <typename I>
    void inspect(I &in) {
        Object::inspectBase(in);
        in.field("x", position.x, {.min = -1000.0f, .max = 1000.0f, .step = 0.01f});
        in.field("y", position.y, {.min = -1000.0f, .max = 1000.0f, .step = 0.01f});
        in.field("width", size.x, {.min = 0.01f, .max = 1000.0f, .step = 0.01f});
        in.field("height", size.y, {.min = 0.01f, .max = 1000.0f, .step = 0.01f});
    }
};

}  // namespace SorenderObject

#endif  // SORENDER_OBJECT_RECT_OBJECT_H
