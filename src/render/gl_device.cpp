#include "render/gl_device.hpp"

#include <string>

#include "render/deferred_delete.hpp"
#include "render/gl_resources.hpp"

namespace mgl3d::detail {
namespace {

int get_int(GLenum pname, int fallback) {
    GLint value = fallback;
    glGetIntegerv(pname, &value);
    if (value <= 0) { return fallback; }
    return static_cast<int>(value);
}

bool has_extension(const char* name) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto* ext = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
        if (ext != nullptr && std::string(ext) == name) { return true; }
    }
    return false;
}

}  // namespace

void detect_capabilities(CapabilityReport& report) {
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    report.api_name = version != nullptr ? std::string(version) : std::string("unknown");

    report.gl_major = get_int(GL_MAJOR_VERSION, 3);
    report.gl_minor = get_int(GL_MINOR_VERSION, 3);
    report.max_texture_size = get_int(GL_MAX_TEXTURE_SIZE, 2048);
    report.max_uniform_block_size = get_int(GL_MAX_UNIFORM_BLOCK_SIZE, 16384);

    report.anisotropy = has_extension("GL_EXT_texture_filter_anisotropic");
    report.compressed_textures =
        has_extension("GL_EXT_texture_compression_s3tc")
        || has_extension("WEBGL_compressed_texture_s3tc")
        || has_extension("GL_KHR_texture_compression_astc_ldr");

    // Portable Baseline structural limits (§18.1) — fixed, not driver-tunable.
    report.max_offscreen_views = 2;
    report.max_linked_programs = 256;
    report.max_joints = 128;
    report.max_joint_influences = 4;
    report.max_local_lights = 4;
    report.depth_texture_sampling = true;
}

bool gl_resource_self_check() {
    bool ok = true;
    {
        GlBuffer buffer = GlBuffer::create();
        GlVertexArray vao = GlVertexArray::create();
        GlTexture texture = GlTexture::create();
        GlSampler sampler = GlSampler::create();
        GlFramebuffer framebuffer = GlFramebuffer::create();
        GlRenderbuffer renderbuffer = GlRenderbuffer::create();
        ok = buffer.valid() && vao.valid() && texture.valid() && sampler.valid()
            && framebuffer.valid() && renderbuffer.valid();
        // RAII destructors release every object as the scope exits.
    }

    // Exercise the deferred-deletion queue with a real GL deleter.
    DeferredDeleteQueue queue([](unsigned int id) {
        GLuint gl_id = id;
        glDeleteBuffers(1, &gl_id);
    });
    GLuint scratch = 0;
    glGenBuffers(1, &scratch);
    queue.enqueue(scratch);
    queue.flush();
    return ok;
}

}  // namespace mgl3d::detail
