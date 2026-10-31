// ============================================================
// glb_loader.cpp — cgltf + stb_image GLB loading (E3, §10.2)
//
// Defines CGLTF_IMPLEMENTATION and STB_IMAGE_IMPLEMENTATION
// exactly once.  All cgltf and stb types are private to this
// translation unit.
// ============================================================

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include <stb_image.h>

#include <webp/decode.h>  // WebP decoding (stb_image cannot read WebP)

#include "glb_loader.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <mgl3d/math.hpp>
#include <mgl3d/render.hpp>

#if defined(MGL3D_PLATFORM_WEB)
#include "platform/web_env.hpp"  // web_is_mobile()
#endif

namespace mgl3d::detail {
namespace {

// -------------------------------------------------------
// Helpers: cgltf accessor reads
// -------------------------------------------------------

bool read_float3(const cgltf_accessor* acc, std::size_t idx, float out[3]) {
    return cgltf_accessor_read_float(acc, idx, out, 3) != 0;
}

bool read_float4(const cgltf_accessor* acc, std::size_t idx, float out[4]) {
    return cgltf_accessor_read_float(acc, idx, out, 4) != 0;
}

bool read_float2(const cgltf_accessor* acc, std::size_t idx, float out[2]) {
    return cgltf_accessor_read_float(acc, idx, out, 2) != 0;
}

bool read_uint(const cgltf_accessor* acc, std::size_t idx, std::uint32_t& out) {
    cgltf_uint v = 0;
    if (cgltf_accessor_read_uint(acc, idx, &v, 1) == 0) { return false; }
    out = static_cast<std::uint32_t>(v);
    return true;
}

// -------------------------------------------------------
// Map cgltf texture/sampler to engine types
// -------------------------------------------------------

TextureWrap wrap_mode(cgltf_int w) {
    switch (w) {
        case 33071: return TextureWrap::ClampToEdge;
        case 33648: return TextureWrap::MirroredRepeat;
        default:    return TextureWrap::Repeat;
    }
}

TextureFilter filter_mode(cgltf_int min_f) {
    switch (min_f) {
        case 9728: case 9984: return TextureFilter::Nearest;
        case 9729: case 9985: return TextureFilter::Linear;
        default:              return TextureFilter::Trilinear;
    }
}

// -------------------------------------------------------
// Load one image from a cgltf_image buffer view
// -------------------------------------------------------

struct DecodedImage {
    int width{0}, height{0}, channels{0};
    std::vector<std::uint8_t> pixels;
    bool ok{false};
};

// Extract the `source` image index from an EXT_texture_webp extension's raw JSON
// (`{"source":N}`). Returns -1 if absent. Kept minimal to avoid a JSON include.
int webp_extension_source(const char* json) noexcept {
    if (!json) { return -1; }
    const std::string_view s(json);
    std::size_t pos = s.find("\"source\"");
    if (pos == std::string_view::npos) { return -1; }
    pos = s.find(':', pos);
    if (pos == std::string_view::npos) { return -1; }
    ++pos;
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t')) { ++pos; }
    int value = 0;
    bool any = false;
    while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
        value = value * 10 + (s[pos] - '0');
        ++pos;
        any = true;
    }
    return any ? value : -1;
}

#if defined(MGL3D_PLATFORM_WEB)
// Halve an RGBA8 image with a 2x2 box filter (one mip step).
void box_halve_rgba(DecodedImage& im) noexcept {
    const int nw = std::max(1, im.width / 2);
    const int nh = std::max(1, im.height / 2);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(nw) * static_cast<std::size_t>(nh) * 4);
    for (int y = 0; y < nh; ++y) {
        const int sy0 = std::min(y * 2, im.height - 1);
        const int sy1 = std::min(sy0 + 1, im.height - 1);
        for (int x = 0; x < nw; ++x) {
            const int sx0 = std::min(x * 2, im.width - 1);
            const int sx1 = std::min(sx0 + 1, im.width - 1);
            for (int ch = 0; ch < 4; ++ch) {
                const auto at = [&](int px, int py) -> int {
                    const std::size_t idx =
                        ((static_cast<std::size_t>(py) * static_cast<std::size_t>(im.width)
                          + static_cast<std::size_t>(px)) * 4)
                        + static_cast<std::size_t>(ch);
                    return im.pixels[idx];
                };
                const std::size_t oidx =
                    ((static_cast<std::size_t>(y) * static_cast<std::size_t>(nw)
                      + static_cast<std::size_t>(x)) * 4)
                    + static_cast<std::size_t>(ch);
                out[oidx] =
                    static_cast<std::uint8_t>((at(sx0, sy0) + at(sx1, sy0) + at(sx0, sy1) + at(sx1, sy1) + 2) / 4);
            }
        }
    }
    im.width = nw;
    im.height = nh;
    im.pixels = std::move(out);
}

