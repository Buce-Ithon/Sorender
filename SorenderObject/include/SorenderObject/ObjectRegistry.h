#ifndef SORENDER_OBJECT_OBJECT_REGISTRY_H
#define SORENDER_OBJECT_OBJECT_REGISTRY_H

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "SorenderObject/Object.h"

namespace SorenderObject {

// 类型注册表：类型名 -> 创建函数。文本加载时根据类型名创建对象
class ObjectRegistry {
public:
    using Factory = std::function<std::unique_ptr<Object>()>;

    // T 需要提供 static constexpr std::string_view kType
    template <typename T>
    void add() {
        factories_[std::string(T::kType)] = [] { return std::make_unique<T>(); };
    }

    // 未知类型返回 nullptr
    [[nodiscard]] std::unique_ptr<Object> create(std::string_view type) const {
        const auto found = factories_.find(type);
        return found == factories_.end() ? nullptr : found->second();
    }

    [[nodiscard]] std::vector<std::string> types() const {
        std::vector<std::string> names;
        for (const auto &[name, factory] : factories_) names.push_back(name);
        return names;
    }

private:
    std::map<std::string, Factory, std::less<>> factories_;
};

}  // namespace SorenderObject

#endif  // SORENDER_OBJECT_OBJECT_REGISTRY_H
