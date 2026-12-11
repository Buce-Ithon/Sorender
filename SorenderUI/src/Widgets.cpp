#include "SorenderUI/Widgets.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <deque>
#include <exception>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "SorenderParams/Preset.h"
#include "glad/glad.h"
#include "imgui.h"

namespace params = Sorender::params;

namespace SorenderUI {

namespace {

constexpr ImVec4 kWarningColor{1.0f, 0.6f, 0.2f, 1.0f};
constexpr ImVec4 kErrorColor{1.0f, 0.35f, 0.35f, 1.0f};

float finiteOr(float value, float fallback) { return std::isfinite(value) ? value : fallback; }

// 参数名按第一个 '.' 分组；没有前缀的参数归入"其他"
std::string groupOf(const std::string &name) {
    const auto dot = name.find('.');
    return dot == std::string::npos ? "其他" : name.substr(0, dot);
}

std::string labelOf(const std::string &name) {
    const auto dot = name.find('.');
    return dot == std::string::npos ? name : name.substr(dot + 1);
}

template <std::size_t N>
void copyTo(std::array<char, N> &buffer, std::string_view text) {
    const std::size_t count = std::min(text.size(), N - 1);
    std::copy_n(text.data(), count, buffer.data());
    buffer[count] = '\0';
}

const char *glTypeName(GLenum type) {
    switch (type) {
        case GL_FLOAT: return "float";
        case GL_FLOAT_VEC2: return "vec2";
        case GL_FLOAT_VEC3: return "vec3";
        case GL_FLOAT_VEC4: return "vec4";
        case GL_INT: return "int";
        case GL_INT_VEC2: return "ivec2";
        case GL_INT_VEC3: return "ivec3";
        case GL_INT_VEC4: return "ivec4";
        case GL_UNSIGNED_INT: return "uint";
        case GL_BOOL: return "bool";
        case GL_FLOAT_MAT3: return "mat3";
        case GL_FLOAT_MAT4: return "mat4";
        case GL_SAMPLER_2D: return "sampler2D";
        case GL_SAMPLER_3D: return "sampler3D";
        case GL_SAMPLER_CUBE: return "samplerCube";
        default: return "其他";
    }
}

void drawTooltip(const std::string &description) {
    if (!description.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", description.c_str());
}

// 绘制一个参数的编辑控件，值改变时写回参数集合（set 会按范围裁剪）
void drawParameter(params::ParameterSet &set, const params::ParamInfo &info) {
    const std::string &name = info.name;
    const std::string label = labelOf(name);
    const float lo = finiteOr(info.min, -FLT_MAX);
    const float hi = finiteOr(info.max, FLT_MAX);
    const bool bounded = std::isfinite(info.min) && std::isfinite(info.max);
    const float speed = info.step > 0.0f ? info.step : 0.01f;

    ImGui::PushID(name.c_str());
    switch (info.type) {
        case params::ParamType::Float: {
            float value = set.get<float>(name);
            const bool changed = bounded ? ImGui::SliderFloat(label.c_str(), &value, lo, hi)
                                         : ImGui::DragFloat(label.c_str(), &value, speed, lo, hi);
            if (changed) set.set(name, value);
            break;
        }
        case params::ParamType::Int: {
            int value = set.get<int>(name);
            const int imin = static_cast<int>(lo);
            const int imax = static_cast<int>(hi);
            const bool changed = bounded ? ImGui::SliderInt(label.c_str(), &value, imin, imax)
                                         : ImGui::DragInt(label.c_str(), &value, speed, imin, imax);
            if (changed) set.set(name, value);
            break;
        }
        case params::ParamType::Bool: {
            bool value = set.get<bool>(name);
            if (ImGui::Checkbox(label.c_str(), &value)) set.set(name, value);
            break;
        }
        case params::ParamType::Vec2: {
            const glm::vec2 v = set.get<glm::vec2>(name);
            float value[2] = {v.x, v.y};
            if (ImGui::DragFloat2(label.c_str(), value, speed, lo, hi)) {
                set.set(name, glm::vec2(value[0], value[1]));
            }
            break;
        }
        case params::ParamType::Vec3: {
            const glm::vec3 v = set.get<glm::vec3>(name);
            float value[3] = {v.x, v.y, v.z};
            const bool changed = info.isColor ? ImGui::ColorEdit3(label.c_str(), value)
                                              : ImGui::DragFloat3(label.c_str(), value, speed, lo, hi);
            if (changed) set.set(name, glm::vec3(value[0], value[1], value[2]));
            break;
        }
        case params::ParamType::Vec4: {
            const glm::vec4 v = set.get<glm::vec4>(name);
            float value[4] = {v.x, v.y, v.z, v.w};
            const bool changed = info.isColor ? ImGui::ColorEdit4(label.c_str(), value)
                                              : ImGui::DragFloat4(label.c_str(), value, speed, lo, hi);
            if (changed) set.set(name, glm::vec4(value[0], value[1], value[2], value[3]));
            break;
        }
    }
    drawTooltip(info.description);
    ImGui::PopID();
}

void drawVariables(const std::vector<Sorender::Shader::ShaderVariable> &variables) {
    if (variables.empty()) {
        ImGui::TextDisabled("（无）");
        return;
    }
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("variables", 3, flags)) return;
    ImGui::TableSetupColumn("名称");
    ImGui::TableSetupColumn("类型");
    ImGui::TableSetupColumn("位置");
    ImGui::TableHeadersRow();
    for (const auto &variable : variables) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(variable.name.c_str());
        ImGui::TableSetColumnIndex(1);
        if (variable.size > 1) {
            ImGui::Text("%s[%d]", glTypeName(variable.type), variable.size);
        } else {
            ImGui::TextUnformatted(glTypeName(variable.type));
        }
        ImGui::TableSetColumnIndex(2);
        ImGui::Text("%d", variable.location);
    }
    ImGui::EndTable();
}

void drawState(params::ShaderBinding::MappingState state) {
    using State = params::ShaderBinding::MappingState;
    switch (state) {
        case State::Active: ImGui::TextUnformatted("正常"); break;
        case State::Missing: ImGui::TextColored(kWarningColor, "缺失"); break;
        case State::Mismatch: ImGui::TextColored(kErrorColor, "类型不一致"); break;
    }
}

}  // namespace

