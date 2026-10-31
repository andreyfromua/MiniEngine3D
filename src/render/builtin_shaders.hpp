#pragma once

// ============================================================
// Built-in GLSL shader sources (E5f)
//
// Each constant is a named virtual source suitable for
// registration via RenderSystem::set_shader_source().
// Sources use #include directives that the ShaderPreprocessor
// resolves against the same named-source registry.
//
// Do NOT include a #version directive — the preprocessor
// injects the correct platform prologue automatically.
// ============================================================

namespace mgl3d::detail {

// ---- Shared includes ----------------------------------------

inline constexpr const char* k_colorspace_glsl = R"glsl(
// sRGB <-> linear conversion helpers.
vec3 linear_to_srgb(vec3 c) {
    bvec3 cut = greaterThan(c, vec3(0.0031308));
    vec3 hi   = 1.055 * pow(c, vec3(0.41666667)) - 0.055;
    vec3 lo   = 12.92 * c;
    return mix(lo, hi, vec3(cut));
}
vec3 srgb_to_linear(vec3 c) {
    bvec3 cut = greaterThan(c, vec3(0.04045));
    vec3 hi   = pow((c + 0.055) / 1.055, vec3(2.4));
    vec3 lo   = c / 12.92;
    return mix(lo, hi, vec3(cut));
}
)glsl";

inline constexpr const char* k_lighting_glsl = R"glsl(
// Cook-Torrance PBR BRDF (GGX normal distribution, Smith geometry, Schlick Fresnel).
float mgl3d_D_GGX(float NdotH, float roughness) {
    float a  = roughness * roughness;
    float a2 = a * a;
    float d  = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (3.14159265358979 * d * d + 0.000001);
}
float mgl3d_G1_Schlick(float NdotX, float k) {
    return NdotX / (NdotX * (1.0 - k) + k);
}
float mgl3d_G_Smith(float NdotV, float NdotL, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return mgl3d_G1_Schlick(NdotV, k) * mgl3d_G1_Schlick(NdotL, k);
}
vec3 mgl3d_F_Schlick(float HdotV, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - HdotV, 0.0, 1.0), 5.0);
}
vec3 eval_pbr_direct(vec3 base_color, float metallic, float roughness,
                     vec3 N, vec3 V, vec3 L,
                     vec3 light_color, float light_intensity) {
    vec3  H      = normalize(V + L);
    float NdotL  = max(dot(N, L), 0.0);
    float NdotV  = max(dot(N, V), 0.001);
    float NdotH  = max(dot(N, H), 0.0);
    float HdotV  = max(dot(H, V), 0.0);
    vec3  F0     = mix(vec3(0.04), base_color, metallic);
    float D      = mgl3d_D_GGX(NdotH, roughness);
    float G      = mgl3d_G_Smith(NdotV, NdotL, roughness);
    vec3  F      = mgl3d_F_Schlick(HdotV, F0);
    vec3  spec   = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3  kd     = (vec3(1.0) - F) * (1.0 - metallic);
    return (kd * base_color / 3.14159265358979 + spec) * light_color * (light_intensity * NdotL);
}

// Cheap value noise for animated torch-light flicker.
float mgl3d_hash21(vec2 p) {
    p = fract(p * vec2(123.34, 345.45));
    p += dot(p, p + 34.345);
    return fract(p.x * p.y);
}
float mgl3d_vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = mgl3d_hash21(i);
    float b = mgl3d_hash21(i + vec2(1.0, 0.0));
    float c = mgl3d_hash21(i + vec2(0.0, 1.0));
    float d = mgl3d_hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
)glsl";

inline constexpr const char* k_shadow_glsl = R"glsl(
// 3x3 PCF shadow sampling against one layer of a shadow-map atlas (texture array).
// Returns 1.0 = fully lit, 0.0 = fully shadowed. A negative layer means "no map".
float sample_shadow_atlas_pcf(sampler2DArray atlas, int layer, vec4 light_space_pos, float bias) {
    if (layer < 0 || light_space_pos.w <= 0.0) { return 1.0; }
    vec3 proj = light_space_pos.xyz / light_space_pos.w;
    proj      = proj * 0.5 + 0.5;
    // Outside the light frustum -> fully lit (no coverage).
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0
            || proj.y < 0.0 || proj.y > 1.0) { return 1.0; }
    float current_depth = proj.z - bias;
    vec2  ts            = 1.0 / vec2(textureSize(atlas, 0).xy);
    float shadow        = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(atlas, vec3(proj.xy + vec2(x, y) * ts, float(layer))).r;
            shadow += (d >= current_depth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}
)glsl";

