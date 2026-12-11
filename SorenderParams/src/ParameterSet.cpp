#include "SorenderParams/ParameterSet.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace Sorender::params {
namespace {

template <typename... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};
template <typename... Ts>
Overloaded(Ts...) -> Overloaded<Ts...>;

// variant 的下标与 ParamType 的顺序一致
ParamType typeOf(const ParamValue &value) { return static_cast<ParamType>(value.index()); }

const char *typeName(ParamType type) {
    switch (type) {
        case ParamType::Float: return "float";
        case ParamType::Int: return "int";
        case ParamType::Bool: return "bool";
        case ParamType::Vec2: return "vec2";
        case ParamType::Vec3: return "vec3";
        case ParamType::Vec4: return "vec4";
    }
    return "unknown";
}

// 名称不能为空，也不能包含空白字符（预设文本以空白分隔字段）
bool isValidName(std::string_view name) {
    return !name.empty() &&
           std::none_of(name.begin(), name.end(),
                        [](char c) { return std::isspace(static_cast<unsigned char>(c)); });
}

// 按参数的范围裁剪。整数使用向内取整的边界，避免超出范围
ParamValue clampValue(ParamValue value, const ParamInfo &info) {
    return std::visit(
        Overloaded{
            [&](float x) -> ParamValue { return std::clamp(x, info.min, info.max); },
            [&](int x) -> ParamValue {
                if (static_cast<double>(x) < info.min) {
                    return static_cast<int>(std::ceil(info.min));
                }
                if (static_cast<double>(x) > info.max) {
                    return static_cast<int>(std::floor(info.max));
                }
                return x;
            },
            [](bool x) -> ParamValue { return x; },
            [&](glm::vec2 v) -> ParamValue { return glm::clamp(v, info.min, info.max); },
            [&](glm::vec3 v) -> ParamValue { return glm::clamp(v, info.min, info.max); },
            [&](glm::vec4 v) -> ParamValue { return glm::clamp(v, info.min, info.max); },
        },
        value);
}

}  // namespace

void ParameterSet::addEntry(std::string_view name, ParamType type, ParamValue initial,
                            ParamOptions options, std::function<ParamValue()> getter,
                            std::function<void(const ParamValue &)> setter) {
    if (!isValidName(name)) {
        throw std::invalid_argument("ParameterSet: 参数名不能为空，也不能包含空白字符");
    }
    const std::string key(name);
    if (entryIndex_.contains(key)) {
        throw std::invalid_argument("ParameterSet: 参数 '" + key + "' 已存在");
    }

    Entry entry;
    entry.info.name = key;
    entry.info.description = std::move(options.description);
    entry.info.type = type;
    entry.info.min = options.min;
    entry.info.max = options.max;
    entry.info.step = options.step;
    entry.info.isColor = options.isColor;
    entry.info.bound = static_cast<bool>(getter);
    // 绑定参数的初始值取自外部数据的当前值，之后以外部数据为准
    entry.value = initial;
    entry.defaultValue = initial;
    entry.getter = std::move(getter);
    entry.setter = std::move(setter);

    entryIndex_.emplace(key, entries_.size());
    entries_.push_back(std::move(entry));
}

void ParameterSet::rebuildIndex() {
    entryIndex_.clear();
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        entryIndex_.emplace(entries_[i].info.name, i);
    }
}

ParameterSet::Entry &ParameterSet::entryFor(std::string_view name) {
    const auto it = entryIndex_.find(std::string(name));
    if (it == entryIndex_.end()) {
        throw std::invalid_argument("ParameterSet: 未找到参数 '" + std::string(name) + "'");
    }
    return entries_[it->second];
}

const ParameterSet::Entry &ParameterSet::entryFor(std::string_view name) const {
    const auto it = entryIndex_.find(std::string(name));
    if (it == entryIndex_.end()) {
        throw std::invalid_argument("ParameterSet: 未找到参数 '" + std::string(name) + "'");
    }
    return entries_[it->second];
}

ParamValue ParameterSet::value(std::string_view name) const {
    const Entry &entry = entryFor(name);
    return entry.getter ? entry.getter() : entry.value;
}