void drawParameters(params::ParameterSet &set) {
    std::map<std::string, std::vector<params::ParamInfo>> groups;
    for (params::ParamInfo &info : set.infos()) {
        groups[groupOf(info.name)].push_back(std::move(info));
    }

    for (const auto &[group, infos] : groups) {
        ImGui::PushID(group.c_str());
        if (ImGui::CollapsingHeader(group.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::SmallButton("恢复默认")) {
                for (const auto &info : infos) set.reset(info.name);
            }
            for (const auto &info : infos) drawParameter(set, info);
        }
        ImGui::PopID();
    }
}

void drawMonitors(const params::ParameterSet &set) {
    for (const std::string &name : set.monitorNames()) {
        const std::deque<float> &history = set.history(name);
        const std::vector<float> values(history.begin(), history.end());
        ImGui::Text("%s  %.2f", name.c_str(), set.monitorValue(name));
        ImGui::PlotLines(("##" + name).c_str(), values.data(), static_cast<int>(values.size()), 0,
                         nullptr, FLT_MAX, FLT_MAX, ImVec2(-1.0f, 60.0f));
    }
}

void drawShaderInfo(const Sorender::Shader &shader) {
    if (ImGui::CollapsingHeader("Uniform", ImGuiTreeNodeFlags_DefaultOpen)) {
        drawVariables(shader.activeUniforms());
    }
    if (ImGui::CollapsingHeader("属性")) {
        drawVariables(shader.activeAttributes());
    }
    if (ImGui::CollapsingHeader("源文件")) {
        const auto files = shader.sourceFiles();
        if (!shader.sourceOrigin().empty()) {
            ImGui::BulletText("来源：%s", shader.sourceOrigin().c_str());
        }
        for (const auto &file : files) ImGui::BulletText("%s", file.string().c_str());
        if (files.empty() && shader.sourceOrigin().empty()) {
            ImGui::TextDisabled("从字符串编译（未记录来源，不支持热重载）");
        }
    }
    if (ImGui::CollapsingHeader("宏定义")) {
        const auto defines = shader.defines();
        if (defines.empty()) ImGui::TextDisabled("（无）");
        for (const auto &define : defines) ImGui::BulletText("%s", define.c_str());
    }
}

