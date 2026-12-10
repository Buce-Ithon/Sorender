#include "core/ShaderPreprocessor.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "core/file_utils.h"

namespace fs = std::filesystem;

namespace Sorender::detail {
namespace {

std::string_view trimLeft(std::string_view text) {
    while (!text.empty() &&
           std::isspace(static_cast<unsigned char>(text.front()))) {
        text.remove_prefix(1);
    }
    return text;
}

// 解析 `#include "name"`，不是 include 指令时返回空
std::optional<std::string_view> parseInclude(std::string_view line) {
    line = trimLeft(line);
    if (!line.starts_with('#')) return std::nullopt;
    line = trimLeft(line.substr(1));
    if (!line.starts_with("include")) return std::nullopt;
    line = trimLeft(line.substr(std::string_view("include").size()));
    if (line.empty() || line.front() != '"') return std::nullopt;
    line.remove_prefix(1);
    const auto end = line.find('"');
    if (end == std::string_view::npos) return std::nullopt;
    return line.substr(0, end);
}

bool isVersionLine(std::string_view line) {
    return trimLeft(line).starts_with("#version");
}

std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        const auto end = text.find('\n');
        lines.push_back(text.substr(0, end));
        if (end == std::string_view::npos) break;
        text.remove_prefix(end + 1);
    }
    return lines;
}

std::string normalizedName(const fs::path &path) {
    return path.lexically_normal().string();
}

class Preprocessor {
public:
    explicit Preprocessor(const std::vector<std::string> &defines)
        : defines_(defines) {}

    PreprocessedShader run(const fs::path &root) {
        included_.insert(normalizedName(root));
        expand(root, true);
        return std::move(result_);
    }

private:
    void expand(const fs::path &path, bool isRoot) {
        const std::size_t id = result_.sourceNames.size();
        result_.sourceNames.push_back(normalizedName(path));

        const std::string text = io::readTextFile(path.string());
        const auto lines = splitLines(text);
        const bool hasVersion =
            std::any_of(lines.begin(), lines.end(), isVersionLine);

        // #version 必须是第一条有效指令，所以根文件中 #line 只能出现在它之后
        if (!isRoot) emitLine("#line 1 " + std::to_string(id));
        if (isRoot && !hasVersion) emitDefines(id, 1);

        for (std::size_t i = 0; i < lines.size(); ++i) {
            const std::size_t number = i + 1;
            if (const auto name = parseInclude(lines[i])) {
                includeFile(path, *name, number, id);
            } else {
                emitLine(std::string(lines[i]));
                if (isRoot && isVersionLine(lines[i])) {
                    emitDefines(id, number + 1);
                }
            }
        }
    }

    void includeFile(const fs::path &from, std::string_view name,
                     std::size_t line, std::size_t id) {
        const fs::path target =
            (from.parent_path() / std::string(name)).lexically_normal();
        if (!fs::exists(target)) {
            throw std::runtime_error("Shader include not found: " +
                                     target.string() + " (included from " +
                                     from.string() + ":" +
                                     std::to_string(line) + ")");
        }
        if (included_.insert(target.string()).second) {
            expand(target, false);
        }
        // 恢复当前文件的行号：包含指令那一行被移除，下一行即 line + 1
        emitLine("#line " + std::to_string(line + 1) + " " +
                 std::to_string(id));
    }

    void emitDefines(std::size_t id, std::size_t nextLine) {
        for (const std::string &define : defines_) {
            emitLine("#define " + define);
        }
        if (!defines_.empty()) {
            emitLine("#line " + std::to_string(nextLine) + " " +
                     std::to_string(id));
        }
    }

    void emitLine(const std::string &line) {
        result_.source += line;
        result_.source += '\n';
    }

    const std::vector<std::string> &defines_;
    std::unordered_set<std::string> included_;
    PreprocessedShader result_;
};

}  // namespace

PreprocessedShader preprocessShader(const fs::path &path,
                                    const std::vector<std::string> &defines) {
    return Preprocessor(defines).run(path);
}

std::string mapShaderLog(const std::string &log,
                         const PreprocessedShader &shader) {
    // 兼容 "0(12) : error" (NVIDIA/AMD) 与 "ERROR: 0:12: ..." (Mesa) 两种格式
    static const std::regex pattern(
        R"(^(\s*(?:ERROR|WARNING): )?(\d+)(?:\((\d+)\)|:(\d+)(?:\(\d+\))?))");

    std::istringstream in(log);
    std::string line;
    std::string mapped;
    while (std::getline(in, line)) {
        std::smatch match;
        if (std::regex_search(line, match, pattern)) {
            const std::size_t id = std::stoul(match[2].str());
            if (id < shader.sourceNames.size()) {
                const std::string lineNumber =
                    match[3].matched ? match[3].str() : match[4].str();
                mapped += match[1].str() + shader.sourceNames[id] + ":" +
                          lineNumber + line.substr(match.length(0));
                mapped += '\n';
                continue;
            }
        }
        mapped += line;
        mapped += '\n';
    }
    return mapped;
}

}  // namespace Sorender::detail
