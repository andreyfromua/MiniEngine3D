#pragma once

// ============================================================
// GL RAII resource wrappers (§8.3)
//
// Move-only owners for the required GPU resource types.  Each
// wrapper releases its object in the destructor while the
// owning context is current.  These types are private backend
// adapters and never appear in any public engine signature.
// ============================================================

#include <string>
#include <utility>
#include <vector>

#if defined(MGL3D_PLATFORM_WEB)
#include <GLES3/gl3.h>
#elif defined(MGL3D_APPLE_SYSTEM_OPENGL)
#include <OpenGL/gl3.h>
#else
#include <glad/gl.h>
#endif

namespace mgl3d::detail {

// ---- Generic single-id owner -------------------------------
template <typename Policy>
class GlOwner {
public:
    GlOwner() = default;
    explicit GlOwner(GLuint id) noexcept : id_(id) {}
    ~GlOwner() { reset(); }

    GlOwner(const GlOwner&) = delete;
    GlOwner& operator=(const GlOwner&) = delete;

    GlOwner(GlOwner&& other) noexcept : id_(other.id_) { other.id_ = 0; }
    GlOwner& operator=(GlOwner&& other) noexcept {
        if (this != &other) {
            reset();
            id_ = other.id_;
            other.id_ = 0;
        }
        return *this;
    }

    [[nodiscard]] GLuint id() const noexcept { return id_; }
    [[nodiscard]] bool valid() const noexcept { return id_ != 0; }

    [[nodiscard]] GLuint release() noexcept {
        const GLuint id = id_;
        id_ = 0;
        return id;
    }

    void reset() noexcept {
        if (id_ != 0) {
            Policy::destroy(id_);
            id_ = 0;
        }
    }

protected:
    GLuint id_{0};
};

struct BufferPolicy {
    static void destroy(GLuint id) noexcept { glDeleteBuffers(1, &id); }
};
struct VertexArrayPolicy {
    static void destroy(GLuint id) noexcept { glDeleteVertexArrays(1, &id); }
};
struct TexturePolicy {
    static void destroy(GLuint id) noexcept { glDeleteTextures(1, &id); }
};
struct SamplerPolicy {
    static void destroy(GLuint id) noexcept { glDeleteSamplers(1, &id); }
};
struct FramebufferPolicy {
    static void destroy(GLuint id) noexcept { glDeleteFramebuffers(1, &id); }
};
struct RenderbufferPolicy {
    static void destroy(GLuint id) noexcept { glDeleteRenderbuffers(1, &id); }
};
struct ProgramPolicy {
    static void destroy(GLuint id) noexcept { glDeleteProgram(id); }
};

class GlBuffer final : public GlOwner<BufferPolicy> {
public:
    static GlBuffer create() {
        GLuint id = 0;
        glGenBuffers(1, &id);
        return GlBuffer(id);
    }
    using GlOwner::GlOwner;
};

class GlVertexArray final : public GlOwner<VertexArrayPolicy> {
public:
    static GlVertexArray create() {
        GLuint id = 0;
        glGenVertexArrays(1, &id);
        return GlVertexArray(id);
    }
    using GlOwner::GlOwner;
};

class GlTexture final : public GlOwner<TexturePolicy> {
public:
    static GlTexture create() {
        GLuint id = 0;
        glGenTextures(1, &id);
        return GlTexture(id);
    }
    using GlOwner::GlOwner;
};

class GlSampler final : public GlOwner<SamplerPolicy> {
public:
    static GlSampler create() {
        GLuint id = 0;
        glGenSamplers(1, &id);
        return GlSampler(id);
    }
    using GlOwner::GlOwner;
};

class GlFramebuffer final : public GlOwner<FramebufferPolicy> {
public:
    static GlFramebuffer create() {
        GLuint id = 0;
        glGenFramebuffers(1, &id);
        return GlFramebuffer(id);
    }
    using GlOwner::GlOwner;
};

class GlRenderbuffer final : public GlOwner<RenderbufferPolicy> {
public:
    static GlRenderbuffer create() {
        GLuint id = 0;
        glGenRenderbuffers(1, &id);
        return GlRenderbuffer(id);
    }
    using GlOwner::GlOwner;
};

// ---- ShaderProgram: compile + link with mapped diagnostics --
class GlProgram final : public GlOwner<ProgramPolicy> {
public:
    using GlOwner::GlOwner;

    struct BuildResult {
        bool ok{false};
        GLuint program{0};
        std::string log;
    };

    // Compile a vertex/fragment pair and link.  On failure returns the
    // info log so the caller can map it back to authored source lines.
    static BuildResult build(const char* vertex_src, const char* fragment_src) {
        BuildResult result;
        GLuint vs = 0;
        if (!compile(GL_VERTEX_SHADER, vertex_src, vs, result.log)) { return result; }
        GLuint fs = 0;
        if (!compile(GL_FRAGMENT_SHADER, fragment_src, fs, result.log)) {
            glDeleteShader(vs);
            return result;
        }
        const GLuint program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint linked = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (linked != GL_TRUE) {
            result.log = info_log(program, false);
            glDeleteProgram(program);
            return result;
        }
        result.ok = true;
        result.program = program;
        return result;
    }

private:
    static bool compile(GLenum type, const char* src, GLuint& out, std::string& log) {
        out = glCreateShader(type);
        if (out == 0) {
            // Null shader => WebGL context lost / not current; glShaderSource would
            // throw. Report as a compile failure instead of crashing.
            log = "glCreateShader returned 0 (WebGL context lost?)";
            return false;
        }
        glShaderSource(out, 1, &src, nullptr);
        glCompileShader(out);
        GLint ok = GL_FALSE;
        glGetShaderiv(out, GL_COMPILE_STATUS, &ok);
        if (ok == GL_TRUE) { return true; }
        log = info_log(out, true);
        glDeleteShader(out);
        out = 0;
        return false;
    }

    static std::string info_log(GLuint object, bool is_shader) {
        GLint length = 0;
        if (is_shader) {
            glGetShaderiv(object, GL_INFO_LOG_LENGTH, &length);
        } else {
            glGetProgramiv(object, GL_INFO_LOG_LENGTH, &length);
        }
        if (length <= 1) { return {}; }
        std::vector<char> buffer(static_cast<std::size_t>(length), '\0');
        if (is_shader) {
            glGetShaderInfoLog(object, length, nullptr, buffer.data());
        } else {
            glGetProgramInfoLog(object, length, nullptr, buffer.data());
        }
        return std::string(buffer.data());
    }
};

}  // namespace mgl3d::detail
