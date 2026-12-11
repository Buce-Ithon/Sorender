#ifndef SORENDER_PARAMS_SHADER_BINDING_H
#define SORENDER_PARAMS_SHADER_BINDING_H

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "SorenderParams/ParameterSet.h"
#include "core/Shader.h"

namespace Sorender::params {

// 把参数集合中的参数映射到 Shader 的 uniform，并负责同步。
// 同步规则：
//   - 每次 sync() 只推送值相对上次推送发生变化的参数（值缓存）；
//   - 派生 uniform 在其输入参数改变时重新计算；
//   - 着色器程序对象改变（热重载）时，重新检查全部映射并推送全部参数；
//   - 映射的 uniform 应由本对象统一管理，直接调用 Shader 的 setter 写同一个 uniform
//     会被下一次 sync 覆盖。
// 参数集合必须比 ShaderBinding 活得更久。
class ShaderBinding {
public:
    enum class MappingState {
        Active,    // uniform 存在且类型一致
        Missing,   // uniform 或参数不存在（uniform 可能被优化掉，参数可能已被移除）
        Mismatch,  // uniform 存在但类型与参数不一致
    };

    // 派生 uniform 的写入函数：可以读取参数集合中的任意参数，并写入一个或多个 uniform
    using DerivedWriter = std::function<void(const Sorender::Shader &, const ParameterSet &)>;

    ShaderBinding(std::shared_ptr<Sorender::Shader> shader, ParameterSet &params);

    // 把参数 param 映射到 uniform。参数不存在，或 uniform 类型与参数类型不一致时抛出 std::invalid_argument。
    // uniform 不存在时只记录为 Missing，不抛出异常
    void map(std::string_view param, std::string_view uniform);

    // 同名映射：参数名与 uniform 名相同
    void map(std::string_view param) { map(param, param); }

    // 派生 uniform：uniform 由 inputs 中的参数计算得出。输入值改变时调用 writer。
    // inputs 中的参数必须已存在；uniform 不存在时记为 Missing
    void derive(std::string_view uniform, std::vector<std::string> inputs, DerivedWriter writer);

    // 推送变化的参数与派生 uniform，返回本次写入的 uniform 数量
    std::size_t sync();

    [[nodiscard]] std::size_t mappingCount() const noexcept { return mappings_.size(); }
    [[nodiscard]] std::size_t derivedCount() const noexcept { return derived_.size(); }
    [[nodiscard]] MappingState state(std::string_view param) const;

    // 当前无法推送的映射的说明（Missing 与 Mismatch）
    [[nodiscard]] std::vector<std::string> issues() const;

    // 只读的映射信息，用于界面显示
    struct MappingInfo {
        std::string param;
        std::string uniform;
        MappingState state;
    };
    struct DerivedInfo {
        std::string uniform;
        std::vector<std::string> inputs;
        MappingState state;
    };
    [[nodiscard]] std::vector<MappingInfo> mappingInfos() const;
    [[nodiscard]] std::vector<DerivedInfo> derivedInfos() const;

    [[nodiscard]] const std::shared_ptr<Sorender::Shader> &shader() const noexcept {
        return shader_;
    }

private:
    struct Mapping {
        std::string param;
        std::string uniform;
        MappingState state = MappingState::Missing;
        ParamValue lastPushed;
        bool pushed = false;
    };

    struct Derived {
        std::string uniform;
        std::vector<std::string> inputs;
        DerivedWriter writer;
        MappingState state = MappingState::Missing;
        std::vector<ParamValue> lastInputs;
        bool written = false;
    };

    Mapping &mappingFor(std::string_view param);
    const Mapping &mappingFor(std::string_view param) const;
    MappingState check(std::string_view param, std::string_view uniform,
                       std::string *message) const;
    MappingState checkUniform(std::string_view uniform, std::string *message) const;
    void revalidate();

    std::shared_ptr<Sorender::Shader> shader_;
    ParameterSet &params_;
    std::vector<Mapping> mappings_;
    std::vector<Derived> derived_;
    GLuint program_ = 0;
};

}  // namespace Sorender::params

#endif  // SORENDER_PARAMS_SHADER_BINDING_H
