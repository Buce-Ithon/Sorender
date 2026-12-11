#ifndef SORENDER_PARAMS_INSPECT_H
#define SORENDER_PARAMS_INSPECT_H

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "SorenderParams/ParameterSet.h"

// inspect 约定：对象自己描述可以调节的字段，不需要反射。
//
//   struct Rect {
//       bool visible = true;
//       glm::vec2 position{0.0f};
//       std::optional<Collider> collider;
//
//       template <typename I>
//       void inspect(I &in) {
//           in.field("visible", visible);
//           in.field("position", position, {.step = 0.01f});
//           in.nested("transform", transform);   // 嵌套的可检视对象
//           in.optional("collider", collider);    // 可选对象，开关为参数 rect.collider
//           in.readonly("area", area);            // 只读数值，作为监控记录历史
//       }
//   };
//
//   inspectInto(params, "rect", rect);   // 注册为 rect.visible、rect.position ...
//
// 所有权约定：
//   - 被检视对象拥有自己的数据，参数集合只通过绑定访问它；
//   - 对象销毁前必须调用 params.removePrefix("rect.")；
//   - 可选对象关闭时，它的内部字段不会访问已销毁的数据（读取为默认值，写入被忽略）；
//     开关改变后，应重新调用 inspectInto 刷新参数。

namespace Sorender::params {

class ParameterBinder;

// 可检视对象：提供 template<typename I> void inspect(I &in)
template <typename T>
concept Inspectable = requires(T &value, ParameterBinder &binder) { value.inspect(binder); };

// 把对象的字段绑定到参数集合，字段名为 前缀 + 字段名
class ParameterBinder {
public:
    // alive 为可选对象的存活标记：为 false 时字段读取默认值、写入被忽略
    ParameterBinder(ParameterSet &set, std::string prefix, std::shared_ptr<bool> alive = nullptr)
        : set_(set), prefix_(std::move(prefix)), alive_(std::move(alive)) {}

    // 可调字段：绑定到 value
    template <typename T>
    void field(std::string_view name, T &value, ParamOptions options = {}) {
        if (!alive_) {
            set_.bind(qualified(name), value, std::move(options));
            return;
        }
        auto alive = alive_;
        set_.bindAccessor<T>(
            qualified(name),
            [&value, alive]() -> T { return *alive ? value : T{}; },
            [&value, alive](T newValue) {
                if (*alive) value = newValue;
            },
            std::move(options));
    }

    // 嵌套的可检视对象：字段名为 前缀 + 名称 + "." + 子字段名
    template <typename U>
        requires Inspectable<U>
    void nested(std::string_view name, U &value) {
        ParameterBinder child(set_, qualified(name) + ".", alive_);
        value.inspect(child);
    }

    // 可选对象：开关为 bool 参数 前缀 + 名称。开关打开时对象被创建（默认构造），关闭时被销毁。
    // 内部字段只在对象存在时注册；开关改变后应重新调用 inspectInto
    template <typename U>
        requires Inspectable<U>
    void optional(std::string_view name, std::optional<U> &value) {
        auto alive = std::make_shared<bool>(value.has_value());
        set_.bindAccessor<bool>(
            qualified(name), [&value] { return value.has_value(); },
            [&value, alive](bool on) {
                if (on) {
                    if (!value) value.emplace();
                } else {
                    value.reset();
                }
                *alive = on;
            },
            {.description = "启用开关"});
        if (value) {
            ParameterBinder child(set_, qualified(name) + ".", alive);
            value->inspect(child);
        }
    }

    // 只读数值：作为监控记录历史，不可修改
    void readonly(std::string_view name, const float &value) {
        auto alive = alive_;
        const float *pointer = &value;
        set_.watch(qualified(name), "", [pointer, alive] {
            return !alive || *alive ? *pointer : 0.0f;
        });
    }

private:
    std::string qualified(std::string_view name) const { return prefix_ + std::string(name); }

    ParameterSet &set_;
    std::string prefix_;
    std::shared_ptr<bool> alive_;
};

// 注册（或刷新）一个对象的参数：先移除该前缀下已有的绑定，再重新检视
template <typename U>
    requires Inspectable<U>
void inspectInto(ParameterSet &set, std::string_view prefix, U &object) {
    const std::string base = std::string(prefix) + ".";
    set.removePrefix(base);
    ParameterBinder binder(set, base);
    object.inspect(binder);
}

}  // namespace Sorender::params

#endif  // SORENDER_PARAMS_INSPECT_H