// ---- Standard lit shader ------------------------------------

inline constexpr const char* k_standard_vert = R"glsl(
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec4 a_tangent;
layout(location = 3) in vec2 a_uv;
#ifdef WITH_SKIN
layout(location = 5) in vec4 a_joints;
layout(location = 6) in vec4 a_weights;
// Joint palette delivered as an RGBA32F bone texture (4 texels/joint, one per
// matrix column) so skinning is not bounded by MAX_VERTEX_UNIFORM_VECTORS, which
// mobile GLES3/WebGL2 guarantees only as 256 (a mat4[128] array overflows it).
uniform highp sampler2D u_joint_tex;
mat4 mgl_joint_matrix(int i) {
    return mat4(texelFetch(u_joint_tex, ivec2(0, i), 0),
                texelFetch(u_joint_tex, ivec2(1, i), 0),
                texelFetch(u_joint_tex, ivec2(2, i), 0),
                texelFetch(u_joint_tex, ivec2(3, i), 0));
}
#endif

uniform mat4 u_mvp;
uniform mat4 u_model;
uniform mat3 u_normal_mat;

out vec3 v_world_pos;
out vec3 v_normal;
out vec3 v_tangent;
out vec3 v_bitangent;
out vec2 v_uv;

void main() {
    vec3 pos = a_position;
    vec3 nor = a_normal;
    vec3 tan = a_tangent.xyz;
#ifdef WITH_SKIN
    mat4 skin_mat =
        a_weights.x * mgl_joint_matrix(int(a_joints.x)) +
        a_weights.y * mgl_joint_matrix(int(a_joints.y)) +
        a_weights.z * mgl_joint_matrix(int(a_joints.z)) +
        a_weights.w * mgl_joint_matrix(int(a_joints.w));
    mat3 skin_rot = mat3(skin_mat);
    pos = (skin_mat * vec4(pos, 1.0)).xyz;
    nor = skin_rot * nor;
    tan = skin_rot * tan;
#endif
    vec4 world  = u_model * vec4(pos, 1.0);
    v_world_pos = world.xyz;
    v_normal    = normalize(u_normal_mat * nor);
    vec3 t      = normalize(u_normal_mat * tan);
    v_tangent   = t;
    v_bitangent = cross(v_normal, t) * a_tangent.w;
    v_uv        = a_uv;
    gl_Position = u_mvp * vec4(pos, 1.0);
}
)glsl";

inline constexpr const char* k_standard_frag = R"glsl(
#include "lighting.glsl"
#include "colorspace.glsl"

in vec3 v_world_pos;
in vec3 v_normal;
in vec3 v_tangent;
in vec3 v_bitangent;
in vec2 v_uv;

uniform vec3  u_camera_pos;
uniform vec3  u_light_dir;
uniform vec3  u_light_color;
uniform float u_light_intensity;
uniform vec3  u_ambient_color;
uniform float u_ambient_intensity;

// Spot lights (KHR_lights_punctual). u_spot_count == 0 disables them.
// MGL3D_MAX_SPOTS is injected by the preprocessor from the C++ kMaxSpotLights.
uniform int   u_spot_count;
uniform vec3  u_spot_pos[MGL3D_MAX_SPOTS];
uniform vec3  u_spot_dir[MGL3D_MAX_SPOTS];       // normalized cone axes
uniform vec3  u_spot_color[MGL3D_MAX_SPOTS];
uniform float u_spot_intensity[MGL3D_MAX_SPOTS];
uniform float u_spot_range[MGL3D_MAX_SPOTS];     // 0 = infinite
uniform float u_spot_cos_inner[MGL3D_MAX_SPOTS]; // cos(inner half-angle)
uniform float u_spot_cos_outer[MGL3D_MAX_SPOTS]; // cos(outer half-angle)
uniform float u_time;          // seconds, drives animated effects
uniform float u_spot_flicker;  // torch flicker strength on spots (0 = steady)

