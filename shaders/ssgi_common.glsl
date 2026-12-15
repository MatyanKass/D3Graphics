// SSGI spike: resources of the screen-space GI compute passes (set 1).
#ifndef D3_SSGI_COMMON_GLSL
#define D3_SSGI_COMMON_GLSL
#include "common.glsl"
#include "ssgi_ray.glsl"

layout(set = 1, binding = 0) uniform sampler2D uDepth;     // full-res prepass depth (reverse-Z)
layout(set = 1, binding = 1) uniform sampler2D uHiz;       // half-res max-depth (closest) mip chain
layout(set = 1, binding = 2) uniform sampler2D uPrevHdr;   // last frame's lit HDR (pre-exposed)
layout(set = 1, binding = 3, rgba16f) uniform image2D uRaw;      // rgb irradiance sample, a: 0 screen, 1 fallback, 2 RT
layout(set = 1, binding = 4, rgba16f) uniform image2D uGeo;      // xyz normal, w view depth (0 = sky)
layout(set = 1, binding = 5, rgba16f) uniform image2D uPrevGeo;
layout(set = 1, binding = 6, rgba16f) uniform image2D uHist;     // rgb accumulated, a history length
layout(set = 1, binding = 7, rgba16f) uniform image2D uAcc;
layout(set = 1, binding = 8, rgba16f) uniform image2D uTmpA;
layout(set = 1, binding = 9, rgba16f) uniform image2D uTmpB;
layout(set = 1, binding = 10, rgba16f) uniform image2D uOut;     // rgb irradiance (lux), a view distance
layout(std430, set = 1, binding = 11) buffer SsgiList { uint cnt[4]; uint entries[]; } SL;
#define SSGI_HIZ_LEVELS 7
layout(set = 1, binding = 12, r32f) uniform writeonly image2D uHizMip[SSGI_HIZ_LEVELS];

layout(push_constant) uniform Push { ivec4 p; } pc;

float ssgiDepth(ivec2 q) {
    q = clamp(q, ivec2(0), textureSize(uDepth, 0) - 1);
    float d = texelFetch(uDepth, q, 0).r;
    return d >= 0.0 && d <= 1.0 ? d : 0.0;
}

vec3 ssgiWorld(ivec2 q, float dz) {
    vec2 uv = (vec2(q) + 0.5) / vec2(textureSize(uDepth, 0));
    vec4 w = F.invViewProj * vec4(uv * 2.0 - 1.0, dz, 1.0);
    return w.xyz / w.w;
}
#endif
