#ifndef SORENDER_OBJECT_OBJECT_H
#define SORENDER_OBJECT_OBJECT_H

#include <array>
#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <unordered_map>

#include "SorenderObject/Bounds.h"
#include "SorenderParams/Inspect.h"
#include "SorenderParams/ParameterSet.h"

// 对象库。对象只保存数据并实现自己的几何操作，不依赖 GL 与界面库。
//
// 属性使用 SorenderParams 的 inspect 约定描述：同一个 inspect 同时用于
//   - 参数绑定（bindParameters，字段名为 对象前缀.字段名）
//   - 文本序列化（writeFields / readFields，通过 ObjectWriter / ObjectReader）
// 因此新增对象类型时只需要写一个 inspect，并在其中调用 Object::inspectBase。

namespace SorenderObject {

using ObjectId = std::uint32_t;

// 字段写入器：把字段写成 " 名称=数值"。浮点数使用最短可逆的形式，布尔值写成 1 或 0
class ObjectWriter {
public:
    template <typename T>
    void field(std::string_view name, T &value, Sorender::params::ParamOptions = {}) {
        static_assert(std::is_same_v<T, float> || std::is_same_v<T, bool>, "SorenderObject: 字段类型必须是 float 或 bool");
        text_ += ' ';
        text_.append(name);
        text_ += '=';
        if constexpr (std::is_same_v<T, bool>) {
            text_ += value ? '1' : '0';
        } else {
            std::array<char, 32> buffer{};
            const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
            if (result.ec != std::errc{}) throw std::runtime_error("字段数值转换失败: " + std::string(name));
            text_.append(buffer.data(), result.ptr);
        }
    }

    [[nodiscard]] const std::string &text() const noexcept { return text_; }

private:
    std::string text_;
};

// 字段读取器：从 名称 -> 文本 的映射中读取字段，缺失或格式错误时抛出 std::runtime_error
class ObjectReader {
public:
    explicit ObjectReader(const std::unordered_map<std::string, std::string> &values) : values_(values) {}

    template <typename T>
    void field(std::string_view name, T &value, Sorender::params::ParamOptions = {}) {
        static_assert(std::is_same_v<T, float> || std::is_same_v<T, bool>, "SorenderObject: 字段类型必须是 float 或 bool");
        const auto found = values_.find(std::string(name));
        if (found == values_.end()) throw std::runtime_error("缺少字段 " + std::string(name));
        const std::string &text = found->second;
        if constexpr (std::is_same_v<T, bool>) {
            if (text != "0" && text != "1") throw std::runtime_error("字段 " + std::string(name) + " 应为 0 或 1");
            value = text == "1";
        } else {
            float parsed = 0.0f;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
                throw std::runtime_error("字段 " + std::string(name) + " 的数值无效: " + text);
            }
            value = parsed;
        }
    }

private:
    const std::unordered_map<std::string, std::string> &values_;
};

// 对象基类。具体类型实现几何操作、参数绑定与字段读写
class Object {
public:
    Object() = default;
    virtual ~Object() = default;
    Object(const Object &) = delete;
    Object &operator=(const Object &) = delete;

    // 类型名，用于注册表与文本格式（如 "rect"）
    [[nodiscard]] virtual std::string_view type() const noexcept = 0;

    // 视觉包围盒
    [[nodiscard]] virtual Bounds bounds() const = 0;

    // 点是否在对象内部。默认使用包围盒，非矩形对象可以覆盖
    [[nodiscard]] virtual bool contains(glm::vec2 point) const { return bounds().contains(point); }

    virtual void translate(glm::vec2 delta) = 0;

    // 把属性注册为参数，前缀形如 "object.3"（字段名为 "object.3.字段名"）
    virtual void bindParameters(Sorender::params::ParameterSet &set, const std::string &prefix) = 0;

    virtual void writeFields(ObjectWriter &out) = 0;
    virtual void readFields(ObjectReader &in) = 0;

    // 碰撞箱：实体对象的包围盒向四周扩展 collisionPadding（负值为收缩，不会小于零尺寸）
    [[nodiscard]] Bounds collisionBox() const {
        const Bounds visual = bounds();
        const glm::vec2 center = (visual.min + visual.max) * 0.5f;
        const glm::vec2 half = glm::max(visual.size() * 0.5f + collisionPadding, glm::vec2(0.0f));
        return {center - half, center + half};
    }

    // 基础属性：是否实体（实体才有碰撞箱，并阻挡其他实体的移动）、重力、碰撞箱边距。
    // 具体类型的 inspect 必须先调用它
    template <typename I>
    void inspectBase(I &in) {
        in.field("solid", solid);
        in.field("gravity", gravity, {.description = "重力加速度（格/秒²），正值向下", .min = -30.0f, .max = 30.0f, .step = 0.1f});
        in.field("padding", collisionPadding, {.description = "碰撞箱相对于包围盒的边距（格）", .min = -0.5f, .max = 2.0f, .step = 0.01f});
    }

    // 合并组的编号，-1 表示没有合并。组由 Scene 管理
    [[nodiscard]] int groupId() const noexcept { return group_; }

    bool solid = true;                 // 是否实体
    float gravity = 0.0f;              // 重力加速度（格/秒²），正值向下，默认为零
    float collisionPadding = 0.0f;     // 碰撞箱边距
    float fallSpeed = 0.0f;            // 下落速度（格/秒），正值向上，由 Scene::step 更新

private:
    friend class Scene;
    int group_ = -1;
};

}  // namespace SorenderObject

#endif  // SORENDER_OBJECT_OBJECT_H