uniform vec4  u_base_color_factor;
uniform float u_metallic_factor;
uniform float u_roughness_factor;
uniform vec3  u_emissive_factor;
uniform float u_emissive_strength;
uniform float u_normal_scale;
uniform float u_occlusion_strength;
uniform float u_alpha_cutoff;
uniform int   u_alpha_mode;

#ifdef WITH_BASE_COLOR_TEX
uniform sampler2D u_base_color_tex;
#endif
#ifdef WITH_METALLIC_ROUGHNESS_TEX
uniform sampler2D u_metallic_roughness_tex;
#endif
#ifdef WITH_NORMAL_TEX
uniform sampler2D u_normal_tex;
#endif
#ifdef WITH_OCCLUSION_TEX
uniform sampler2D u_occlusion_tex;
#endif
#ifdef WITH_EMISSIVE_TEX
uniform sampler2D u_emissive_tex;
#endif
#ifdef WITH_SHADOW
#include "shadow.glsl"
// MGL3D_MAX_SHADOWS is injected by the preprocessor from the C++ kMaxShadowMaps.
uniform sampler2DArray u_shadow_atlas;                     // depth maps, one per shadowing light
uniform mat4 u_shadow_vp[MGL3D_MAX_SHADOWS];               // world -> light clip, per layer
uniform int  u_dir_shadow_layer;                           // atlas layer for the directional light, or -1
uniform int  u_spot_shadow_layer[MGL3D_MAX_SPOTS];         // atlas layer per spot light, or -1
#endif

out vec4 frag_color;