void drawBindings(const params::ShaderBinding &binding) {
    if (ImGui::CollapsingHeader("参数映射", ImGuiTreeNodeFlags_DefaultOpen)) {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                          ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable("mappings", 3, flags)) {
            ImGui::TableSetupColumn("参数");
            ImGui::TableSetupColumn("uniform");
            ImGui::TableSetupColumn("状态");
            ImGui::TableHeadersRow();
            for (const auto &mapping : binding.mappingInfos()) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(mapping.param.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(mapping.uniform.c_str());
                ImGui::TableSetColumnIndex(2);
                drawState(mapping.state);
            }
            ImGui::EndTable();
        }
    }
    if (ImGui::CollapsingHeader("派生 uniform", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (const auto &derived : binding.derivedInfos()) {
            std::string inputs;
            for (const std::string &input : derived.inputs) {
                if (!inputs.empty()) inputs += ", ";
                inputs += input;
            }
            ImGui::Text("%s", derived.uniform.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("<- %s", inputs.c_str());
            ImGui::SameLine();
            drawState(derived.state);
        }
    }
}

PresetPanel::PresetPanel(std::string filePath, std::function<bool(const std::string &)> include)
    : include_(std::move(include)) {
    copyTo(name_, "我的预设");
    copyTo(file_, filePath);
}

void PresetPanel::add(params::Preset preset) { presets_.push_back(std::move(preset)); }

params::Preset PresetPanel::filtered(const params::Preset &preset) const {
    params::Preset result{preset.name, {}};
    for (const auto &[name, value] : preset.values) {
        if (!include_ || include_(name)) result.values.emplace(name, value);
    }
    return result;
}

void PresetPanel::draw(params::ParameterSet &set) {
    const int count = static_cast<int>(presets_.size());
    const bool valid = selected_ >= 0 && selected_ < count;

    ImGui::InputText("名称", name_.data(), name_.size());
    if (ImGui::Button("保存当前设置")) {
        presets_.push_back(filtered(params::capturePreset(set, name_.data())));
        selected_ = static_cast<int>(presets_.size()) - 1;
        status_ = "已保存为预设“" + presets_.back().name + "”";
    }

    ImGui::Separator();
    const char *preview = valid ? presets_[selected_].name.c_str() : "（无）";
    if (ImGui::BeginCombo("预设", preview)) {
        for (int i = 0; i < count; ++i) {
            if (ImGui::Selectable(presets_[i].name.c_str(), i == selected_)) selected_ = i;
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("应用") && valid) {
        const auto skipped = params::applyPreset(set, filtered(presets_[selected_]));
        status_ = "已应用，跳过 " + std::to_string(skipped.size()) + " 项";
    }
    ImGui::SameLine();
    if (ImGui::Button("删除") && valid) {
        presets_.erase(presets_.begin() + selected_);
        selected_ = -1;
        status_ = "已删除";
    }

    ImGui::Separator();
    ImGui::InputText("文件", file_.data(), file_.size());
    if (ImGui::Button("写入文件") && valid) {
        try {
            params::saveFile(presets_[selected_], file_.data());
            status_ = "已写入 " + std::string(file_.data());
        } catch (const std::exception &e) {
            status_ = e.what();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("读取文件")) {
        try {
            presets_.push_back(filtered(params::loadFile(file_.data())));
            selected_ = static_cast<int>(presets_.size()) - 1;
            status_ = "已读取 " + std::string(file_.data());
        } catch (const std::exception &e) {
            status_ = e.what();
        }
    }
    if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
}

}  // namespace SorenderUI
