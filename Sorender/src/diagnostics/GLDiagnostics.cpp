#include "diagnostics/GLDiagnostics.h"

#include <cstring>
#include <stdexcept>
#include <utility>

#include "SDL3/SDL_log.h"
#include "SDL3/SDL_video.h"
#include "glad/glad.h"

namespace Sorender::diagnostics {
namespace {

std::string_view errorName(GLenum error) {
    switch (error) {
        case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
        case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
        case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
        case GL_INVALID_FRAMEBUFFER_OPERATION:
            return "GL_INVALID_FRAMEBUFFER_OPERATION";
        case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
        default: return "GL_UNKNOWN_ERROR";
    }
}

std::string_view sourceName(GLenum source) {
    switch (source) {
        case GL_DEBUG_SOURCE_API: return "API";
        case GL_DEBUG_SOURCE_WINDOW_SYSTEM: return "WINDOW_SYSTEM";
        case GL_DEBUG_SOURCE_SHADER_COMPILER: return "SHADER_COMPILER";
        case GL_DEBUG_SOURCE_THIRD_PARTY: return "THIRD_PARTY";
        case GL_DEBUG_SOURCE_APPLICATION: return "APPLICATION";
        default: return "OTHER";
    }
}

std::string_view typeName(GLenum type) {
    switch (type) {
        case GL_DEBUG_TYPE_ERROR: return "ERROR";
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "DEPRECATED";
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: return "UNDEFINED";
        case GL_DEBUG_TYPE_PORTABILITY: return "PORTABILITY";
        case GL_DEBUG_TYPE_PERFORMANCE: return "PERFORMANCE";
        case GL_DEBUG_TYPE_MARKER: return "MARKER";
        case GL_DEBUG_TYPE_PUSH_GROUP: return "PUSH_GROUP";
        case GL_DEBUG_TYPE_POP_GROUP: return "POP_GROUP";
        default: return "OTHER";
    }
}

DebugCallback &debugCallback() {
    static DebugCallback callback = [](DebugSeverity severity,
                                       std::string_view message) {
        switch (severity) {
            case DebugSeverity::High:
                SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%.*s",
                             static_cast<int>(message.size()), message.data());
                break;
            case DebugSeverity::Medium:
                SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "%.*s",
                            static_cast<int>(message.size()), message.data());
                break;
            case DebugSeverity::Low:
                SDL_LogInfo(SDL_LOG_CATEGORY_RENDER, "%.*s",
                            static_cast<int>(message.size()), message.data());
                break;
        }
    };
    return callback;
}

void GLAPIENTRY onDebugMessage(GLenum source, GLenum type, GLuint id,
                               GLenum severity, GLsizei length,
                               const GLchar *message, const void *) {
    // 通知类消息（如缓冲区用途提示）噪声较大，直接忽略
    DebugSeverity level;
    switch (severity) {
        case GL_DEBUG_SEVERITY_HIGH: level = DebugSeverity::High; break;
        case GL_DEBUG_SEVERITY_MEDIUM: level = DebugSeverity::Medium; break;
        case GL_DEBUG_SEVERITY_LOW: level = DebugSeverity::Low; break;
        default: return;
    }

    const std::size_t size = length < 0 ? std::strlen(message)
                                        : static_cast<std::size_t>(length);
    const std::string formatted =
        "[GL " + std::string(sourceName(source)) + "/" +
        std::string(typeName(type)) + " id=" + std::to_string(id) + "] " +
        std::string(message, size);
    debugCallback()(level, formatted);
}

}  // namespace

void checkError(std::source_location location) {
    GLenum error = glGetError();
    if (error == GL_NO_ERROR) return;

    std::string names;
    while (error != GL_NO_ERROR) {
        if (!names.empty()) names += ", ";
        names += errorName(error);
        error = glGetError();
    }

    throw std::runtime_error(std::string(location.file_name()) + ":" +
                             std::to_string(location.line()) + " (" +
                             location.function_name() + "): " + names);
}

void setDebugCallback(DebugCallback callback) {
    debugCallback() = std::move(callback);
}

bool enableDebugOutput(bool synchronous) {
    // 3.3 上下文中核心函数不存在，此时退回到 GL_KHR_debug 扩展的函数。
    // 枚举值与核心版本相同，只有函数名带 KHR 后缀
    PFNGLDEBUGMESSAGECALLBACKPROC callback = glDebugMessageCallback;
    if (callback == nullptr) {
        callback = reinterpret_cast<PFNGLDEBUGMESSAGECALLBACKPROC>(
            SDL_GL_GetProcAddress("glDebugMessageCallbackKHR"));
    }
    if (callback == nullptr) return false;

    glEnable(GL_DEBUG_OUTPUT);
    if (synchronous) glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    callback(onDebugMessage, nullptr);
    return true;
}

}  // namespace Sorender::diagnostics