void main() {
    vec4 base = u_base_color_factor;
#ifdef WITH_BASE_COLOR_TEX
    vec4 tc  = texture(u_base_color_tex, v_uv);
    tc.rgb   = srgb_to_linear(tc.rgb);
    base    *= tc;
#endif
    if (u_alpha_mode == 1 && base.a < u_alpha_cutoff) { discard; }

    vec3 N = normalize(v_normal);
#ifdef WITH_NORMAL_TEX
    vec3 tn   = texture(u_normal_tex, v_uv).rgb * 2.0 - 1.0;
    tn.xy    *= u_normal_scale;
    mat3 TBN  = mat3(normalize(v_tangent), normalize(v_bitangent), N);
    N         = normalize(TBN * tn);
#endif

    float metallic  = u_metallic_factor;
    float roughness = u_roughness_factor;
#ifdef WITH_METALLIC_ROUGHNESS_TEX
    vec2 mr   = texture(u_metallic_roughness_tex, v_uv).bg;
    metallic *= mr.x;
    roughness *= mr.y;
#endif
    roughness = clamp(roughness, 0.04, 1.0);

    vec3 V = normalize(u_camera_pos - v_world_pos);
    vec3 L = normalize(-u_light_dir);

    vec3 color = eval_pbr_direct(base.rgb, metallic, roughness,
                                  N, V, L, u_light_color, u_light_intensity);

#ifdef WITH_SHADOW
    // Directional light: attenuate by its own shadow-map layer, if it has one.
    if (u_dir_shadow_layer >= 0) {
        vec4 dsc   = u_shadow_vp[u_dir_shadow_layer] * vec4(v_world_pos, 1.0);
        float bias = max(0.005 * (1.0 - dot(N, L)), 0.0005);
        color *= sample_shadow_atlas_pcf(u_shadow_atlas, u_dir_shadow_layer, dsc, bias);
    }
#endif

    // ---- Spot lights (punctual), with optional torch-fire flicker ----
    for (int i = 0; i < u_spot_count; ++i) {
        if (u_spot_intensity[i] <= 0.0) { continue; }
        vec3  to_light = u_spot_pos[i] - v_world_pos;
        float dist     = length(to_light);
        vec3  Ls       = to_light / max(dist, 0.0001);

        // Per-light intensity flicker — an organic flame pulse (2 noise octaves
        // at flame rates), seeded per light so the torches flicker out of sync.
        float flick = 1.0;
        if (u_spot_flicker > 0.0) {
            float seed = float(i) * 17.0;
            float f = 0.91
                    + 0.055 * mgl3d_vnoise(vec2(u_time * 10.5 + seed, seed))
                    + 0.035 * mgl3d_vnoise(vec2(u_time * 22.5 + seed * 2.0, 1.7));
            flick = mix(1.0, f, u_spot_flicker);
        }

        // Cone falloff: angle between the cone axis and light->fragment.
        // A cos_outer of -1 (outer cone == 180 deg) marks an omnidirectional
        // point light, so the cone term collapses to 1.0.
        float cone = 1.0;
        if (u_spot_cos_outer[i] > -0.9999) {
            vec3  axis  = normalize(u_spot_dir[i]);
            float cos_a = dot(axis, -Ls);
            float outer = u_spot_cos_outer[i];
            float inner = u_spot_cos_inner[i];
            if (u_spot_flicker > 0.0) {
                // Sample flame noise in the plane perpendicular to the cone axis
                // and flow it over time, then shift the cone edge by it — so the
                // lit outline ripples and "dances" like firelight on the walls.
                // A per-light seed offsets the noise field (and the time phase) so
                // every torch produces its own unique flicker pattern.
                vec2 lseed = vec2(float(i) * 37.13, float(i) * 71.97);
                float lphase = float(i) * 2.3987;
                vec3 ref = abs(axis.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
                vec3 tx  = normalize(cross(ref, axis));
                vec3 ty  = cross(axis, tx);
                vec3 dw  = -Ls;
                vec2 uv  = vec2(dot(dw, tx), dot(dw, ty)) * 7.0 + lseed;
                float t  = u_time + lphase;
                float n  = mgl3d_vnoise(uv + vec2(0.0, -t * 3.75))
                         + 0.5 * mgl3d_vnoise(uv * 2.0 + vec2(t * 2.85, -t * 4.95));
                float edge = ((n / 1.5) - 0.5) * 0.02 * u_spot_flicker;
                outer += edge;
                inner += edge;
            }
            cone = clamp((cos_a - outer) / max(inner - outer, 0.0001), 0.0, 1.0);
            cone *= cone;   // soften the edge
        }

        // Inverse-square distance attenuation with optional range cutoff.
        float atten = 1.0 / max(dist * dist, 0.0001);
        if (u_spot_range[i] > 0.0) {
            float rf = clamp(1.0 - pow(dist / u_spot_range[i], 4.0), 0.0, 1.0);
            atten  *= rf * rf;
        }
        float scale = u_spot_intensity[i] * cone * atten * flick;
#ifdef WITH_SHADOW
        // Each spot samples its own atlas layer, so every torch shadows the
        // casters it lights - not just one chosen light.
        int spot_layer = u_spot_shadow_layer[i];
        if (spot_layer >= 0) {
            vec4 ssc   = u_shadow_vp[spot_layer] * vec4(v_world_pos, 1.0);
            float bias = max(0.0025 * (1.0 - dot(N, Ls)), 0.0004);
            scale *= sample_shadow_atlas_pcf(u_shadow_atlas, spot_layer, ssc, bias);
        }
#endif
        if (scale > 0.0) {
            color += eval_pbr_direct(base.rgb, metallic, roughness,
                                     N, V, Ls, u_spot_color[i], scale);
        }
    }

    float ao = 1.0;
#ifdef WITH_OCCLUSION_TEX
    ao = mix(1.0, texture(u_occlusion_tex, v_uv).r, u_occlusion_strength);
#endif
    color += u_ambient_color * (u_ambient_intensity * ao) * base.rgb;

    vec3 emissive = u_emissive_factor * u_emissive_strength;
#ifdef WITH_EMISSIVE_TEX
    emissive *= srgb_to_linear(texture(u_emissive_tex, v_uv).rgb);
#endif
    color += emissive;

    frag_color = vec4(color, base.a);
}
)glsl";

// ---- Unlit shader -------------------------------------------

inline constexpr const char* k_unlit_vert = R"glsl(
layout(location = 0) in vec3 a_position;
layout(location = 3) in vec2 a_uv;

uniform mat4 u_mvp;

out vec2 v_uv;

void main() {
    v_uv        = a_uv;
    gl_Position = u_mvp * vec4(a_position, 1.0);
}
)glsl";

