// SSGI spike: per-pixel ray generation shared by the screen-space tracer (ssgi_trace.comp)
// and the selective RT fallback (rt_gi.glsl). No bindings: needs only F from common.glsl.
#ifndef D3_SSGI_RAY_GLSL
#define D3_SSGI_RAY_GLSL

uint ssgiHash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Cosine-weighted direction around N for half-resolution pixel px, this frame.
// IGN + golden-ratio frame offsets: low discrepancy over a small neighbourhood and time.
vec3 ssgiRayDir(ivec2 px, vec3 N) {
    float fr = mod(F.taa.z, 1024.0);
    float u1 = fract(ign(vec2(px)) + fr * 0.6180339887);
    float u2 = fract(float(ssgiHash(uint(px.x) * 7919u + uint(px.y) * 104729u) >> 8) * (1.0 / 16777216.0) + fr * 0.7548776662);
    float r = sqrt(u1);
    float ph = 6.2831853 * u2;
    vec3 t = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0)));
    vec3 b = cross(N, t);
    return normalize(t * (r * cos(ph)) + b * (r * sin(ph)) + N * sqrt(max(0.0, 1.0 - u1)));
}

// Priority bucket for the RT fallback: near the camera first.
uint ssgiBucket(float viewDepth) {
    return viewDepth < 1.5 ? 0u : (viewDepth < 3.0 ? 1u : (viewDepth < 6.0 ? 2u : 3u));
}
#endif
