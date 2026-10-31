#pragma once

// ============================================================
// ShaderPreprocessor — portable GLSL preprocessing (§8.4)
//
// Expands project-owned #include directives, injects the
// desktop/browser version + precision prologue and feature
// defines, generates a stable source/expanded-line mapping,
// and reports recursive/missing-include diagnostics.  It is
// pure CPU logic with no OpenGL dependency.
// ============================================================

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <mgl3d/render.hpp>

namespace mgl3d::detail {

struct PreprocessLineRef {
    std::string source_file;
    int line{0};
};

struct PreprocessResult {
    bool ok{false};
    std::string source;
    std::vector<PreprocessLineRef> line_map;  // one entry per output line
    std::vector<ShaderDiagnostic> diagnostics;

    // Translate a GLSL compile-error line number (1-based) back to the
    // authored source file/line for actionable diagnostics.
    [[nodiscard]] PreprocessLineRef map_line(int output_line) const;
};

class ShaderPreprocessor {
public:
    // Register a named virtual source (engine/application shader package body).
    void set_source(const std::string& name, std::string source);
    [[nodiscard]] bool has_source(const std::string& name) const;
    void clear();

    // Register an engine-wide #define emitted into every processed shader (after
    // the platform prologue, before per-call variant defines). Lets C++ own a
    // single authoritative value for constants the GLSL must agree on (e.g.
    // MGL3D_MAX_SHADOWS). Re-setting the same name overwrites it.
    void set_global_define(std::string name, std::string value);

    // Expand `entry_name`, prepend the platform prologue and feature defines.
    [[nodiscard]] PreprocessResult process(
        const std::string& entry_name,
        ShaderStage stage,
        const std::vector<std::pair<std::string, std::string>>& defines,
        bool web
    ) const;

private:
    std::unordered_map<std::string, std::string> sources_;
    std::vector<std::pair<std::string, std::string>> global_defines_;
};

}  // namespace mgl3d::detail
