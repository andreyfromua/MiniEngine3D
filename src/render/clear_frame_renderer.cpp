#include "render/clear_frame_renderer.hpp"

#include <array>
#include <cmath>
#include <string>
#include <vector>

#if defined(MGL3D_PLATFORM_WEB)
#include <GLES3/gl3.h>
#elif defined(MGL3D_APPLE_SYSTEM_OPENGL)
#include <OpenGL/gl3.h>
#else
#include <glad/gl.h>
#endif

namespace mgl3d::detail {
namespace {

#if defined(MGL3D_PLATFORM_WEB)
constexpr const char* vertex_source = R"(#version 300 es
layout(location = 0) in vec3 aPosition;
uniform mat4 uMVP;
void main() {
    gl_Position = uMVP * vec4(aPosition, 1.0);
}
)";

constexpr const char* fragment_source = R"(#version 300 es
precision mediump float;
uniform vec4 uColor;
out vec4 fragmentColor;
void main() {
    fragmentColor = uColor;
}
)";
#else
constexpr const char* vertex_source = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
uniform mat4 uMVP;
void main() {
    gl_Position = uMVP * vec4(aPosition, 1.0);
}
)";

constexpr const char* fragment_source = R"(#version 330 core
uniform vec4 uColor;
out vec4 fragmentColor;
void main() {
    fragmentColor = uColor;
}
)";
#endif

std::string shader_log(const unsigned int shader) {
    int length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    if (length <= 1) {
        return {};
    }
    std::vector<char> buffer(static_cast<std::size_t>(length), '\0');
    glGetShaderInfoLog(shader, length, nullptr, buffer.data());
    return std::string(buffer.data());
}

std::string program_log(const unsigned int program) {
    int length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    if (length <= 1) {
        return {};
    }
    std::vector<char> buffer(static_cast<std::size_t>(length), '\0');
    glGetProgramInfoLog(program, length, nullptr, buffer.data());
    return std::string(buffer.data());
}

Status compile_shader(
    const unsigned int type,
    const char* source,
    unsigned int& shader,
    Logger& logger
) {
    shader = glCreateShader(type);
    if (shader == 0) {
        // WebGL hands back a null shader when the drawing context is lost or was
        // never made current; glShaderSource would then throw a raw TypeError. Fail
        // cleanly instead so the loss is reported, not crashed on.
        const std::string message = "glCreateShader returned 0 (WebGL context lost?)";
        logger.write({LogLevel::error, "renderer.shader", message});
        return Status::failure(StatusCode::shader_compilation_failed, message);
    }
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    int compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) {
        return Status::success();
    }

    const std::string message = shader_log(shader);
    logger.write({LogLevel::error, "renderer.shader", message});
    glDeleteShader(shader);
    shader = 0;
    return Status::failure(StatusCode::shader_compilation_failed, message);
}

}  // namespace

ClearFrameRenderer::~ClearFrameRenderer() {
    shutdown();
}

Status ClearFrameRenderer::initialize(
    const ClearColor& clear_color,
    const int viewport_width,
    const int viewport_height,
    Logger& logger
) {
    clear_color_ = clear_color;
    viewport_width_ = viewport_width;
    viewport_height_ = viewport_height;

    unsigned int vertex_shader = 0;
    Status status = compile_shader(GL_VERTEX_SHADER, vertex_source, vertex_shader, logger);
    if (!status) {
        return status;
    }

    unsigned int fragment_shader = 0;
    status = compile_shader(GL_FRAGMENT_SHADER, fragment_source, fragment_shader, logger);
    if (!status) {
        glDeleteShader(vertex_shader);
        return status;
    }

    program_ = glCreateProgram();
    glAttachShader(program_, vertex_shader);
    glAttachShader(program_, fragment_shader);
    glLinkProgram(program_);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);

    int linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        const std::string message = program_log(program_);
        logger.write({LogLevel::error, "renderer.program", message});
        shutdown();
        return Status::failure(StatusCode::shader_compilation_failed, message);
    }

    // Triangle in world space: lies flat at y=0, one metre across, apex at (0,1,0).
    constexpr std::array<float, 9> vertices{
        -0.5F, 0.0F, 0.0F,
         0.5F, 0.0F, 0.0F,
         0.0F, 1.0F, 0.0F,
    };

    glGenVertexArrays(1, &vertex_array_);
    glBindVertexArray(vertex_array_);
    glGenBuffers(1, &vertex_buffer_);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(sizeof(vertices)),
        vertices.data(),
        GL_STATIC_DRAW
    );
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * static_cast<int>(sizeof(float)), nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    color_uniform_ = glGetUniformLocation(program_, "uColor");
    if (color_uniform_ < 0) {
        shutdown();
        return Status::failure(
            StatusCode::graphics_initialization_failed,
            "Portable smoke shader is missing uColor"
        );
    }

    mvp_uniform_ = glGetUniformLocation(program_, "uMVP");
    if (mvp_uniform_ < 0) {
        shutdown();
        return Status::failure(
            StatusCode::graphics_initialization_failed,
            "Portable smoke shader is missing uMVP"
        );
    }

    // Ground grid: ±10 units on the XZ plane (y = 0), 1-unit spacing.
    {
        constexpr int k_half = 10;
        std::vector<float> grid_verts;
        grid_verts.reserve(static_cast<std::size_t>((2 * k_half + 1) * 4 * 3));
        for (int i = -k_half; i <= k_half; ++i) {
            const float fi = static_cast<float>(i);
            // Line along X (Z = fi)
            grid_verts.push_back(static_cast<float>(-k_half)); grid_verts.push_back(0.f); grid_verts.push_back(fi);
            grid_verts.push_back(static_cast<float>( k_half)); grid_verts.push_back(0.f); grid_verts.push_back(fi);
            // Line along Z (X = fi)
            grid_verts.push_back(fi); grid_verts.push_back(0.f); grid_verts.push_back(static_cast<float>(-k_half));
            grid_verts.push_back(fi); grid_verts.push_back(0.f); grid_verts.push_back(static_cast<float>( k_half));
        }
        grid_vertex_count_ = static_cast<int>(grid_verts.size() / 3);

        glGenVertexArrays(1, &grid_vertex_array_);
        glBindVertexArray(grid_vertex_array_);
        glGenBuffers(1, &grid_vertex_buffer_);
        glBindBuffer(GL_ARRAY_BUFFER, grid_vertex_buffer_);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(grid_verts.size() * sizeof(float)),
            grid_verts.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * static_cast<int>(sizeof(float)), nullptr);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);
    }

    // Coordinate axes: X (red), Y (green), Z (blue), ±10 units from origin.
    {
        constexpr float k_len = 10.0f;
        constexpr std::array<float, 18> axis_verts{
            // X axis
            -k_len, 0.0f, 0.0f,   k_len, 0.0f, 0.0f,
            // Y axis
            0.0f, -k_len, 0.0f,   0.0f,  k_len, 0.0f,
            // Z axis
            0.0f, 0.0f, -k_len,   0.0f,  0.0f,  k_len,
        };

        glGenVertexArrays(1, &axis_vertex_array_);
        glBindVertexArray(axis_vertex_array_);
        glGenBuffers(1, &axis_vertex_buffer_);
        glBindBuffer(GL_ARRAY_BUFFER, axis_vertex_buffer_);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(sizeof(axis_verts)),
            axis_verts.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * static_cast<int>(sizeof(float)), nullptr);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);
    }

    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const std::string message = std::string("Portable shader pipeline ready; API: ")
        + (version != nullptr ? version : "unknown");
    logger.write({LogLevel::info, "renderer", message});
    return Status::success();
}