// Cap the largest texture dimension on web. 2K textures decode to ~16 MB each of
// RGBA (plus mips); a few of them exhaust the GPU memory of low-end mobile WebGL2
// contexts, which then lose the context (surfacing as null shaders / a lost-context
// event). Halving to <=1024 cuts texture memory ~4x. Native builds are untouched.
void cap_image_dimension(DecodedImage& im, int max_dim) noexcept {
    if (!web_is_mobile()) { return; }  // desktop browsers keep full-resolution textures
    while (im.ok && im.width > 1 && im.height > 1
           && (im.width > max_dim || im.height > max_dim)) {
        box_halve_rgba(im);
    }
}
#endif

DecodedImage decode_image(const cgltf_image* img, const cgltf_data* /*data*/) {
    DecodedImage result;
    const cgltf_buffer_view* bv = img->buffer_view;
    if (!bv || !bv->buffer || !bv->buffer->data) { return result; }

    const auto* src = static_cast<const stbi_uc*>(bv->buffer->data) + bv->offset;
    const int len = static_cast<int>(bv->size);

    // WebP (EXT_texture_webp or a raw WebP payload) — stb_image cannot decode it,
    // so route it through libwebp. Detected by mime type or the RIFF/WEBP magic.
    const bool is_webp =
        (img->mime_type && std::string_view(img->mime_type) == "image/webp")
        || (len >= 12
            && std::memcmp(src, "RIFF", 4) == 0
            && std::memcmp(src + 8, "WEBP", 4) == 0);
    if (is_webp) {
        int ww = 0, hh = 0;
        std::uint8_t* wpix = WebPDecodeRGBA(
            reinterpret_cast<const std::uint8_t*>(src), static_cast<std::size_t>(len), &ww, &hh);
        if (!wpix) { return result; }
        result.width    = ww;
        result.height   = hh;
        result.channels = 4;
        result.pixels.assign(wpix, wpix + static_cast<std::size_t>(ww * hh * 4));
        WebPFree(wpix);
        result.ok = true;
#if defined(MGL3D_PLATFORM_WEB)
        cap_image_dimension(result, 1024);
#endif
        return result;
    }

    int w = 0, h = 0, c = 0;
    stbi_uc* pix = stbi_load_from_memory(src, len, &w, &h, &c, 4);
    if (!pix) { return result; }

    result.width    = w;
    result.height   = h;
    result.channels = 4;
    result.pixels.assign(pix, pix + static_cast<std::size_t>(w * h * 4));
    stbi_image_free(pix);
    result.ok = true;
#if defined(MGL3D_PLATFORM_WEB)
    cap_image_dimension(result, 1024);
#endif
    return result;
}

// -------------------------------------------------------
// Count accessors for a primitive attribute
// -------------------------------------------------------

const cgltf_accessor* find_attr(
    const cgltf_primitive* prim,
    cgltf_attribute_type   type,
    int                    index = 0)
{
    for (cgltf_size i = 0; i < prim->attributes_count; ++i) {
        const auto& a = prim->attributes[i];
        if (a.type == type && a.index == index) { return a.data; }
    }
    return nullptr;
}

// -------------------------------------------------------
// Main loader
// -------------------------------------------------------

}  // namespace

