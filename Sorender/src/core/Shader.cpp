#include "core/Shader.h"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "core/file_utils.h"

namespace Sorender {
namespace {

std::string glTypeName(GLenum type) {
    switch (type) {
        case GL_FLOAT: return "float";
        case GL_INT: return "int";
        case GL_BOOL: return "bool";
        case GL_FLOAT_VEC2: return "vec2";
        case GL_FLOAT_VEC3: return "vec3";
        case GL_FLOAT_VEC4: return "vec4";
        case GL_FLOAT_MAT2: return "mat2";
        case GL_FLOAT_MAT3: return "mat3";
        case GL_FLOAT_MAT4: return "mat4";
        case GL_SAMPLER_2D: return "sampler2D";
        case GL_SAMPLER_CUBE: return "samplerCube";
        case GL_SAMPLER_2D_ARRAY: return "sampler2DArray";
        case GL_SAMPLER_3D: return "sampler3D";
        default: return "type " + std::to_string(type);
    }
}

}  // namespace

Shader::~Shader() { release(); }

Shader::Shader(const char *vertexPath, const char *fragmentPath,
               const std::vector<std::string> &defines) {
    compileFromFiles(vertexPath, fragmentPath, defines);
}

Shader Shader::fromSource(std::string_view vertexSource,
                          std::string_view fragmentSource, std::string origin) {
    Shader shader;
    shader.shaderID_ =
        buildProgram({std::string(vertexSource), {"<vertex source>"}},
                     {std::string(fragmentSource), {"<fragment source>"}});
    shader.origin_ = std::move(origin);
    shader.introspectUniforms();
    return shader;
}

GLuint Shader::buildProgram(
    const Sorender::detail::PreprocessedShader &vertexSource,
    const Sorender::detail::PreprocessedShader &fragmentSource) {
    const GLuint vertex =
        Sorender::detail::compileShader(GL_VERTEX_SHADER, vertexSource);
    Sorender::detail::ShaderGuard vertexGuard{vertex};

    const GLuint fragment =
        Sorender::detail::compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    Sorender::detail::ShaderGuard fragmentGuard{fragment};

    const GLuint program = glCreateProgram();
    if (program == 0) {
        throw std::runtime_error("glCreateProgram failed");
    }
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<std::size_t>(length), '\0');
        glGetProgramInfoLog(program, length, nullptr, log.data());
        glDeleteProgram(program);
        throw std::runtime_error("Shader program link failed:\n" + log);
    }

    return program;
}

void Shader::compileFromFiles(const std::filesystem::path &vertexPath,
                              const std::filesystem::path &fragmentPath,
                              const std::vector<std::string> &defines) {
    const auto vertexSource =
        Sorender::detail::preprocessShader(vertexPath, defines);
    const auto fragmentSource =
        Sorender::detail::preprocessShader(fragmentPath, defines);
    const GLuint program = buildProgram(vertexSource, fragmentSource);

    // 依赖的修改时间必须在释放旧程序之前取得：取时间失败时旧程序仍然可用
    FileSource source{vertexPath, fragmentPath, defines, {}};
    for (const auto *shaderSource : {&vertexSource, &fragmentSource}) {
        for (const std::string &name : shaderSource->sourceNames) {
            const std::filesystem::path path(name);
            source.dependencies.emplace_back(
                path, std::filesystem::last_write_time(path));
        }
    }

    release();
    shaderID_ = program;  // 只有成功时才替换，构造函数中无需再调用 isLinked()
    introspectUniforms();
    source_ = std::move(source);
}

bool Shader::isOutdated() const {
    if (!source_) return false;

    for (const auto &[path, time] : source_->dependencies) {
        std::error_code ec;
        const auto current = std::filesystem::last_write_time(path, ec);
        if (ec || current != time) return true;  // 文件被删除或修改
    }
    return false;
}

bool Shader::reload() {
    if (!source_) {
        lastError_ = "该 Shader 不是从文件创建的，无法重载";
        return false;
    }

    const FileSource source = *source_;
    try {
        compileFromFiles(source.vertexPath, source.fragmentPath, source.defines);
        lastError_.clear();
        return true;
    } catch (const std::exception &e) {
        lastError_ = e.what();
        return false;
    }
}

bool Shader::reloadIfOutdated() { return isOutdated() && reload(); }

Shader::Shader(Shader &&other) noexcept
    : shaderID_(std::exchange(other.shaderID_, 0)),
      uniforms_(std::move(other.uniforms_)),
      source_(std::move(other.source_)),
      origin_(std::move(other.origin_)),
      lastError_(std::move(other.lastError_)) {
    other.uniforms_.clear();  // 确保源对象状态一致
    other.source_.reset();
}

