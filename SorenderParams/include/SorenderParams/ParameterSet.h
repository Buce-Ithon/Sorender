#ifndef SORENDER_PARAMS_PARAMETER_SET_H
#define SORENDER_PARAMS_PARAMETER_SET_H

#include <cstddef>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "glm/glm.hpp"

namespace Sorender::params {

enum class ParamType { Float, Int, Bool, Vec2, Vec3, Vec4 };

using ParamValue = std::variant<float, int, bool, glm::vec2, glm::vec3, glm::vec4>;

// 参数的元数据。min/max 作用于每个分量，step 仅供界面使用（拖动步长），不影响取值
struct ParamOptions {
    std::string description;
    float min = -std::numeric_limits<float>::infinity();
    float max = std::numeric_limits<float>::infinity();
    float step = 0.0f;
    bool isColor = false;
};

struct ParamInfo {
    std::string name;
    std::string description;
    ParamType type = ParamType::Float;
    float min = 0.0f;
    float max = 0.0f;
    float step = 0.0f;
    bool isColor = false;
    bool bound = false;  // 是否由外部访问器（外部变量或函数）提供数据
};

// C++ 类型到参数类型的映射
template <typename T>
struct ParamTraits;

template <>
struct ParamTraits<float> {
    static constexpr ParamType type = ParamType::Float;
};
template <>
struct ParamTraits<int> {
    static constexpr ParamType type = ParamType::Int;
};
template <>
struct ParamTraits<bool> {
    static constexpr ParamType type = ParamType::Bool;
};
template <>
struct ParamTraits<glm::vec2> {
    static constexpr ParamType type = ParamType::Vec2;
};
template <>
struct ParamTraits<glm::vec3> {
    static constexpr ParamType type = ParamType::Vec3;
};
template <>
struct ParamTraits<glm::vec4> {
    static constexpr ParamType type = ParamType::Vec4;
};

// 参数集合：参数的唯一数据源，负责类型与范围检查、变化通知与只读监控。
//
// 所有权约定：
//   - add：参数集合拥有值；
//   - bind / bindAccessor：参数集合不拥有数据，读写通过外部变量或函数完成。
//     外部变量必须比参数集合活得更久，对象销毁前应调用 removePrefix 移除它的参数；
//   - 参数集合禁止复制（复制会产生两个共享同一外部引用的集合）。
class ParameterSet {
public:
    using Listener = std::function<void(std::string_view name, const ParamValue &value)>;
    using Snapshot = std::map<std::string, ParamValue>;

    ParameterSet() = default;
    ParameterSet(const ParameterSet &) = delete;
    ParameterSet &operator=(const ParameterSet &) = delete;
    ParameterSet(ParameterSet &&) noexcept = default;
    ParameterSet &operator=(ParameterSet &&) noexcept = default;
    ~ParameterSet() = default;

    // 添加由参数集合持有的参数，名称必须唯一，且不能包含空白字符
    template <typename T>
    void add(std::string_view name, T initial, ParamOptions options = {}) {
        static_assert(is_param_type<T>, "ParameterSet: 不支持的参数类型");
        addEntry(name, ParamTraits<T>::type, ParamValue(initial), std::move(options),
                 nullptr, nullptr);
    }

    // 绑定到外部变量：读写直接作用于 external
    template <typename T>
    void bind(std::string_view name, T &external, ParamOptions options = {}) {
        static_assert(is_param_type<T>, "ParameterSet: 不支持的参数类型");
        addEntry(
            name, ParamTraits<T>::type, ParamValue(external), std::move(options),
            [&external]() -> ParamValue { return ParamValue(external); },
            [&external](const ParamValue &value) { external = std::get<T>(value); });
    }

    // 通过访问器绑定：数据由函数提供，例如计算得到的值或某个对象的状态
    template <typename T>
    void bindAccessor(std::string_view name, std::function<T()> getter,
                      std::function<void(T)> setter, ParamOptions options = {}) {
        static_assert(is_param_type<T>, "ParameterSet: 不支持的参数类型");
        addEntry(
            name, ParamTraits<T>::type, ParamValue(getter()), std::move(options),
            [getter]() -> ParamValue { return ParamValue(getter()); },
            [setter](const ParamValue &value) { setter(std::get<T>(value)); });
    }

    // 读取参数，类型不匹配时抛出 std::invalid_argument
    template <typename T>
    [[nodiscard]] T get(std::string_view name) const {
        const ParamValue current = value(name);
        if (const auto *typed = std::get_if<T>(&current)) return *typed;
        throw std::invalid_argument("参数 '" + std::string(name) + "' 的类型与请求的类型不一致");
    }

    // 写入参数：检查类型，按范围裁剪，值改变时通知监听者
    template <typename T>
    void set(std::string_view name, const T &newValue) {
        setValue(name, ParamValue(newValue));
    }

    [[nodiscard]] ParamValue value(std::string_view name) const;
    void setValue(std::string_view name, ParamValue newValue);

    // 恢复到添加或绑定时的默认值
    void reset(std::string_view name);
    void resetAll();

    [[nodiscard]] bool has(std::string_view name) const;
    [[nodiscard]] const ParamInfo &info(std::string_view name) const;
    [[nodiscard]] std::vector<ParamInfo> infos() const;

    // 移除名称以 prefix 开头的参数和监控，用于外部对象销毁前解除绑定
    void removePrefix(std::string_view prefix);

    // 当前所有参数的值（包括绑定参数），按名称排序
    [[nodiscard]] Snapshot snapshot() const;

    // 把快照中的值写入参数集合。未知的参数或类型不一致的值被跳过，返回被跳过的名称
    std::vector<std::string> apply(const Snapshot &values);

    // 参数值改变时调用（同一次写入值未变时不通知）
    void addListener(Listener listener);

    // 只读监控：每次 sample() 时调用 sampler 并记录历史，历史最多保留 historySize 个样本
    void watch(std::string_view name, std::string description,
               std::function<float()> sampler, std::size_t historySize = 240);
    void sample();
    [[nodiscard]] float monitorValue(std::string_view name) const;
    [[nodiscard]] const std::deque<float> &history(std::string_view name) const;
    [[nodiscard]] std::vector<std::string> monitorNames() const;

private:
    template <typename T>
    static constexpr bool is_param_type =
        std::is_same_v<T, float> || std::is_same_v<T, int> || std::is_same_v<T, bool> ||
        std::is_same_v<T, glm::vec2> || std::is_same_v<T, glm::vec3> ||
        std::is_same_v<T, glm::vec4>;

    struct Entry {
        ParamInfo info;
        ParamValue value;  // 非绑定参数的当前值
        ParamValue defaultValue;
        std::function<ParamValue()> getter;  // 绑定参数
        std::function<void(const ParamValue &)> setter;
    };

    struct Monitor {
        std::string name;
        std::string description;
        std::function<float()> sampler;
        std::size_t capacity = 0;
        std::deque<float> history;
    };

    void addEntry(std::string_view name, ParamType type, ParamValue initial,
                  ParamOptions options, std::function<ParamValue()> getter,
                  std::function<void(const ParamValue &)> setter);
    void rebuildIndex();
    Entry &entryFor(std::string_view name);
    const Entry &entryFor(std::string_view name) const;
    const Monitor &monitorFor(std::string_view name) const;

    std::vector<Entry> entries_;
    std::unordered_map<std::string, std::size_t> entryIndex_;
    std::vector<Monitor> monitors_;
    std::vector<Listener> listeners_;
};

}  // namespace Sorender::params

#endif  // SORENDER_PARAMS_PARAMETER_SET_H