inline constexpr const char* k_unlit_frag = R"glsl(
#include "colorspace.glsl"

in vec2 v_uv;

uniform vec4  u_base_color_factor;
uniform vec3  u_emissive_factor;
uniform float u_emissive_strength;
uniform float u_alpha_cutoff;
uniform int   u_alpha_mode;

#ifdef WITH_BASE_COLOR_TEX
uniform sampler2D u_base_color_tex;
#endif
#ifdef WITH_EMISSIVE_TEX
uniform sampler2D u_emissive_tex;
#endif

out vec4 frag_color;

void main() {
    vec4 base = u_base_color_factor;
#ifdef WITH_BASE_COLOR_TEX
    vec4 tc = texture(u_base_color_tex, v_uv);
    tc.rgb  = srgb_to_linear(tc.rgb);
    base   *= tc;
#endif
    if (u_alpha_mode == 1 && base.a < u_alpha_cutoff) { discard; }
    vec3 emissive = u_emissive_factor * u_emissive_strength;
#ifdef WITH_EMISSIVE_TEX
    emissive *= srgb_to_linear(texture(u_emissive_tex, v_uv).rgb);
#endif
    frag_color = vec4(base.rgb + emissive, base.a);
}
)glsl";

// ---- Shadow depth pass --------------------------------------

inline constexpr const char* k_shadow_depth_vert = R"glsl(
layout(location = 0) in vec3 a_position;
uniform mat4 u_light_mvp;
void main() { gl_Position = u_light_mvp * vec4(a_position, 1.0); }
)glsl";

inline constexpr const char* k_shadow_depth_frag = R"glsl(
// Depth-only pass: fragment output is implicit.
void main() {}
)glsl";

// ---- Debug draw pass ----------------------------------------

inline constexpr const char* k_debug_draw_vert = R"glsl(
layout(location = 0) in vec3 a_position;
layout(location = 4) in vec4 a_color;
uniform mat4 u_vp;
out vec4 v_color;
void main() { v_color = a_color; gl_Position = u_vp * vec4(a_position, 1.0); }
)glsl";

inline constexpr const char* k_debug_draw_frag = R"glsl(
in vec4 v_color;
out vec4 frag_color;
void main() { frag_color = v_color; }
)glsl";

// ---- Particle billboard pass --------------------------------

inline constexpr const char* k_particle_vert = R"glsl(
// Per-quad corner: unit billboard in [-0.5, 0.5].
layout(location = 0) in vec2 a_quad;
// Per-instance attributes.
layout(location = 1) in vec3  a_world_pos;
layout(location = 2) in float a_size;
layout(location = 3) in float a_rotation;
layout(location = 4) in uint  a_atlas_frame;
layout(location = 5) in vec4  a_color;
layout(location = 6) in float a_opacity;

uniform mat4  u_view;
uniform mat4  u_proj;
uniform float u_atlas_inv_cols;
uniform float u_atlas_inv_rows;
uniform float u_aspect_ratio;

out vec2  v_uv;
out vec2  v_local_uv;
out vec4  v_color;
out float v_opacity;

void main() {
    float c     = cos(a_rotation);
    float s     = sin(a_rotation);
    vec2  rot   = vec2(c * a_quad.x - s * a_quad.y,
                       s * a_quad.x + c * a_quad.y);
    rot.x      *= u_aspect_ratio;
    rot        *= a_size;
    vec4  vpos  = u_view * vec4(a_world_pos, 1.0);
    vpos.xy    += rot;
    gl_Position = u_proj * vpos;

    uint  cols   = uint(round(1.0 / u_atlas_inv_cols));
    uint  row    = a_atlas_frame / cols;
    uint  col    = a_atlas_frame - row * cols;
    vec2  origin = vec2(float(col) * u_atlas_inv_cols, float(row) * u_atlas_inv_rows);
    v_uv         = origin + (a_quad + 0.5) * vec2(u_atlas_inv_cols, u_atlas_inv_rows);
    v_local_uv   = a_quad + 0.5;
    v_color      = a_color;
    v_opacity    = a_opacity;
}
)glsl";

