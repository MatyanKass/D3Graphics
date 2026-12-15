// SSGI spike: selective RT fallback. Re-traces up to F.ssgi.y queued "uncertain" SSGI rays
// (same direction as the screen-space ray), nearest view-depth bucket first. Hit -> RT shading
// of the hit point (sun with shadow ray, window, lamp, uniform interreflection estimate);
// miss (left the room through the window / to the sky) -> 0: that light is direct in shade().
#ifndef D3_RT_GI_GLSL
#define D3_RT_GI_GLSL
#include "rt_core.glsl"
#include "ssgi_ray.glsl"

layout(std430, set = 1, binding = 10) buffer SsgiListRt { uint cnt[4]; uint entries[]; } SLR;
layout(set = 1, binding = 11, rgba16f) uniform image2D uSsgiRaw;
layout(set = 1, binding = 12, rgba16f) uniform image2D uSsgiGeo;

void rtGiMain(uint i) {
    if (i >= uint(F.ssgi.y)) return;
    ivec2 sz = imageSize(uSsgiRaw);
    uint cap = uint(sz.x * sz.y);
    uint idx = i;
    int b = 0;
    for (; b < 4; ++b) {
        uint c = min(SLR.cnt[b], cap);
        if (idx < c) break;
        idx -= c;
    }
    if (b >= 4) return;
    uint e = SLR.entries[uint(b) * cap + idx];
    ivec2 px = ivec2(e & 0xFFFFu, e >> 16);
    vec4 g = imageLoad(uSsgiGeo, px);
    ivec2 q = px * 2;
    float dz = rtDepthAt(q);
    if (dz <= 0.0 || g.w <= 0.0) return;
    vec3 P = rtWorldFromDepth(q, dz);
    vec3 N = normalize(g.xyz);
    vec3 d = ssgiRayDir(px, N);
    float dist = distance(P, F.camPos.xyz);
    Hit h;
    vec3 L = vec3(0.0);
    if (rtTraceClosest(P + N * (0.005 + 0.002 * dist), d, 0.0, 1e4, RT_MASK_OPAQUE, h)) {
        HitInfo hi = rtDecode(h);
        L = rtShade(hi, d, px);
        float lum = luma(L) * E.exposure;
        if (lum > 32.0) L *= 32.0 / lum;
    }
    if (any(isnan(L))) L = vec3(0.0);
    imageStore(uSsgiRaw, px, vec4(PI * L, 2.0));
}
#endif