Shader &Shader::operator=(Shader &&other) noexcept {
    if (this != &other) {  // 自赋值保护
        release();         // 先释放自己持有的旧Shader程序
        shaderID_ = std::exchange(other.shaderID_, 0);
        uniforms_ = std::move(other.uniforms_);
        source_ = std::move(other.source_);
        origin_ = std::move(other.origin_);
        lastError_ = std::move(other.lastError_);
        other.uniforms_.clear();
        other.source_.reset();
    }
    return *this;
}

bool Shader::isLinked() const {
    if (shaderID_ == 0) {
        return false;  // 默认构造的空对象，没有Shader程序可查询
    }
    GLint linked = GL_FALSE;
    glGetProgramiv(shaderID_, GL_LINK_STATUS, &linked);

    return linked == GL_TRUE;
}

void Shader::useShader() const { glUseProgram(shaderID_); }

bool Shader::hasUniform(std::string_view name) const {
    if (shaderID_ == 0) return false;
    const std::string key(name);
    return glGetUniformLocation(shaderID_, key.c_str()) >= 0;
}

std::vector<Shader::ShaderVariable> Shader::activeUniforms() const {
    std::vector<ShaderVariable> result;
    if (shaderID_ == 0) return result;

    GLint count = 0;
    GLint maxLength = 0;
    glGetProgramiv(shaderID_, GL_ACTIVE_UNIFORMS, &count);
    glGetProgramiv(shaderID_, GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxLength);
    std::string buffer(static_cast<std::size_t>(std::max(maxLength, 1)), '\0');
    for (GLint i = 0; i < count; ++i) {
        GLsizei length = 0;
        ShaderVariable variable;
        glGetActiveUniform(shaderID_, static_cast<GLuint>(i), maxLength, &length,
                           &variable.size, &variable.type, buffer.data());
        variable.name.assign(buffer.data(), static_cast<std::size_t>(length));
        variable.location = glGetUniformLocation(shaderID_, variable.name.c_str());
        result.push_back(std::move(variable));
    }
    return result;
}

std::vector<Shader::ShaderVariable> Shader::activeAttributes() const {
    std::vector<ShaderVariable> result;
    if (shaderID_ == 0) return result;

    GLint count = 0;
    GLint maxLength = 0;
    glGetProgramiv(shaderID_, GL_ACTIVE_ATTRIBUTES, &count);
    glGetProgramiv(shaderID_, GL_ACTIVE_ATTRIBUTE_MAX_LENGTH, &maxLength);
    std::string buffer(static_cast<std::size_t>(std::max(maxLength, 1)), '\0');
    for (GLint i = 0; i < count; ++i) {
        GLsizei length = 0;
        ShaderVariable variable;
        glGetActiveAttrib(shaderID_, static_cast<GLuint>(i), maxLength, &length,
                          &variable.size, &variable.type, buffer.data());
        variable.name.assign(buffer.data(), static_cast<std::size_t>(length));
        variable.location = glGetAttribLocation(shaderID_, variable.name.c_str());
        result.push_back(std::move(variable));
    }
    return result;
}

std::vector<std::filesystem::path> Shader::sourceFiles() const {
    std::vector<std::filesystem::path> files;
    if (!source_) return files;
    for (const auto &[path, time] : source_->dependencies) {
        (void)time;
        files.push_back(path);
    }
    return files;
}

std::vector<std::string> Shader::defines() const {
    return source_ ? source_->defines : std::vector<std::string>{};
}

std::optional<GLenum> Shader::uniformType(std::string_view name) const {
    const auto it = uniforms_.find(name);
    if (it == uniforms_.end() || it->second.type == GL_NONE) return std::nullopt;
    return it->second.type;
}

void Shader::introspectUniforms() {
    GLint count = 0;
    GLint maxLength = 0;
    glGetProgramiv(shaderID_, GL_ACTIVE_UNIFORMS, &count);
    glGetProgramiv(shaderID_, GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxLength);

    std::string buffer(static_cast<std::size_t>(maxLength), '\0');
    for (GLint i = 0; i < count; ++i) {
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = GL_NONE;
        glGetActiveUniform(shaderID_, static_cast<GLuint>(i), maxLength,
                           &length, &size, &type, buffer.data());

        // 数组的第 0 个元素以 "name[0]" 形式出现：location 使用完整名称查询，
        // 缓存键则去掉 "[0]"，以便用基本名访问整个数组
        const std::string fullName(buffer.data(),
                                   static_cast<std::size_t>(length));
        const GLint location = glGetUniformLocation(shaderID_, fullName.c_str());

        std::string key = fullName;
        if (key.ends_with("[0]")) key.resize(key.size() - 3);

        uniforms_[key] = UniformInfo{location, type, size};
    }
}

