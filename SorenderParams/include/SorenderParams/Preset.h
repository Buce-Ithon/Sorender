#ifndef SORENDER_PARAMS_PRESET_H
#define SORENDER_PARAMS_PRESET_H

#include <filesystem>
#include <string>
#include <string_view>

#include "SorenderParams/ParameterSet.h"

namespace Sorender::params {

// 预设：一组命名的参数值，可以保存为文本并在之后加载
struct Preset {
    std::string name;
    ParameterSet::Snapshot values;
};

// 从参数集合捕获当前的值
[[nodiscard]] Preset capturePreset(const ParameterSet &set, std::string name);

// 把预设写入参数集合。未知的参数或类型不一致的值被跳过，返回被跳过的名称
std::vector<std::string> applyPreset(ParameterSet &set, const Preset &preset);

// 文本格式（每行一个字段，空白分隔）：
//   name <预设名称>
//   <参数名> <类型> <值...>
// 类型：f 浮点，i 整数，b 布尔（1/0），v2/v3/v4 向量。浮点数以最短可逆形式保存。
[[nodiscard]] std::string toText(const Preset &preset);

// 解析文本，格式错误时抛出 std::runtime_error，并指出行号
[[nodiscard]] Preset fromText(std::string_view text);

void saveFile(const Preset &preset, const std::filesystem::path &path);
[[nodiscard]] Preset loadFile(const std::filesystem::path &path);

}  // namespace Sorender::params

#endif  // SORENDER_PARAMS_PRESET_H