void ParameterSet::setValue(std::string_view name, ParamValue newValue) {
    Entry &entry = entryFor(name);
    if (typeOf(newValue) != entry.info.type) {
        throw std::invalid_argument("参数 '" + entry.info.name + "' 的类型为 " +
                                    typeName(entry.info.type) + "，不能写入 " +
                                    typeName(typeOf(newValue)));
    }

    newValue = clampValue(std::move(newValue), entry.info);
    const ParamValue previous = entry.getter ? entry.getter() : entry.value;
    if (previous == newValue) return;

    if (entry.setter) {
        entry.setter(newValue);
    } else {
        entry.value = newValue;
    }

    // 监听者可能修改参数集合，因此先复制名字，并在副本上遍历
    const std::string changed = entry.info.name;
    const auto listeners = listeners_;
    for (const Listener &listener : listeners) {
        listener(changed, newValue);
    }
}

void ParameterSet::reset(std::string_view name) {
    const ParamValue defaultValue = entryFor(name).defaultValue;
    setValue(name, defaultValue);
}

void ParameterSet::resetAll() {
    for (const Entry &entry : entries_) {
        const std::string name = entry.info.name;
        reset(name);
    }
}

bool ParameterSet::has(std::string_view name) const {
    return entryIndex_.contains(std::string(name));
}

const ParamInfo &ParameterSet::info(std::string_view name) const {
    return entryFor(name).info;
}

std::vector<ParamInfo> ParameterSet::infos() const {
    std::vector<ParamInfo> result;
    result.reserve(entries_.size());
    for (const Entry &entry : entries_) result.push_back(entry.info);
    return result;
}

void ParameterSet::removePrefix(std::string_view prefix) {
    const auto startsWithPrefix = [&](const std::string &name) {
        return name.compare(0, prefix.size(), prefix) == 0;
    };
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const Entry &entry) {
                                      return startsWithPrefix(entry.info.name);
                                  }),
                   entries_.end());
    monitors_.erase(std::remove_if(monitors_.begin(), monitors_.end(),
                                   [&](const Monitor &monitor) {
                                       return startsWithPrefix(monitor.name);
                                   }),
                    monitors_.end());
    rebuildIndex();
}

ParameterSet::Snapshot ParameterSet::snapshot() const {
    Snapshot result;
    for (const Entry &entry : entries_) {
        result.emplace(entry.info.name, entry.getter ? entry.getter() : entry.value);
    }
    return result;
}

std::vector<std::string> ParameterSet::apply(const Snapshot &values) {
    std::vector<std::string> skipped;
    for (const auto &[name, value] : values) {
        if (!has(name) || info(name).type != typeOf(value)) {
            skipped.push_back(name);
            continue;
        }
        setValue(name, value);
    }
    return skipped;
}

void ParameterSet::addListener(Listener listener) {
    listeners_.push_back(std::move(listener));
}

void ParameterSet::watch(std::string_view name, std::string description,
                         std::function<float()> sampler, std::size_t historySize) {
    if (!isValidName(name) || !sampler) {
        throw std::invalid_argument("ParameterSet: 监控需要有效的名称与采样函数");
    }
    if (historySize == 0) {
        throw std::invalid_argument("ParameterSet: 历史长度必须大于 0");
    }
    for (const Monitor &monitor : monitors_) {
        if (monitor.name == name) {
            throw std::invalid_argument("ParameterSet: 监控 '" + std::string(name) + "' 已存在");
        }
    }

    Monitor monitor;
    monitor.name = std::string(name);
    monitor.description = std::move(description);
    monitor.sampler = std::move(sampler);
    monitor.capacity = historySize;
    monitors_.push_back(std::move(monitor));
}

void ParameterSet::sample() {
    for (Monitor &monitor : monitors_) {
        monitor.history.push_back(monitor.sampler());
        while (monitor.history.size() > monitor.capacity) monitor.history.pop_front();
    }
}

const ParameterSet::Monitor &ParameterSet::monitorFor(std::string_view name) const {
    for (const Monitor &monitor : monitors_) {
        if (monitor.name == name) return monitor;
    }
    throw std::invalid_argument("ParameterSet: 未找到监控 '" + std::string(name) + "'");
}

float ParameterSet::monitorValue(std::string_view name) const {
    const Monitor &monitor = monitorFor(name);
    return monitor.history.empty() ? 0.0f : monitor.history.back();
}

const std::deque<float> &ParameterSet::history(std::string_view name) const {
    return monitorFor(name).history;
}

std::vector<std::string> ParameterSet::monitorNames() const {
    std::vector<std::string> names;
    names.reserve(monitors_.size());
    for (const Monitor &monitor : monitors_) names.push_back(monitor.name);
    return names;
}

}  // namespace Sorender::params
