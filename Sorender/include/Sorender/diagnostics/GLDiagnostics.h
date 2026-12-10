#ifndef CORE_GL_DIAGNOSTICS_H
#define CORE_GL_DIAGNOSTICS_H

#include <functional>
#include <source_location>
#include <string>
#include <string_view>

namespace Sorender::diagnostics {

// 读取并清空所有 GL 错误标志，存在错误时抛出异常。
// 默认参数记录调用位置，因此无需宏即可定位到出错的代码行。
// 注意：glGetError 只报告上一次检查之后产生的错误，检查点应靠近可能出错的调用。
void checkError(std::source_location location = std::source_location::current());

enum class DebugSeverity { High, Medium, Low };

// 替换 GL 调试消息的输出方式。默认输出到 SDL 日志。
using DebugCallback = std::function<void(DebugSeverity, std::string_view)>;
void setDebugCallback(DebugCallback callback);

// 启用 KHR_debug / GL 4.3 调试输出。
// 驱动或上下文不支持时返回 false。synchronous 为 true 时，错误在触发的调用处回调，便于断点调试。
[[nodiscard]] bool enableDebugOutput(bool synchronous = true);

}  // namespace Sorender::diagnostics

#endif  // CORE_GL_DIAGNOSTICS_H
