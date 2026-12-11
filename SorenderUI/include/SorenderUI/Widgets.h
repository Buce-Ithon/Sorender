#ifndef SORENDER_UI_WIDGETS_H
#define SORENDER_UI_WIDGETS_H

#include <array>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "SorenderParams/ParameterSet.h"
#include "SorenderParams/Preset.h"
#include "SorenderParams/ShaderBinding.h"
#include "core/Shader.h"

// 面板内容：每个函数绘制在当前的 ImGui 窗口中，可以放进 UIWindow::addPanel 的回调里。
namespace SorenderUI {

// 可编辑的参数，按第一个 '.' 之前的前缀分组。修改直接写回参数集合
void drawParameters(Sorender::params::ParameterSet &set);

// 只读监控：显示当前值与历史曲线（应用程序需要每帧调用 ParameterSet::sample）
void drawMonitors(const Sorender::params::ParameterSet &set);

// 着色器的活动 uniform 与属性，以及源文件与宏定义
void drawShaderInfo(const Sorender::Shader &shader);

// 参数到 uniform 的映射状态，以及派生 uniform 与它的输入
void drawBindings(const Sorender::params::ShaderBinding &binding);

// 预设面板：保存当前设置为预设、应用与删除预设、写入与读取文本文件
class PresetPanel {
public:
    // include 决定哪些参数进入预设（为空时全部参数都包括）
    explicit PresetPanel(std::string filePath = "preset.txt",
                         std::function<bool(const std::string &)> include = nullptr);

    void add(Sorender::params::Preset preset);
    void draw(Sorender::params::ParameterSet &set);

private:
    [[nodiscard]] Sorender::params::Preset filtered(const Sorender::params::Preset &preset) const;

    std::vector<Sorender::params::Preset> presets_;
    int selected_ = -1;
    std::array<char, 64> name_{};
    std::array<char, 260> file_{};
    std::string status_;
    std::function<bool(const std::string &)> include_;
};

}  // namespace SorenderUI

#endif  // SORENDER_UI_WIDGETS_H