inline constexpr const char* k_particle_frag = R"glsl(
in vec2  v_uv;
in vec2  v_local_uv;
in vec4  v_color;
in float v_opacity;
uniform sampler2D u_atlas;
uniform int u_appearance;
uniform int u_premultiplied;
uniform int u_masked;
out vec4 frag_color;

float particle_hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float particle_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(particle_hash(i), particle_hash(i + vec2(1.0, 0.0)), u.x),
               mix(particle_hash(i + vec2(0.0, 1.0)),
                   particle_hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

float particle_shape_mask(vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    float radial = 1.0 - smoothstep(0.48, 1.0, length(p));

    // 0=SoftDisc, 1=Flame, 2=Smoke, 3=Textured.
    if (u_appearance == 1) {
        float y = clamp(uv.y, 0.0, 1.0);
        float width = mix(0.82, 0.16, smoothstep(0.0, 1.0, y));
        vec2 flame_p = vec2(p.x / max(width, 0.01), (p.y + 0.18) * 0.82);
        float body = 1.0 - smoothstep(0.72, 1.02, length(flame_p));
        float lick = mix(0.78, 1.12, particle_noise(uv * vec2(4.0, 3.0)));
        return clamp(body * lick * smoothstep(0.0, 0.08, y), 0.0, 1.0);
    }
    if (u_appearance == 2) {
        vec2 smoke_p = vec2(p.x * 0.90, p.y * 0.78);
        float soft_body = 1.0 - smoothstep(0.34, 1.0, length(smoke_p));
        float top_feather = smoothstep(0.0, 0.18, uv.y)
                          * (1.0 - smoothstep(0.86, 1.0, uv.y));
        return clamp(radial * soft_body * top_feather, 0.0, 1.0);
    }
    if (u_appearance == 3) { return 1.0; }
    return radial;
}

void main() {
    vec4 texel = texture(u_atlas, v_uv);
    float alpha = texel.a * v_color.a * v_opacity * particle_shape_mask(v_local_uv);
    if (u_masked != 0 && alpha < 0.5) { discard; }
    vec3 rgb = texel.rgb * v_color.rgb;
    if (u_premultiplied != 0) { rgb *= alpha; }
    frag_color = vec4(rgb, alpha);
}
)glsl";

// ---- Full-screen triangle (shared post-processing vertex) ---

inline constexpr const char* k_fullscreen_vert = R"glsl(
out vec2 v_uv;
void main() {
    // Three-vertex full-screen triangle — no vertex buffer required.
    vec2 pos[3];
    pos[0] = vec2(-1.0, -1.0);
    pos[1] = vec2( 3.0, -1.0);
    pos[2] = vec2(-1.0,  3.0);
    v_uv        = pos[gl_VertexID] * 0.5 + 0.5;
    gl_Position = vec4(pos[gl_VertexID], 0.0, 1.0);
}
)glsl";

// ---- Post-processing: tone mapping + sRGB conversion --------

inline constexpr const char* k_tonemap_frag = R"glsl(
#include "colorspace.glsl"
in vec2 v_uv;
uniform sampler2D u_hdr_input;
uniform float     u_exposure;
out vec4 frag_color;
void main() {
    vec3 hdr   = texture(u_hdr_input, v_uv).rgb * u_exposure;
    vec3 tone  = hdr / (hdr + vec3(1.0));   // Reinhard
    frag_color = vec4(linear_to_srgb(tone), 1.0);
}
)glsl";

// ---- Post-processing: bloom threshold -----------------------

inline constexpr const char* k_bloom_threshold_frag = R"glsl(
in vec2 v_uv;
uniform sampler2D u_input;
uniform float     u_threshold;
out vec4 frag_color;
void main() {
    vec3  c   = texture(u_input, v_uv).rgb;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    frag_color = vec4(c * step(u_threshold, lum), 1.0);
}
)glsl";

// ---- Post-processing: Gaussian blur (separable) -------------

