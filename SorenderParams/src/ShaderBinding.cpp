#include "SorenderParams/ShaderBinding.h"

#include <algorithm>
#include <stdexcept>

namespace Sorender::params {
namespace {

template <typename... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};
template <typename... Ts>
Overloaded(Ts...) -> Overloaded<Ts...>;

GLenum glTypeOf(ParamType type) {
    switch (type) {
        case ParamType::Float: return GL_FLOAT;
        case ParamType::Int: return GL_INT;
        case ParamType::Bool: return GL_BOOL;
        case ParamType::Vec2: return GL_FLOAT_VEC2;
        case ParamType::Vec3: return GL_FLOAT_VEC3;
        case ParamType::Vec4: return GL_FLOAT_VEC4;
    }
    return GL_NONE;
}

std::string glTypeName(GLenum type) {
    switch (type) {
        case GL_FLOAT: return "float";
        case GL_INT: return "int";
        case GL_BOOL: return "bool";
        case GL_FLOAT_VEC2: return "vec2";
        case GL_FLOAT_VEC3: return "vec3";
        case GL_FLOAT_VEC4: return "vec4";
        default: return "其他类型（" + std::to_string(type) + "）";
    }
}

const char *paramTypeName(ParamType type) {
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

// 按参数的实际类型调用对应的 setter
void pushValue(const Sorender::Shader &shader, std::string_view uniform,
               const ParamValue &value) {
    std::visit(Overloaded{
                   [&](float v) { shader.setFloat(uniform, v); },
                   [&](int v) { shader.setInt(uniform, v); },
                   [&](bool v) { shader.setBool(uniform, v); },
                   [&](glm::vec2 v) { shader.setVec2(uniform, v); },
                   [&](glm::vec3 v) { shader.setVec3(uniform, v); },
                   [&](glm::vec4 v) { shader.setVec4(uniform, v); },
               },
               value);
}

}  // namespace

ShaderBinding::ShaderBinding(std::shared_ptr<Sorender::Shader> shader, ParameterSet &params)
    : shader_(std::move(shader)), params_(params) {
    if (!shader_) {
        throw std::invalid_argument("ShaderBinding: 着色器不能为空");
    }
    program_ = shader_->getShaderID();
}

ShaderBinding::MappingState ShaderBinding::check(std::string_view param,
                                                 std::string_view uniform,
                                                 std::string *message) const {
    if (!params_.has(param)) {
        if (message) {
            *message = "映射的参数 '" + std::string(param) + "' 已不存在";
        }
        return MappingState::Missing;
    }
    const ParamInfo &info = params_.info(param);

    if (!shader_->hasUniform(uniform)) {
        if (message) {
            *message = "参数 '" + std::string(param) + "' 映射的 uniform '" +
                       std::string(uniform) + "' 在着色器中不存在（可能被优化掉）";
        }
        return MappingState::Missing;
    }

    // 内省列表中没有类型信息时（如结构体数组元素），由 setter 在推送时检查类型
    const std::optional<GLenum> type = shader_->uniformType(uniform);
    if (type && *type != glTypeOf(info.type)) {
        if (message) {
            *message = "参数 '" + std::string(param) + "' 的类型为 " +
                       paramTypeName(info.type) + "，但 uniform '" + std::string(uniform) +
                       "' 的类型为 " + glTypeName(*type);
        }
        return MappingState::Mismatch;
    }
    return MappingState::Active;
}

ShaderBinding::MappingState ShaderBinding::checkUniform(std::string_view uniform,
                                                        std::string *message) const {
    if (shader_->hasUniform(uniform)) return MappingState::Active;
    if (message) {
        *message = "派生 uniform '" + std::string(uniform) + "' 在着色器中不存在（可能被优化掉）";
    }
    return MappingState::Missing;
}

ShaderBinding::Mapping &ShaderBinding::mappingFor(std::string_view param) {
    for (Mapping &mapping : mappings_) {
        if (mapping.param == param) return mapping;
    }
    throw std::invalid_argument("ShaderBinding: 参数 '" + std::string(param) + "' 尚未映射");
}

const ShaderBinding::Mapping &ShaderBinding::mappingFor(std::string_view param) const {
    for (const Mapping &mapping : mappings_) {
        if (mapping.param == param) return mapping;
    }
    throw std::invalid_argument("ShaderBinding: 参数 '" + std::string(param) + "' 尚未映射");
}

void ShaderBinding::map(std::string_view param, std::string_view uniform) {
    if (uniform.empty()) {
        throw std::invalid_argument("ShaderBinding: uniform 名称不能为空");
    }
    if (!params_.has(param)) {
        throw std::invalid_argument("ShaderBinding: 未找到参数 '" + std::string(param) + "'");
    }

    std::string message;
    const MappingState state = check(param, uniform, &message);
    if (state == MappingState::Mismatch) {
        throw std::invalid_argument(message);
    }

    for (Mapping &mapping : mappings_) {
        if (mapping.param == param) {
            mapping.uniform = std::string(uniform);
            mapping.state = state;
            mapping.pushed = false;
            return;
        }
    }

    Mapping mapping;
    mapping.param = std::string(param);
    mapping.uniform = std::string(uniform);
    mapping.state = state;
    mappings_.push_back(std::move(mapping));
}

void ShaderBinding::derive(std::string_view uniform, std::vector<std::string> inputs,
                           DerivedWriter writer) {
    if (uniform.empty() || !writer) {
        throw std::invalid_argument("ShaderBinding: 派生 uniform 需要名称与写入函数");
    }
    if (inputs.empty()) {
        throw std::invalid_argument("ShaderBinding: 派生 uniform 至少需要一个输入参数");
    }
    for (const std::string &input : inputs) {
        if (!params_.has(input)) {
            throw std::invalid_argument("ShaderBinding: 派生 uniform '" + std::string(uniform) +
                                        "' 的输入参数 '" + input + "' 不存在");
        }
    }

    Derived derived;
    derived.uniform = std::string(uniform);
    derived.inputs = std::move(inputs);
    derived.writer = std::move(writer);
    derived.state = checkUniform(uniform, nullptr);
    derived_.push_back(std::move(derived));
}

ShaderBinding::MappingState ShaderBinding::state(std::string_view param) const {
    return mappingFor(param).state;
}

void ShaderBinding::revalidate() {
    for (Mapping &mapping : mappings_) {
        mapping.state = check(mapping.param, mapping.uniform, nullptr);
        mapping.pushed = false;
    }
    for (Derived &derived : derived_) {
        derived.state = checkUniform(derived.uniform, nullptr);
        derived.written = false;
    }
}

std::size_t ShaderBinding::sync() {
    if (!shader_) return 0;

    const GLuint program = shader_->getShaderID();
    if (program != program_) {
        // 程序对象改变（热重载）：类型可能已变化，重新检查，并推送全部参数
        program_ = program;
        revalidate();
    }

    std::size_t written = 0;
    for (Mapping &mapping : mappings_) {
        if (mapping.state != MappingState::Active) continue;
        if (!params_.has(mapping.param)) {
            // 参数已被 removePrefix 移除，映射失效
            mapping.state = MappingState::Missing;
            continue;
        }

        ParamValue value = params_.value(mapping.param);
        if (mapping.pushed && value == mapping.lastPushed) continue;

        pushValue(*shader_, mapping.uniform, value);
        mapping.lastPushed = std::move(value);
        mapping.pushed = true;
        ++written;
    }

    for (Derived &derived : derived_) {
        if (derived.state != MappingState::Active) continue;

        std::vector<ParamValue> current;
        current.reserve(derived.inputs.size());
        bool inputsExist = true;
        for (const std::string &input : derived.inputs) {
            if (!params_.has(input)) {
                inputsExist = false;
                break;
            }
            current.push_back(params_.value(input));
        }
        if (!inputsExist) continue;
        if (derived.written && current == derived.lastInputs) continue;

        derived.writer(*shader_, params_);
        derived.lastInputs = std::move(current);
        derived.written = true;
        ++written;
    }
    return written;
}

std::vector<ShaderBinding::MappingInfo> ShaderBinding::mappingInfos() const {
    std::vector<MappingInfo> result;
    result.reserve(mappings_.size());
    for (const Mapping &mapping : mappings_) {
        result.push_back({mapping.param, mapping.uniform, mapping.state});
    }
    return result;
}

std::vector<ShaderBinding::DerivedInfo> ShaderBinding::derivedInfos() const {
    std::vector<DerivedInfo> result;
    result.reserve(derived_.size());
    for (const Derived &derived : derived_) {
        result.push_back({derived.uniform, derived.inputs, derived.state});
    }
    return result;
}

std::vector<std::string> ShaderBinding::issues() const {
    std::vector<std::string> result;
    for (const Mapping &mapping : mappings_) {
        if (mapping.state == MappingState::Active) continue;
        std::string message;
        check(mapping.param, mapping.uniform, &message);
        result.push_back(std::move(message));
    }
    for (const Derived &derived : derived_) {
        std::string message;
        if (derived.state != MappingState::Active) {
            checkUniform(derived.uniform, &message);
        } else {
            for (const std::string &input : derived.inputs) {
                if (!params_.has(input)) {
                    message = "派生 uniform '" + derived.uniform + "' 的输入参数 '" + input +
                              "' 已不存在";
                    break;
                }
            }
        }
        if (!message.empty()) result.push_back(std::move(message));
    }
    return result;
}

}  // namespace Sorender::params