GlbLoadResult load_glb(std::span<const std::byte> bytes, RenderSystem& render) {
    GlbLoadResult result;

    // ---- Parse the GLB container ----
    cgltf_options opts{};
    cgltf_data* data = nullptr;
    const cgltf_result parse_res = cgltf_parse(
        &opts,
        bytes.data(),
        bytes.size_bytes(),
        &data
    );
    if (parse_res != cgltf_result_success || !data) {
        result.error = "cgltf_parse failed";
        return result;
    }

    // Load buffers that are embedded in the GLB binary chunk
    const cgltf_result buf_res = cgltf_load_buffers(&opts, data, nullptr);
    if (buf_res != cgltf_result_success) {
        cgltf_free(data);
        result.error = "cgltf_load_buffers failed";
        return result;
    }

    // Validate after buffers are populated
    if (cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        result.error = "cgltf_validate failed — malformed GLB structure";
        return result;
    }

    // ---- Decode and register textures ----
    // Build a per-cgltf_image decoded image table.
    const std::size_t img_count = data->images_count;
    std::vector<TextureHandle> image_handles(img_count);
    std::uint64_t total_gpu_bytes = 0;

    for (std::size_t i = 0; i < img_count; ++i) {
        const cgltf_image& img = data->images[i];

        // Detect KTX2/Basis — not supported until E7; fail gracefully.
        const std::string_view mime = img.mime_type ? img.mime_type : "";
        if (mime == "image/ktx2"
            || mime == "image/x-basis-universal"
            || (img.uri && std::string_view(img.uri).rfind(".ktx2") != std::string_view::npos))
        {
            cgltf_free(data);
            result.error = "Missing compressed-texture module";
            return result;
        }

        if (!img.buffer_view) { continue; }  // URI-based images not supported in GLB baseline

        const DecodedImage decoded = decode_image(&img, data);
        if (!decoded.ok) { continue; }

        TextureDesc td;
        td.width  = decoded.width;
        td.height = decoded.height;
        td.format = TextureFormat::RGBA8;  // sRGB flag applied per material slot below
        td.generate_mips = true;
        td.srgb   = false;                 // set per-slot when building material
        td.pixels = decoded.pixels;

        TextureHandle th;
        if (render.create_texture(td, th)) {
            image_handles[i] = th;
            result.resource.textures.push_back(th);
            const std::uint64_t tex_bytes =
                static_cast<std::uint64_t>(decoded.width)
                * static_cast<std::uint64_t>(decoded.height)
                * 4u;
            total_gpu_bytes += tex_bytes;
            result.resource.cpu_bytes += tex_bytes;
        }
    }

    // Helper: texture index → engine handle. Prefers the EXT_texture_webp source
    // when present (cgltf does not parse that extension, so its raw JSON
    // `{"source":N}` is read here), since the engine can now decode WebP. Falls
    // back to the standard PNG/JPEG image otherwise.
    auto tex_handle = [&](const cgltf_texture* t) -> TextureHandle {
        if (!t) { return {}; }
        const cgltf_image* image = t->image;
        for (cgltf_size e = 0; e < t->extensions_count; ++e) {
            const cgltf_extension& ext = t->extensions[e];
            if (!ext.name || !ext.data
                || std::string_view(ext.name) != "EXT_texture_webp") { continue; }
            const int webp_src = webp_extension_source(ext.data);
            if (webp_src >= 0 && static_cast<cgltf_size>(webp_src) < data->images_count) {
                image = &data->images[webp_src];
            }
        }
        if (!image) { return {}; }
        const std::size_t idx = static_cast<std::size_t>(image - data->images);
        return idx < image_handles.size() ? image_handles[idx] : TextureHandle{};
    };

    // Helper: sampler from cgltf_texture
    auto make_sampler = [&](const cgltf_texture* t) -> SamplerHandle {
        SamplerDesc sd;
        if (t && t->sampler) {
            const cgltf_sampler* s = t->sampler;
            sd.wrap_u  = wrap_mode(s->wrap_s);
            sd.wrap_v  = wrap_mode(s->wrap_t);
            sd.filter  = filter_mode(s->min_filter);
        }
        SamplerHandle sh;
        (void)render.create_sampler(sd, sh);
        return sh;
    };

    // ---- Register materials ----
    const std::size_t mat_count = data->materials_count;
    std::vector<MaterialHandle> mat_handles(mat_count);
    std::vector<MaterialInstanceHandle> mat_inst_handles(mat_count);

    for (std::size_t i = 0; i < mat_count; ++i) {
        const cgltf_material& m = data->materials[i];

        MaterialDesc md;
        md.package = render.find_package_by_name(m.unlit ? "mgl3d.unlit" : "mgl3d.standard");

        // Pipeline state
        md.pipeline.double_sided = (m.double_sided != 0);
        md.pipeline.cull = m.double_sided ? CullMode::None : CullMode::Back;
        if (m.alpha_mode == cgltf_alpha_mode_mask) {
            md.pipeline.alpha_mode  = AlphaMode::Mask;
            md.pipeline.alpha_cutoff = m.alpha_cutoff;
            md.pipeline.queue = RenderQueueId::Masked;
        } else if (m.alpha_mode == cgltf_alpha_mode_blend) {
            md.pipeline.alpha_mode = AlphaMode::Blend;
            md.pipeline.blend      = BlendMode::AlphaBlend;
            md.pipeline.queue      = RenderQueueId::Transparent;
            md.pipeline.depth_write = false;
        }

        if (m.unlit) {
            md.pipeline.unlit = true;
        }

        // PBR metallic-roughness textures
        if (m.has_pbr_metallic_roughness) {
            const cgltf_pbr_metallic_roughness& pbr = m.pbr_metallic_roughness;

            // Base color
            if (pbr.base_color_texture.texture) {
                MaterialTextureBinding b;
                b.slot    = "u_base_color_tex";
                b.texture = tex_handle(pbr.base_color_texture.texture);
                md.textures.push_back(b);
                (void)make_sampler(pbr.base_color_texture.texture);
            }
            {
                MaterialParamBinding p;
                p.name  = "u_base_color_factor";
                p.value = ShaderParamValue::make_color(Color{
                    pbr.base_color_factor[0],
                    pbr.base_color_factor[1],
                    pbr.base_color_factor[2],
                    pbr.base_color_factor[3]});
                md.parameters.push_back(p);
            }

            // Metallic-roughness
            if (pbr.metallic_roughness_texture.texture) {
                MaterialTextureBinding b;
                b.slot    = "u_metallic_roughness_tex";
                b.texture = tex_handle(pbr.metallic_roughness_texture.texture);
                md.textures.push_back(b);
            }
            {
                MaterialParamBinding p;
                p.name  = "u_metallic_factor";
                p.value = ShaderParamValue::make_scalar(pbr.metallic_factor);
                md.parameters.push_back(p);
            }
            {
                MaterialParamBinding p;
                p.name  = "u_roughness_factor";
                p.value = ShaderParamValue::make_scalar(pbr.roughness_factor);
                md.parameters.push_back(p);
            }
        }

        // Normal map
        if (m.normal_texture.texture) {
            MaterialTextureBinding b;
            b.slot    = "u_normal_tex";
            b.texture = tex_handle(m.normal_texture.texture);
            md.textures.push_back(b);
            MaterialParamBinding p;
            p.name  = "u_normal_scale";
            p.value = ShaderParamValue::make_scalar(m.normal_texture.scale);
            md.parameters.push_back(p);
        }

        // Occlusion
        if (m.occlusion_texture.texture) {
            MaterialTextureBinding b;
            b.slot    = "u_occlusion_tex";
            b.texture = tex_handle(m.occlusion_texture.texture);
            md.textures.push_back(b);
            MaterialParamBinding p;
            p.name  = "u_occlusion_strength";
            p.value = ShaderParamValue::make_scalar(m.occlusion_texture.scale);
            md.parameters.push_back(p);
        }

        // Emissive
        if (m.emissive_texture.texture) {
            MaterialTextureBinding b;
            b.slot    = "u_emissive_tex";
            b.texture = tex_handle(m.emissive_texture.texture);
            md.textures.push_back(b);
        }
        {
            MaterialParamBinding p;
            p.name  = "u_emissive_factor";
            p.value = ShaderParamValue::make_vec3({
                m.emissive_factor[0],
                m.emissive_factor[1],
                m.emissive_factor[2]});
            md.parameters.push_back(p);
        }

        // Alpha mode and cutoff
        {
            const int alpha_mode =
                (m.alpha_mode == cgltf_alpha_mode_mask)  ? 1 :
                (m.alpha_mode == cgltf_alpha_mode_blend) ? 2 : 0;
            MaterialParamBinding p;
            p.name  = "u_alpha_mode";
            p.value = ShaderParamValue::make_int(alpha_mode);
            md.parameters.push_back(p);
        }
        {
            MaterialParamBinding p;
            p.name  = "u_alpha_cutoff";
            p.value = ShaderParamValue::make_scalar(m.alpha_cutoff);
            md.parameters.push_back(p);
        }

        MaterialHandle mh;
        if (render.create_material(md, mh)) {
            MaterialInstanceDesc id;
            id.base = mh;
            MaterialInstanceHandle ih;
            (void)render.create_material_instance(id, ih);
            mat_inst_handles[i] = ih;
        }
        mat_handles[i] = mh;
    }

    // ---- Register meshes and build primitives ----
    std::uint32_t local_id_counter = 1;  // 0 is reserved for "invalid"

    // Enumerate nodes first to build the node table.
    const std::size_t node_count = data->nodes_count;
    result.resource.nodes.reserve(node_count);

    // Build node index map (cgltf node pointer → result index)
    std::vector<std::int32_t> node_index_map(node_count, -1);

    for (std::size_t ni = 0; ni < node_count; ++ni) {
        const cgltf_node& n = data->nodes[ni];

        ModelNode mn;
        mn.id.local_id     = local_id_counter++;
        mn.id.type         = SubresourceType::Node;
        mn.id.source_index = static_cast<std::uint32_t>(ni);
        mn.id.source_name  = n.name ? n.name : "";

        if (n.has_matrix) {
            // Decompose the 4×4 column-major matrix
            const float* m = n.matrix;
            // Scale = length of each basis column
            const float sx = std::sqrt(m[0]*m[0] + m[1]*m[1] + m[2]*m[2]);
            const float sy = std::sqrt(m[4]*m[4] + m[5]*m[5] + m[6]*m[6]);
            const float sz = std::sqrt(m[8]*m[8] + m[9]*m[9] + m[10]*m[10]);
            mn.scale       = {sx, sy, sz};
            mn.translation = {m[12], m[13], m[14]};
            // Rotation from normalised columns (simplified extraction)
            if (sx > 0.0f && sy > 0.0f && sz > 0.0f) {
                const float r00 = m[0]/sx, r10 = m[1]/sx, r20 = m[2]/sx;
                const float r01 = m[4]/sy, r11 = m[5]/sy, r21 = m[6]/sy;
                const float r02 = m[8]/sz, r12 = m[9]/sz, r22 = m[10]/sz;
                const float trace = r00 + r11 + r22;
                if (trace > 0.0f) {
                    const float s = 0.5f / std::sqrt(trace + 1.0f);
                    mn.rotation = Quat(
                        0.25f / s,
                        (r21 - r12) * s,
                        (r02 - r20) * s,
                        (r10 - r01) * s);
                }
            }
        } else {
            if (n.has_translation) {
                mn.translation = {n.translation[0], n.translation[1], n.translation[2]};
            }
            if (n.has_rotation) {
                mn.rotation = Quat(
                    n.rotation[0],   // x
                    n.rotation[1],   // y
                    n.rotation[2],   // z
                    n.rotation[3]);  // w
            }
            if (n.has_scale) {
                mn.scale = {n.scale[0], n.scale[1], n.scale[2]};
            }
        }

        node_index_map[ni] = static_cast<std::int32_t>(result.resource.nodes.size());
        result.resource.nodes.push_back(std::move(mn));
    }

    // Wire up parent/child relationships
    for (std::size_t ni = 0; ni < node_count; ++ni) {
        const cgltf_node& n = data->nodes[ni];
        const std::int32_t my_idx = node_index_map[ni];
        if (my_idx < 0) { continue; }

        if (n.parent) {
            const std::size_t pi =
                static_cast<std::size_t>(n.parent - data->nodes);
            result.resource.nodes[static_cast<std::size_t>(my_idx)].parent_index =
                node_index_map[pi];
        }
        for (cgltf_size ci = 0; ci < n.children_count; ++ci) {
            const std::size_t child_ni =
                static_cast<std::size_t>(n.children[ci] - data->nodes);
            if (node_index_map[child_ni] >= 0) {
                result.resource.nodes[static_cast<std::size_t>(my_idx)]
                    .child_indices.push_back(node_index_map[child_ni]);
            }
        }
    }

    // ---- Process mesh primitives ----
    for (std::size_t ni = 0; ni < node_count; ++ni) {
        const cgltf_node& n = data->nodes[ni];
        if (!n.mesh) { continue; }

        const std::int32_t node_idx = node_index_map[ni];
        const cgltf_mesh& mesh_data = *n.mesh;

        for (cgltf_size pi = 0; pi < mesh_data.primitives_count; ++pi) {
            const cgltf_primitive& prim = mesh_data.primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) { continue; }

            const cgltf_accessor* pos_acc = find_attr(&prim, cgltf_attribute_type_position);
            if (!pos_acc) { continue; }

            const cgltf_accessor* nor_acc = find_attr(&prim, cgltf_attribute_type_normal);
            const cgltf_accessor* tan_acc = find_attr(&prim, cgltf_attribute_type_tangent);
            const cgltf_accessor* uv_acc  = find_attr(&prim, cgltf_attribute_type_texcoord);
            const cgltf_accessor* col_acc = find_attr(&prim, cgltf_attribute_type_color);
            const cgltf_accessor* jnt_acc = find_attr(&prim, cgltf_attribute_type_joints);
            const cgltf_accessor* wgt_acc = find_attr(&prim, cgltf_attribute_type_weights);

            // Build interleaved vertex buffer:
            // pos(3) nor(3) tan(4) uv(2) col(4) joints(4) weights(4) = 24 floats
            // Use zeros/identity for absent attributes.
            const std::size_t vc = pos_acc->count;
            constexpr std::uint32_t stride = 3 + 3 + 4 + 2 + 4 + 4 + 4;  // 24 floats

            MeshDesc md;
            md.topology = PrimitiveTopology::Triangles;
            md.vertex_count = static_cast<std::uint32_t>(vc);
            md.layout.stride_floats = stride;

            md.layout.attributes = {
                {VertexSemantic::Position, 0},
                {VertexSemantic::Normal,   1},
                {VertexSemantic::Tangent,  2},
                {VertexSemantic::TexCoord0,3},
                {VertexSemantic::Color0,   4},
                {VertexSemantic::Joints0,  5},
                {VertexSemantic::Weights0, 6},
            };

            md.vertex_data.resize(vc * stride, 0.0f);
            std::vector<ModelPrimitive::SkinVertex> skin_vertices;
            if (jnt_acc && wgt_acc) {
                skin_vertices.reserve(vc);
            }
            Aabb bounds;
            bool first = true;

            for (std::size_t vi = 0; vi < vc; ++vi) {
                float* dst = md.vertex_data.data() + vi * stride;

                // Position
                float p[3] = {0, 0, 0};
                read_float3(pos_acc, vi, p);
                dst[0] = p[0]; dst[1] = p[1]; dst[2] = p[2];

                const Vec3 vpos{p[0], p[1], p[2]};
                if (first) { bounds = Aabb{vpos, vpos}; first = false; }
                else {
                    bounds.min.x = std::min(bounds.min.x, vpos.x);
                    bounds.min.y = std::min(bounds.min.y, vpos.y);
                    bounds.min.z = std::min(bounds.min.z, vpos.z);
                    bounds.max.x = std::max(bounds.max.x, vpos.x);
                    bounds.max.y = std::max(bounds.max.y, vpos.y);
                    bounds.max.z = std::max(bounds.max.z, vpos.z);
                }

                // Normal
                if (nor_acc) {
                    float n3[3] = {0, 0, 1};
                    read_float3(nor_acc, vi, n3);
                    dst[3] = n3[0]; dst[4] = n3[1]; dst[5] = n3[2];
                } else { dst[5] = 1.0f; }

                // Tangent (xyzw)
                if (tan_acc) {
                    float t4[4] = {1, 0, 0, 1};
                    read_float4(tan_acc, vi, t4);
                    dst[6] = t4[0]; dst[7] = t4[1]; dst[8] = t4[2]; dst[9] = t4[3];
                } else { dst[6] = 1.0f; dst[9] = 1.0f; }

                // TexCoord0
                if (uv_acc) {
                    float uv[2] = {0, 0};
                    read_float2(uv_acc, vi, uv);
                    dst[10] = uv[0]; dst[11] = uv[1];
                }

                // Color0 (RGBA)
                if (col_acc) {
                    float c4[4] = {1, 1, 1, 1};
                    read_float4(col_acc, vi, c4);
                    dst[12] = c4[0]; dst[13] = c4[1]; dst[14] = c4[2]; dst[15] = c4[3];
                } else {
                    dst[12] = dst[13] = dst[14] = dst[15] = 1.0f;
                }

                // Joints0 (bone indices as floats)
                if (jnt_acc) {
                    float j4[4] = {0, 0, 0, 0};
                    read_float4(jnt_acc, vi, j4);
                    dst[16] = j4[0]; dst[17] = j4[1]; dst[18] = j4[2]; dst[19] = j4[3];
                }
                // Weights0
                if (wgt_acc) {
                    float w4[4] = {1, 0, 0, 0};
                    read_float4(wgt_acc, vi, w4);
                    dst[20] = w4[0]; dst[21] = w4[1]; dst[22] = w4[2]; dst[23] = w4[3];
                } else {
                    dst[20] = 1.0f; dst[21] = dst[22] = dst[23] = 0.0f;
                }

                if (jnt_acc && wgt_acc) {
                    skin_vertices.push_back(ModelPrimitive::SkinVertex{
                        vpos,
                        Vec4{dst[16], dst[17], dst[18], dst[19]},
                        Vec4{dst[20], dst[21], dst[22], dst[23]},
                    });
                }
            }
            md.bounds = first ? Aabb{} : bounds;

            // Indices
            if (prim.indices) {
                const std::size_t ic = prim.indices->count;
                md.indices.resize(ic);
                for (std::size_t ii = 0; ii < ic; ++ii) {
                    std::uint32_t idx = 0;
                    read_uint(prim.indices, ii, idx);
                    md.indices[ii] = idx;
                }
            }

            // Material handle
            MaterialHandle mat_h;
            MaterialInstanceHandle mat_inst_h;
            if (prim.material) {
                const std::size_t mi =
                    static_cast<std::size_t>(prim.material - data->materials);
                if (mi < mat_handles.size()) {
                    mat_h      = mat_handles[mi];
                    mat_inst_h = mat_inst_handles[mi];
                }
            }

            MeshHandle mesh_h;
            MeshInfo   mesh_info;
            if (render.create_mesh(md, mesh_h, mesh_info)) {
                const std::uint64_t vb_bytes =
                    static_cast<std::uint64_t>(vc) * static_cast<std::uint64_t>(stride) * sizeof(float);
                const std::uint64_t ib_bytes =
                    static_cast<std::uint64_t>(md.indices.size()) * sizeof(std::uint32_t);
                total_gpu_bytes += vb_bytes + ib_bytes;
                result.resource.cpu_bytes += vb_bytes + ib_bytes;

                ModelPrimitive mp;
                mp.id.local_id     = local_id_counter++;
                mp.id.type         = SubresourceType::MeshPrimitive;
                mp.id.source_index = static_cast<std::uint32_t>(pi);
                mp.id.source_name  = mesh_data.name ? mesh_data.name : "";
                mp.mesh              = mesh_h;
                mp.material          = mat_h;
                mp.material_instance = mat_inst_h;
                mp.node_index        = node_idx;
                mp.bounds          = md.bounds;
                mp.skin_vertices   = std::move(skin_vertices);
                result.resource.primitives.push_back(std::move(mp));
            }
        }
    }

    // ---- Cameras ----
    for (std::size_t ci = 0; ci < data->cameras_count; ++ci) {
        const cgltf_camera& cam = data->cameras[ci];
        ModelCamera mc;
        mc.id.local_id     = local_id_counter++;
        mc.id.type         = SubresourceType::Camera;
        mc.id.source_index = static_cast<std::uint32_t>(ci);
        mc.id.source_name  = cam.name ? cam.name : "";

        if (cam.type == cgltf_camera_type_perspective) {
            mc.is_perspective = true;
            mc.yfov           = cam.data.perspective.yfov;
            mc.znear          = cam.data.perspective.znear;
            mc.zfar           = cam.data.perspective.zfar;
            if (cam.data.perspective.has_aspect_ratio) {
                mc.aspect_ratio = cam.data.perspective.aspect_ratio;
            }
        } else {
            mc.is_perspective = false;
            mc.xmag           = cam.data.orthographic.xmag;
            mc.ymag           = cam.data.orthographic.ymag;
            mc.znear          = cam.data.orthographic.znear;
            mc.zfar           = cam.data.orthographic.zfar;
        }

        // Find node attachment
        for (std::size_t ni = 0; ni < node_count; ++ni) {
            if (data->nodes[ni].camera == &cam) {
                mc.node_index = node_index_map[ni];
                break;
            }
        }
        result.resource.cameras.push_back(std::move(mc));
    }

    // ---- KHR_lights_punctual ----
    if (data->lights_count > 0) {
        for (std::size_t li = 0; li < data->lights_count; ++li) {
            const cgltf_light& light = data->lights[li];
            ModelLight ml;
            ml.id.local_id     = local_id_counter++;
            ml.id.type         = SubresourceType::Light;
            ml.id.source_index = static_cast<std::uint32_t>(li);
            ml.id.source_name  = light.name ? light.name : "";
            ml.color     = Color{light.color[0], light.color[1], light.color[2], 1.0f};
            ml.intensity = light.intensity;
            ml.range     = light.range;

            switch (light.type) {
                case cgltf_light_type_directional:
                    ml.type = ModelLight::Type::Directional; break;
                case cgltf_light_type_point:
                    ml.type = ModelLight::Type::Point; break;
                case cgltf_light_type_spot:
                    ml.type = ModelLight::Type::Spot;
                    ml.spot_inner_cone = light.spot_inner_cone_angle;
                    ml.spot_outer_cone = light.spot_outer_cone_angle;
                    break;
                default:
                    ml.type = ModelLight::Type::Directional; break;
            }

            for (std::size_t ni = 0; ni < node_count; ++ni) {
                if (data->nodes[ni].light == &light) {
                    ml.node_index = node_index_map[ni];
                    break;
                }
            }
            result.resource.lights.push_back(std::move(ml));
        }
    }

    // ---- Skins  (§11.1) ----
    for (std::size_t si = 0; si < data->skins_count; ++si) {
        const cgltf_skin& skin = data->skins[si];
        ModelSkin ms;
        ms.id.local_id     = local_id_counter++;
        ms.id.type         = SubresourceType::Skin;
        ms.id.source_index = static_cast<std::uint32_t>(si);
        ms.id.source_name  = skin.name ? skin.name : "";

        for (cgltf_size ji = 0; ji < skin.joints_count; ++ji) {
            const cgltf_node* jnode = skin.joints[ji];
            ModelJoint mj;
            mj.id.local_id     = local_id_counter++;
            mj.id.type         = SubresourceType::Node;
            mj.id.source_index = static_cast<std::uint32_t>(jnode - data->nodes);
            mj.id.source_name  = jnode->name ? jnode->name : "";

            // Read inverse-bind matrix (column-major MAT4 accessor).
            if (skin.inverse_bind_matrices) {
                float m16[16] = {};
                cgltf_accessor_read_float(skin.inverse_bind_matrices,
                                          ji, m16, 16);
                mj.inverse_bind = Mat4{
                    Vec4{m16[0],  m16[1],  m16[2],  m16[3]},
                    Vec4{m16[4],  m16[5],  m16[6],  m16[7]},
                    Vec4{m16[8],  m16[9],  m16[10], m16[11]},
                    Vec4{m16[12], m16[13], m16[14], m16[15]},
                };
            }

            // Find parent within this skin's joint array.
            mj.parent_joint_index = -1;
            if (jnode->parent) {
                for (cgltf_size pji = 0; pji < skin.joints_count; ++pji) {
                    if (skin.joints[pji] == jnode->parent) {
                        mj.parent_joint_index = static_cast<std::int32_t>(pji);
                        break;
                    }
                }
            }
            ms.joints.push_back(std::move(mj));
        }
        result.resource.skins.push_back(std::move(ms));
    }

    // ---- Animations  (§11.1, §11.6) ----
    // Build a fast lookup of every node that is a joint in any skin.
    std::unordered_set<const cgltf_node*> joint_nodes;
    for (std::size_t si = 0; si < data->skins_count; ++si) {
        for (cgltf_size ji = 0; ji < data->skins[si].joints_count; ++ji) {
            joint_nodes.insert(data->skins[si].joints[ji]);
        }
    }

    for (std::size_t ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation& anim = data->animations[ai];

        // Build shared sampler table for this animation.
        std::vector<AnimSampler> samplers;
        float clip_duration = 0.0f;

        for (cgltf_size si2 = 0; si2 < anim.samplers_count; ++si2) {
            const cgltf_animation_sampler& s = anim.samplers[si2];
            AnimSampler samp;

            if (s.interpolation == cgltf_interpolation_type_step) {
                samp.interpolation = AnimInterpolation::Step;
            } else if (s.interpolation == cgltf_interpolation_type_cubic_spline) {
                samp.interpolation = AnimInterpolation::CubicSpline;
            } else {
                samp.interpolation = AnimInterpolation::Linear;
            }

            // Input: time values.
            const cgltf_accessor* input = s.input;
            samp.times.resize(input->count);
            for (cgltf_size ti = 0; ti < input->count; ++ti) {
                cgltf_accessor_read_float(input, ti, &samp.times[ti], 1);
            }
            if (!samp.times.empty()) {
                clip_duration = std::max(clip_duration, samp.times.back());
            }

            // Output: packed float values.
            const cgltf_accessor* output_acc = s.output;
            std::size_t comps = 1;
            if (output_acc->type == cgltf_type_vec3)       { comps = 3; }
            else if (output_acc->type == cgltf_type_vec4)  { comps = 4; }

            samp.values.resize(output_acc->count * comps);
            for (cgltf_size vi = 0; vi < output_acc->count; ++vi) {
                cgltf_accessor_read_float(
                    output_acc, vi,
                    samp.values.data() + vi * comps,
                    static_cast<cgltf_size>(comps));
            }

            samplers.push_back(std::move(samp));
        }

        // Separate joint-targeting channels from node-targeting channels.
        bool has_joint_channels = false;
        bool has_node_channels  = false;
        for (cgltf_size ci = 0; ci < anim.channels_count; ++ci) {
            const cgltf_node* tgt = anim.channels[ci].target_node;
            if (!tgt) { continue; }
            if (joint_nodes.count(tgt) != 0U) { has_joint_channels = true; }
            else                               { has_node_channels  = true; }
        }

        // Skeletal clip — one per skin that has matching channels.
        if (has_joint_channels) {
            for (std::size_t si2 = 0; si2 < data->skins_count; ++si2) {
                const cgltf_skin& skin = data->skins[si2];

                ModelAnimClip clip;
                clip.id.local_id     = local_id_counter++;
                clip.id.type         = SubresourceType::AnimationClip;
                clip.id.source_index = static_cast<std::uint32_t>(ai);
                clip.id.source_name  = anim.name ? anim.name : "";
                clip.duration        = clip_duration;
                clip.skin_index      = static_cast<std::uint32_t>(si2);
                clip.samplers        = samplers;

                for (cgltf_size ci = 0; ci < anim.channels_count; ++ci) {
                    const cgltf_animation_channel& ch = anim.channels[ci];
                    if (!ch.target_node) { continue; }

                    // Map to joint index within this skin.
                    for (cgltf_size ji = 0; ji < skin.joints_count; ++ji) {
                        if (skin.joints[ji] != ch.target_node) { continue; }

                        AnimChannelTarget tgt_axis;
                        switch (ch.target_path) {
                            case cgltf_animation_path_type_translation:
                                tgt_axis = AnimChannelTarget::Translation; break;
                            case cgltf_animation_path_type_rotation:
                                tgt_axis = AnimChannelTarget::Rotation; break;
                            case cgltf_animation_path_type_scale:
                                tgt_axis = AnimChannelTarget::Scale; break;
                            default: continue;
                        }
                        AnimChannel ac;
                        ac.joint_index   = static_cast<std::uint32_t>(ji);
                        ac.target        = tgt_axis;
                        ac.sampler_index =
                            static_cast<std::uint32_t>(ch.sampler - anim.samplers);
                        clip.channels.push_back(ac);
                        break;
                    }
                }

                if (!clip.channels.empty()) {
                    result.resource.anim_clips.push_back(std::move(clip));
                }
            }
        }

        // Transform (node-target) clip.
        if (has_node_channels) {
            ModelTransformClip tclip;
            tclip.id.local_id     = local_id_counter++;
            tclip.id.type         = SubresourceType::TransformClip;
            tclip.id.source_index = static_cast<std::uint32_t>(ai);
            tclip.id.source_name  = anim.name ? anim.name : "";
            tclip.duration        = clip_duration;
            tclip.samplers        = samplers;

            for (cgltf_size ci = 0; ci < anim.channels_count; ++ci) {
                const cgltf_animation_channel& ch = anim.channels[ci];
                if (!ch.target_node) { continue; }
                if (joint_nodes.count(ch.target_node) != 0U) { continue; }

                const std::size_t ni =
                    static_cast<std::size_t>(ch.target_node - data->nodes);
                if (ni >= node_count || node_index_map[ni] < 0) { continue; }

                AnimChannelTarget tgt_axis;
                switch (ch.target_path) {
                    case cgltf_animation_path_type_translation:
                        tgt_axis = AnimChannelTarget::Translation; break;
                    case cgltf_animation_path_type_rotation:
                        tgt_axis = AnimChannelTarget::Rotation; break;
                    case cgltf_animation_path_type_scale:
                        tgt_axis = AnimChannelTarget::Scale; break;
                    default: continue;
                }

                TransformChannel tc;
                tc.node_index    = static_cast<std::uint32_t>(node_index_map[ni]);
                tc.target        = tgt_axis;
                tc.sampler_index =
                    static_cast<std::uint32_t>(ch.sampler - anim.samplers);
                tclip.channels.push_back(tc);
            }

            if (!tclip.channels.empty()) {
                result.resource.transform_clips.push_back(std::move(tclip));
            }
        }
    }

    result.resource.gpu_bytes = total_gpu_bytes;
    cgltf_free(data);
    return result;
}

}  // namespace mgl3d::detail