inline constexpr const char* k_bloom_blur_frag = R"glsl(
in vec2 v_uv;
uniform sampler2D u_input;
uniform vec2      u_dir;   // (1,0) or (0,1) — scaled by 1/resolution externally
out vec4 frag_color;
void main() {
    vec2  ts    = u_dir / vec2(textureSize(u_input, 0));
    float w[5];
    w[0] = 0.2270270270; w[1] = 0.1945945946;
    w[2] = 0.1216216216; w[3] = 0.0540540541; w[4] = 0.0162162162;
    vec3 result = texture(u_input, v_uv).rgb * w[0];
    for (int i = 1; i < 5; ++i) {
        result += texture(u_input, v_uv + float(i) * ts).rgb * w[i];
        result += texture(u_input, v_uv - float(i) * ts).rgb * w[i];
    }
    frag_color = vec4(result, 1.0);
}
)glsl";

// ---- Post-processing: bloom composite -----------------------

inline constexpr const char* k_bloom_composite_frag = R"glsl(
in vec2 v_uv;
uniform sampler2D u_hdr;
uniform sampler2D u_bloom;
uniform float     u_bloom_intensity;
out vec4 frag_color;
void main() {
    vec3 hdr   = texture(u_hdr,   v_uv).rgb;
    vec3 bloom = texture(u_bloom, v_uv).rgb * u_bloom_intensity;
    frag_color = vec4(hdr + bloom, 1.0);
}
)glsl";

// ---- Post-processing: color grading + vignette --------------

inline constexpr const char* k_composite_frag = R"glsl(
in vec2 v_uv;
uniform sampler2D u_input;
uniform float     u_saturation;
uniform float     u_contrast;
uniform float     u_brightness;
uniform float     u_vignette_intensity;
out vec4 frag_color;
void main() {
    vec3  c   = texture(u_input, v_uv).rgb;
    c         = (c - 0.5) * u_contrast + 0.5 + u_brightness;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c         = mix(vec3(lum), c, u_saturation);
    vec2  uv2 = v_uv * 2.0 - 1.0;
    float vig = 1.0 - u_vignette_intensity * dot(uv2, uv2);
    c        *= clamp(vig, 0.0, 1.0);
    frag_color = vec4(max(c, vec3(0.0)), 1.0);
}
)glsl";

// ---- Post-processing: FXAA (fast approximate anti-aliasing) -

inline constexpr const char* k_fxaa_frag = R"glsl(
in vec2 v_uv;
uniform sampler2D u_input;
out vec4 frag_color;

float mgl3d_luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main() {
    vec2  inv_res = 1.0 / vec2(textureSize(u_input, 0));
    vec3  nw      = texture(u_input, v_uv + vec2(-1.0,-1.0) * inv_res).rgb;
    vec3  ne      = texture(u_input, v_uv + vec2( 1.0,-1.0) * inv_res).rgb;
    vec3  sw      = texture(u_input, v_uv + vec2(-1.0, 1.0) * inv_res).rgb;
    vec3  se      = texture(u_input, v_uv + vec2( 1.0, 1.0) * inv_res).rgb;
    vec3  m       = texture(u_input, v_uv).rgb;
    float l_nw    = mgl3d_luma(nw);
    float l_ne    = mgl3d_luma(ne);
    float l_sw    = mgl3d_luma(sw);
    float l_se    = mgl3d_luma(se);
    float l_m     = mgl3d_luma(m);
    float l_min   = min(l_m, min(min(l_nw, l_ne), min(l_sw, l_se)));
    float l_max   = max(l_m, max(max(l_nw, l_ne), max(l_sw, l_se)));
    vec2  dir;
    dir.x         = -((l_nw + l_ne) - (l_sw + l_se));
    dir.y         =  ((l_nw + l_sw) - (l_ne + l_se));
    float reduce  = max((l_nw + l_ne + l_sw + l_se) * 0.03125, 0.0078125);
    float rcp     = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir           = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * inv_res;
    vec3  r1      = 0.5 * (texture(u_input, v_uv + dir * (0.333 - 0.5)).rgb
                          + texture(u_input, v_uv + dir * (0.667 - 0.5)).rgb);
    vec3  r2      = r1 * 0.5 + 0.25 * (texture(u_input, v_uv + dir * (0.0 - 0.5)).rgb
                                       + texture(u_input, v_uv + dir * (1.0 - 0.5)).rgb);
    float l_r2    = mgl3d_luma(r2);
    frag_color    = vec4((l_r2 < l_min || l_r2 > l_max) ? r1 : r2, 1.0);
}
)glsl";

}  // namespace mgl3d::detail
