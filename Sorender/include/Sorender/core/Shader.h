#ifndef CORE_SHADER_H
#define CORE_SHADER_H

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "glad/glad.h"
#include "glm/glm.hpp"
#include "core/ShaderPreprocessor.h"

namespace Sorender {

class Shader {
public:
    // 默认构造和析构函数
    Shader() = default;
    ~Shader();

    // defines 会以 #define 的形式注入到 #version 之后
    Shader(const char *vertexPath, const char *fragmentPath,
           const std::vector<std::string> &defines = {});

    // 从内存中的 GLSL 源码创建，不处理 #include 与 defines。
    // 这类着色器没有可监视的文件，因此不支持热重载。origin 是调用方给出的来源说明（如文件名），仅用于显示
    [[nodiscard]] static Shader fromSource(std::string_view vertexSource,
                                           std::string_view fragmentSource,
                                           std::string origin = {});

    // 热重载：源文件或其 #include 的任一文件修改时返回 true（内置着色器始终为 false）
    [[nodiscard]] bool isOutdated() const;

    // 重新编译并链接。成功时替换程序并返回 true；失败时保留原来的程序，错误信息见 lastError()。
    // 注意：重载后程序对象改变，getShaderID() 会返回新值，uniform 值需要重新设置。
    bool reload();

    // 若已过期则重载，返回是否成功重载
    bool reloadIfOutdated();

    [[nodiscard]] const std::string &lastError() const noexcept {
        return lastError_;
    }

    // fromSource 时给出的来源说明，文件型着色器为空
    [[nodiscard]] const std::string &sourceOrigin() const noexcept {
        return origin_;
    }

    // 显示禁用
    Shader(const Shader &) = delete;
    Shader &operator=(const Shader &) = delete;

    // Optional: 启用移动语义，支持所有权转移(std::move, std::vector等)
    Shader(Shader &&other) noexcept;
    Shader &operator=(Shader &&other) noexcept;

    // 使用、获取/设置Shader状态等常用函数
    [[nodiscard]] GLuint getShaderID() const noexcept { return shaderID_; }
    [[nodiscard]] bool isLinked() const;
    void useShader() const;

    // 查询 uniform。hasUniform 通过 GL 查询，能覆盖结构体成员与数组元素，但被优化掉的 uniform 返回 false；
    // uniformType 只对内省列表中的 uniform 有效，未知时返回空
    [[nodiscard]] bool hasUniform(std::string_view name) const;
    [[nodiscard]] std::optional<GLenum> uniformType(std::string_view name) const;

    // 调试与界面使用的只读信息：着色器中所有活动的 uniform 与属性（每次调用重新查询 GL）
    struct ShaderVariable {
        std::string name;
        GLenum type = GL_NONE;
        GLint size = 1;
        GLint location = -1;
    };
    [[nodiscard]] std::vector<ShaderVariable> activeUniforms() const;
    [[nodiscard]] std::vector<ShaderVariable> activeAttributes() const;

    // 源文件（包括所有 #include 的文件），内置着色器为空；宏定义为构造时传入的 defines
    [[nodiscard]] std::vector<std::filesystem::path> sourceFiles() const;
    [[nodiscard]] std::vector<std::string> defines() const;

    // 以下所有 uniform 设置都针对本 Shader 的程序，无需先调用 useShader()。
    // GL 4.1 及以上使用 glProgramUniform* 直接写入；旧版本上下文会临时绑定本程序并恢复原状态。
    // 标量、向量、矩阵：类型与着色器中声明的类型不一致时抛出 std::invalid_argument。
    // 名称不存在或未被使用的 uniform 会被忽略，与 GL 的行为一致。
    void setInt(std::string_view name, int value) const;
    void setBool(std::string_view name, bool value) const;
    void setFloat(std::string_view name, float value) const;
    void setVec2(std::string_view name, const glm::vec2 &value) const;
    void setVec2(std::string_view name, float x, float y) const;
    void setVec3(std::string_view name, const glm::vec3 &value) const;
    void setVec3(std::string_view name, float x, float y, float z) const;
    void setVec4(std::string_view name, const glm::vec4 &value) const;
    void setVec4(std::string_view name, float x, float y, float z,
                 float w) const;
    void setMat2(std::string_view name, const glm::mat2 &matrix) const;
    void setMat3(std::string_view name, const glm::mat3 &matrix) const;
    void setMat4(std::string_view name, const glm::mat4 &matrix) const;