GLint Shader::resolveUniform(std::string_view name,
                             std::span<const GLenum> allowed,
                             std::size_t count) const {
    if (shaderID_ == 0) return -1;

    auto it = uniforms_.find(name);
    if (it == uniforms_.end()) {
        // 内省列表中没有的名称（如 GL 只列出元素 0 的结构体数组成员）：
        // 查询一次并缓存，类型未知，因此跳过类型检查
        std::string key(name);
        const GLint location = glGetUniformLocation(shaderID_, key.c_str());
        it = uniforms_.emplace(std::move(key), UniformInfo{location, GL_NONE, 1})
                 .first;
    }

    const UniformInfo &info = it->second;
    if (info.location < 0) return -1;  // 未使用或被优化掉，GL 会忽略该调用

    if (info.type != GL_NONE) {
        if (std::find(allowed.begin(), allowed.end(), info.type) ==
            allowed.end()) {
            throw std::invalid_argument(
                "Uniform '" + std::string(name) + "' 的类型为 " +
                glTypeName(info.type) + "，不能按当前类型设置");
        }
        if (count > static_cast<std::size_t>(info.size)) {
            throw std::out_of_range("Uniform '" + std::string(name) +
                                    "' 的数组长度为 " +
                                    std::to_string(info.size) + "，写入数量为 " +
                                    std::to_string(count));
        }
    }
    return info.location;
}

void Shader::bindUniformBlock(std::string_view blockName, GLuint binding,
                              std::size_t byteSize) const {
    if (shaderID_ == 0) return;

    const std::string name(blockName);
    const GLuint index = glGetUniformBlockIndex(shaderID_, name.c_str());
    if (index == GL_INVALID_INDEX) return;

    GLint dataSize = 0;
    glGetActiveUniformBlockiv(shaderID_, index, GL_UNIFORM_BLOCK_DATA_SIZE,
                              &dataSize);
    if (static_cast<std::size_t>(dataSize) > byteSize) {
        throw std::invalid_argument(
            "Uniform block '" + name + "' 需要 " + std::to_string(dataSize) +
            " 字节，C++ 结构体仅 " + std::to_string(byteSize) + " 字节");
    }
    glUniformBlockBinding(shaderID_, index, binding);
}

void Shader::checkUniformBlockLayout(std::span<const BlockMember> members) const {
    if (shaderID_ == 0) return;

    std::vector<std::string> names;
    std::vector<const char *> pointers;
    names.reserve(members.size());
    pointers.reserve(members.size());
    for (const BlockMember &member : members) {
        names.emplace_back(member.name);
    }
    for (const std::string &name : names) {
        pointers.push_back(name.c_str());
    }

    std::vector<GLuint> indices(members.size(), GL_INVALID_INDEX);
    if (!members.empty()) {
        glGetUniformIndices(shaderID_, static_cast<GLsizei>(members.size()),
                            pointers.data(), indices.data());
    }

    for (std::size_t i = 0; i < members.size(); ++i) {
        if (indices[i] == GL_INVALID_INDEX) continue;  // 未使用的成员

        GLint offset = 0;
        glGetActiveUniformsiv(shaderID_, 1, &indices[i], GL_UNIFORM_OFFSET,
                              &offset);
        if (static_cast<std::size_t>(offset) != members[i].offset) {
            throw std::invalid_argument(
                "Uniform block 成员 '" + names[i] + "' 偏移不一致：GLSL std140 为 " +
                std::to_string(offset) + "，C++ 结构体为 " +
                std::to_string(members[i].offset));
        }
    }
}

void Shader::release() noexcept {
    if (shaderID_ != 0) {
        glDeleteProgram(shaderID_);
        shaderID_ = 0;
    }
    uniforms_.clear();
}

}  // namespace Sorender

namespace Sorender::detail {

GLuint compileShader(GLenum type, const PreprocessedShader &source) {
    const char *sourcePointer = source.source.c_str();
    const GLuint shader = glCreateShader(type);
    if (shader == 0) {
        throw std::runtime_error("Create shader failed");
    }
    glShaderSource(shader, 1, &sourcePointer, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) return shader;

    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length), '\0');
    glGetShaderInfoLog(shader, length, nullptr, log.data());
    glDeleteShader(shader);
    throw std::runtime_error("Shader compilation failed for " +
                             source.sourceNames.front() + ":\n" +
                             mapShaderLog(log, source));
}

}  // namespace Sorender::detail
