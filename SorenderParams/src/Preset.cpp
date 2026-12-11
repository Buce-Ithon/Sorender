#include "SorenderParams/Preset.h"

#include <charconv>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <vector>

namespace Sorender::params {
namespace {

std::string formatFloat(float value) {
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return std::string(buffer, result.ptr);
}

const char *typeTag(const ParamValue &value) {
    switch (value.index()) {
        case 0: return "f";
        case 1: return "i";
        case 2: return "b";
        case 3: return "v2";
        case 4: return "v3";
        default: return "v4";
    }
}

void appendValues(std::string &line, const ParamValue &value) {
    std::visit(
        [&](const auto &v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, float>) {
                line += formatFloat(v);
            } else if constexpr (std::is_same_v<T, int>) {
                line += std::to_string(v);
            } else if constexpr (std::is_same_v<T, bool>) {
                line += v ? "1" : "0";
            } else {
                for (int i = 0; i < static_cast<int>(v.length()); ++i) {
                    if (i > 0) line += ' ';
                    line += formatFloat(v[i]);
                }
            }
        },
        value);
}

std::vector<std::string> splitWords(const std::string &line) {
    std::istringstream in(line);
    std::vector<std::string> words;
    for (std::string word; in >> word;) words.push_back(word);
    return words;
}

float parseFloat(const std::string &word, std::size_t lineNumber) {
    float value = 0.0f;
    const char *begin = word.data();
    const char *end = word.data() + word.size();
    const auto result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        throw std::runtime_error("预设第 " + std::to_string(lineNumber) + " 行：无法解析数值 '" +
                                 word + "'");
    }
    return value;
}

ParamValue parseValue(const std::string &tag, const std::vector<std::string> &words,
                      std::size_t first, std::size_t lineNumber) {
    const auto need = [&](std::size_t count) {
        if (words.size() - first != count) {
            throw std::runtime_error("预设第 " + std::to_string(lineNumber) + " 行：类型 '" + tag +
                                     "' 需要 " + std::to_string(count) + " 个数值");
        }
    };

    if (tag == "f") {
        need(1);
        return parseFloat(words[first], lineNumber);
    }
    if (tag == "i") {
        need(1);
        int value = 0;
        const std::string &word = words[first];
        const auto result = std::from_chars(word.data(), word.data() + word.size(), value);
        if (result.ec != std::errc{} || result.ptr != word.data() + word.size()) {
            throw std::runtime_error("预设第 " + std::to_string(lineNumber) + " 行：无法解析整数 '" +
                                     word + "'");
        }
        return value;
    }
    if (tag == "b") {
        need(1);
        if (words[first] != "0" && words[first] != "1") {
            throw std::runtime_error("预设第 " + std::to_string(lineNumber) +
                                     " 行：布尔值只能是 0 或 1");
        }
        return words[first] == "1";
    }
    if (tag == "v2") {
        need(2);
        return glm::vec2(parseFloat(words[first], lineNumber),
                         parseFloat(words[first + 1], lineNumber));
    }
    if (tag == "v3") {
        need(3);
        return glm::vec3(parseFloat(words[first], lineNumber),
                         parseFloat(words[first + 1], lineNumber),
                         parseFloat(words[first + 2], lineNumber));
    }
    if (tag == "v4") {
        need(4);
        return glm::vec4(parseFloat(words[first], lineNumber),
                         parseFloat(words[first + 1], lineNumber),
                         parseFloat(words[first + 2], lineNumber),
                         parseFloat(words[first + 3], lineNumber));
    }
    throw std::runtime_error("预设第 " + std::to_string(lineNumber) + " 行：未知的类型 '" + tag +
                             "'");
}

}  // namespace

Preset capturePreset(const ParameterSet &set, std::string name) {
    return Preset{std::move(name), set.snapshot()};
}

std::vector<std::string> applyPreset(ParameterSet &set, const Preset &preset) {
    return set.apply(preset.values);
}

std::string toText(const Preset &preset) {
    std::string text = "# SorenderParams 预设\n";
    text += "name " + preset.name + "\n";
    for (const auto &[name, value] : preset.values) {
        std::string line = name + " " + typeTag(value);
        std::string values;
        appendValues(values, value);
        line += ' ';
        line += values;
        text += line + "\n";
    }
    return text;
}

Preset fromText(std::string_view text) {
    Preset preset;
    bool hasName = false;

    std::size_t lineNumber = 0;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = text.find('\n', start);
        std::string line(text.substr(start, end == std::string_view::npos ? end : end - start));
        start = end == std::string_view::npos ? text.size() + 1 : end + 1;
        ++lineNumber;

        // 去掉回车（Windows 换行）与首尾空白
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const std::vector<std::string> words = splitWords(line);
        if (words.empty() || words[0][0] == '#') continue;

        if (words[0] == "name") {
            if (hasName) {
                throw std::runtime_error("预设第 " + std::to_string(lineNumber) + " 行：重复的 name");
            }
            // 名称可以包含空格，取 "name " 之后的全部内容
            const std::size_t prefix = line.find("name");
            preset.name = line.size() > prefix + 4 ? line.substr(prefix + 5) : std::string();
            hasName = true;
            continue;
        }

        if (words.size() < 3) {
            throw std::runtime_error("预设第 " + std::to_string(lineNumber) +
                                     " 行：格式应为 <参数名> <类型> <值...>");
        }
        if (preset.values.contains(words[0])) {
            throw std::runtime_error("预设第 " + std::to_string(lineNumber) + " 行：参数 '" +
                                     words[0] + "' 重复");
        }
        preset.values.emplace(words[0], parseValue(words[1], words, 2, lineNumber));
    }
    return preset;
}

void saveFile(const Preset &preset, const std::filesystem::path &path) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("无法写入预设文件: " + path.string());
    }
    out << toText(preset);
}

Preset loadFile(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("无法读取预设文件: " + path.string());
    }
    std::ostringstream content;
    content << in.rdbuf();
    return fromText(content.str());
}

}  // namespace Sorender::params