    // 采样器：value 为纹理单元编号，应与 TextureBinder 配合使用
    void setSampler(std::string_view name, int unit) const;

    // 数组：数量超过着色器中声明的数组长度时抛出 std::out_of_range
    void setIntArray(std::string_view name, std::span<const int> values) const;
    void setFloatArray(std::string_view name,
                       std::span<const float> values) const;
    void setVec2Array(std::string_view name,
                      std::span<const glm::vec2> values) const;
    void setVec3Array(std::string_view name,
                      std::span<const glm::vec3> values) const;
    void setVec4Array(std::string_view name,
                      std::span<const glm::vec4> values) const;
    void setMat3Array(std::string_view name,
                      std::span<const glm::mat3> values) const;
    void setMat4Array(std::string_view name,
                      std::span<const glm::mat4> values) const;

    // UBO 的 C++ 端字段与 std140 偏移的对应关系，offset 通常取 offsetof(T, field)
    struct BlockMember {
        std::string_view name;
        std::size_t offset;
    };

    // 把名为 blockName 的 uniform block 连接到 binding point。
    // 与 GL 的 uniform 行为一致：着色器中不存在或未使用的 block 会被忽略。
    // byteSize 为 C++ 端数据的大小，小于 GLSL 所需大小时抛出 std::invalid_argument。
    void bindUniformBlock(std::string_view blockName, GLuint binding,
                          std::size_t byteSize) const;

    // 检查每个成员的 std140 偏移与 C++ 端 offset 是否一致，不一致时抛出 std::invalid_argument
    void checkUniformBlockLayout(std::span<const BlockMember> members) const;

private:
    // 透明哈希：允许使用 string_view 直接查找 std::string
    // 键，避免产生临时字符串
    struct StringHash {
        using is_transparent = void;
        size_t operator()(std::string_view sv) const noexcept {
            return std::hash<std::string_view>{}(sv);
        }
    };

    // 链接后由内省得到，location 为 -1 表示未被使用
    struct UniformInfo {
        GLint location = -1;
        GLenum type = GL_NONE;  // GL_NONE 表示类型未知，不做类型检查
        GLint size = 1;         // 数组长度
    };

    // 文件来源及其依赖（所有 #include 的文件）的修改时间，用于热重载
    struct FileSource {
        std::filesystem::path vertexPath;
        std::filesystem::path fragmentPath;
        std::vector<std::string> defines;
        std::vector<std::pair<std::filesystem::path,
                              std::filesystem::file_time_type>>
            dependencies;
    };

    GLuint shaderID_ = 0;
    mutable std::unordered_map<std::string, UniformInfo, StringHash,
                               std::equal_to<>>
        uniforms_;
    std::optional<FileSource> source_;
    std::string origin_;
    std::string lastError_;

    static GLuint buildProgram(const detail::PreprocessedShader &vertexSource,
                               const detail::PreprocessedShader &fragmentSource);
    void compileFromFiles(const std::filesystem::path &vertexPath,
                          const std::filesystem::path &fragmentPath,
                          const std::vector<std::string> &defines);
    void introspectUniforms();
    [[nodiscard]] GLint resolveUniform(std::string_view name,
                                       std::span<const GLenum> allowed,
                                       std::size_t count) const;

    // direct(program) 在支持 glProgramUniform* 时调用；否则临时绑定本程序并调用 bound()
    template <typename Direct, typename Bound>
    void writeUniform(Direct &&direct, Bound &&bound) const;
    void release() noexcept;
};

}  // namespace Sorender

namespace Sorender::detail {

GLuint compileShader(GLenum type, const PreprocessedShader &shader);

struct ShaderGuard {
    GLuint id;
    ~ShaderGuard() {
        if (id != 0) glDeleteShader(id);
    }
};

}  // namespace Sorender::detail

#endif  // CORE_SHADER_H
