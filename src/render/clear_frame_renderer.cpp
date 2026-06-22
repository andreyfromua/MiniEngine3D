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
constexpr const char* vertex_source = R"(
#version 300 es
layout(location = 0) in vec2 aPosition;
void main() {
    gl_Position = vec4(aPosition, 0.0, 1.0);
}
)";

constexpr const char* fragment_source = R"(
#version 300 es
precision mediump float;
uniform vec4 uColor;
out vec4 fragmentColor;
void main() {
    fragmentColor = uColor;
}
)";
#else
constexpr const char* vertex_source = R"(
#version 330 core
layout(location = 0) in vec2 aPosition;
void main() {
    gl_Position = vec4(aPosition, 0.0, 1.0);
}
)";

constexpr const char* fragment_source = R"(
#version 330 core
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

    constexpr std::array<float, 6> vertices{
        -0.55F, -0.45F,
        0.55F, -0.45F,
        0.0F, 0.55F,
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
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * static_cast<int>(sizeof(float)), nullptr);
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

    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const std::string message = std::string("Portable shader pipeline ready; API: ")
        + (version != nullptr ? version : "unknown");
    logger.write({LogLevel::info, "renderer", message});
    return Status::success();
}

void ClearFrameRenderer::render(const double elapsed_seconds) noexcept {
    const float pulse = 0.5F + 0.5F * static_cast<float>(std::sin(elapsed_seconds * 1.5));

    glViewport(0, 0, viewport_width_, viewport_height_);
    glClearColor(clear_color_.red, clear_color_.green, clear_color_.blue, clear_color_.alpha);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glUseProgram(program_);
    glUniform4f(color_uniform_, 0.15F + 0.25F * pulse, 0.65F, 0.95F - 0.2F * pulse, 1.0F);
    glBindVertexArray(vertex_array_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
}

void ClearFrameRenderer::shutdown() noexcept {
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
}

unsigned int ClearFrameRenderer::live_resource_count() const noexcept {
    unsigned int count = 0;
    count += program_ != 0 ? 1U : 0U;
    count += vertex_array_ != 0 ? 1U : 0U;
    count += vertex_buffer_ != 0 ? 1U : 0U;
    return count;
}

}  // namespace mgl3d::detail
