#include "render/shader_preprocessor.hpp"

#include <sstream>

namespace mgl3d::detail {
namespace {

// Split a source blob into lines without trailing newlines.
std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::string current;
    for (const char ch : text) {
        if (ch == '\n') {
            lines.push_back(current);
            current.clear();
        } else if (ch != '\r') {
            current.push_back(ch);
        }
    }
    lines.push_back(current);
    return lines;
}

std::string trim_left(const std::string& s) {
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) { ++i; }
    return s.substr(i);
}

// Parse an `#include "name"` directive; returns the include target or "".
std::string parse_include(const std::string& line) {
    const std::string trimmed = trim_left(line);
    constexpr const char* kDirective = "#include";
    if (trimmed.rfind(kDirective, 0) != 0) { return {}; }
    const std::size_t first_quote = trimmed.find('"');
    if (first_quote == std::string::npos) { return {}; }
    const std::size_t second_quote = trimmed.find('"', first_quote + 1);
    if (second_quote == std::string::npos) { return {}; }
    return trimmed.substr(first_quote + 1, second_quote - first_quote - 1);
}

}  // namespace

PreprocessLineRef PreprocessResult::map_line(const int output_line) const {
    const int index = output_line - 1;
    if (index < 0 || static_cast<std::size_t>(index) >= line_map.size()) { return {}; }
    return line_map[static_cast<std::size_t>(index)];
}

void ShaderPreprocessor::set_source(const std::string& name, std::string source) {
    sources_[name] = std::move(source);
}

bool ShaderPreprocessor::has_source(const std::string& name) const {
    return sources_.find(name) != sources_.end();
}

void ShaderPreprocessor::clear() { sources_.clear(); }

void ShaderPreprocessor::set_global_define(std::string name, std::string value) {
    for (auto& [n, v] : global_defines_) {
        if (n == name) { v = std::move(value); return; }
    }
    global_defines_.emplace_back(std::move(name), std::move(value));
}

PreprocessResult ShaderPreprocessor::process(
    const std::string& entry_name,
    const ShaderStage stage,
    const std::vector<std::pair<std::string, std::string>>& defines,
    const bool web
) const {
    PreprocessResult result;

    const auto emit = [&result](const std::string& text, const std::string& file, int line) {
        result.source += text;
        result.source += '\n';
        result.line_map.push_back({file, line});
    };

    // ---- Platform prologue (§8.4) --------------------------
    if (web) {
        emit("#version 300 es", "<prologue>", 1);
        if (stage == ShaderStage::Fragment) {
            emit("precision highp float;", "<prologue>", 2);
            emit("precision highp int;", "<prologue>", 3);
            // GLSL ES 3.00 fragment shaders have no default precision for array
            // samplers, so the shadow-map atlas (sampler2DArray) needs one or the
            // shader fails to compile on WebGL2. Harmless when the type is unused.
            emit("precision highp sampler2DArray;", "<prologue>", 4);
        }
        emit("#define MGL3D_WEB 1", "<prologue>", 4);
    } else {
        emit("#version 330 core", "<prologue>", 1);
        emit("#define MGL3D_WEB 0", "<prologue>", 2);
    }
    emit(stage == ShaderStage::Vertex ? "#define MGL3D_VERTEX_STAGE 1"
                                      : "#define MGL3D_FRAGMENT_STAGE 1",
         "<prologue>", 5);

    // ---- Engine-wide defines (single authoritative values from C++) --------
    for (const auto& [name, value] : global_defines_) {
        emit("#define " + name + " " + value, "<engine>", 0);
    }

    // ---- Variant / feature defines -------------------------
    for (const auto& [name, value] : defines) {
        emit("#define " + name + " " + value, "<defines>", 0);
    }

    // ---- Recursive include expansion -----------------------
    std::vector<std::string> include_stack;

    // Recursive lambda via std::function-free trampoline.
    struct Expander {
        const ShaderPreprocessor& pre;
        PreprocessResult& result;
        std::vector<std::string>& stack;

        bool expand(const std::string& name) {
            const auto it = pre.sources_.find(name);
            if (it == pre.sources_.end()) {
                result.diagnostics.push_back(
                    {"Shader include not found: '" + name + "'", name, 0, 0});
                return false;
            }
            // Recursion / cycle detection.
            for (const std::string& s : stack) {
                if (s == name) {
                    result.diagnostics.push_back(
                        {"Recursive shader include detected: '" + name + "'", name, 0, 0});
                    return false;
                }
            }
            stack.push_back(name);
            const std::vector<std::string> lines = split_lines(it->second);
            int line_no = 0;
            for (const std::string& line : lines) {
                ++line_no;
                const std::string include_target = parse_include(line);
                if (!include_target.empty()) {
                    if (!expand(include_target)) {
                        stack.pop_back();
                        return false;
                    }
                } else {
                    result.source += line;
                    result.source += '\n';
                    result.line_map.push_back({name, line_no});
                }
            }
            stack.pop_back();
            return true;
        }
    };

    Expander expander{*this, result, include_stack};
    result.ok = expander.expand(entry_name);
    if (!result.ok) { result.source.clear(); }
    return result;
}

}  // namespace mgl3d::detail