void ClearFrameRenderer::render(const double elapsed_seconds, const Mat4& view_proj, const bool show_fallback_triangle) noexcept {
    const float pulse = 0.5F + 0.5F * static_cast<float>(std::sin(elapsed_seconds * 1.5));

    glViewport(0, 0, viewport_width_, viewport_height_);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilMask(0xFF);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glClearColor(clear_color_.red, clear_color_.green, clear_color_.blue, clear_color_.alpha);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);

    glUseProgram(program_);
    // Mat4 is column-major with Vec4 columns[4]; pass its raw floats directly.
    glUniformMatrix4fv(mvp_uniform_, 1, GL_FALSE,
        reinterpret_cast<const float*>(&view_proj));

    // Ground grid (dark grey lines on XZ plane)
    glUniform4f(color_uniform_, 0.32F, 0.32F, 0.32F, 1.0F);
    glBindVertexArray(grid_vertex_array_);
    glDrawArrays(GL_LINES, 0, grid_vertex_count_);

    // Coordinate axes — each axis drawn separately with its own color
    glBindVertexArray(axis_vertex_array_);
    glUniform4f(color_uniform_, 0.85F, 0.15F, 0.15F, 1.0F);  // X — red
    glDrawArrays(GL_LINES, 0, 2);
    glUniform4f(color_uniform_, 0.15F, 0.75F, 0.15F, 1.0F);  // Y — green
    glDrawArrays(GL_LINES, 2, 2);
    glUniform4f(color_uniform_, 0.15F, 0.35F, 0.90F, 1.0F);  // Z — blue
    glDrawArrays(GL_LINES, 4, 2);

    // Animated triangle — only shown when no model geometry is being rendered
    if (show_fallback_triangle) {
        glUniform4f(color_uniform_, 0.15F + 0.25F * pulse, 0.65F, 0.95F - 0.2F * pulse, 1.0F);
        glBindVertexArray(vertex_array_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
}

void ClearFrameRenderer::shutdown() noexcept {
    if (axis_vertex_buffer_ != 0) {
        glDeleteBuffers(1, &axis_vertex_buffer_);
        axis_vertex_buffer_ = 0;
    }
    if (axis_vertex_array_ != 0) {
        glDeleteVertexArrays(1, &axis_vertex_array_);
        axis_vertex_array_ = 0;
    }
    if (grid_vertex_buffer_ != 0) {
        glDeleteBuffers(1, &grid_vertex_buffer_);
        grid_vertex_buffer_ = 0;
    }
    if (grid_vertex_array_ != 0) {
        glDeleteVertexArrays(1, &grid_vertex_array_);
        grid_vertex_array_ = 0;
    }
    if (vertex_buffer_ != 0) {
        glDeleteBuffers(1, &vertex_buffer_);
        vertex_buffer_ = 0;
    }
    if (vertex_array_ != 0) {
        glDeleteVertexArrays(1, &vertex_array_);
        vertex_array_ = 0;
    }
    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
    color_uniform_ = -1;
    mvp_uniform_ = -1;
    grid_vertex_count_ = 0;
}

unsigned int ClearFrameRenderer::live_resource_count() const noexcept {
    unsigned int count = 0;
    count += program_ != 0 ? 1U : 0U;
    count += vertex_array_ != 0 ? 1U : 0U;
    count += vertex_buffer_ != 0 ? 1U : 0U;
    count += grid_vertex_array_ != 0 ? 1U : 0U;
    count += grid_vertex_buffer_ != 0 ? 1U : 0U;
    count += axis_vertex_array_ != 0 ? 1U : 0U;
    count += axis_vertex_buffer_ != 0 ? 1U : 0U;
    return count;
}

}  // namespace mgl3d::detail
