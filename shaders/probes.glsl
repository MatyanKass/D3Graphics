// SPIKE (spike/gi-probes): DDGI-style irradiance probes. A regular grid over the room,
// per probe an octahedral irradiance tile (8x8 + 1 border) and a visibility tile with the
// mean distance and mean squared distance (16x16 + 1 border, Chebyshev test). Rays are
// traced by rt_probe.glsl, blended over frames by probe_blend.glsl, sampled here.
#ifndef D3_PROBES_GLSL
#define D3_PROBES_GLSL
#include "common.glsl"

layout(set = 0, binding = 12) uniform sampler2D uProbeIrr;    // rgba16f, irradiance * kProbeScale
layout(set = 0, binding = 13) uniform sampler2D uProbeDepth;  // rgba16f, rg = mean distance, mean distance^2
#ifdef D3_PROBE_STATE_WRITE
layout(std430, set = 0, binding = 14) buffer ProbeStateBuf { vec4 probeState[]; };  // xyz offset, w active
#else
layout(std430, set = 0, binding = 14) readonly buffer ProbeStateBuf { vec4 probeState[]; };
#endif

const int kProbeIrrN = 8;      // interior texels per side
const int kProbeDepthN = 16;
const float kProbeScale = 0.01;  // stored irradiance = lux * kProbeScale (fp16 range)

float probeSignNZ(float x) { return x >= 0.0 ? 1.0 : -1.0; }
vec2 probeSignNZ(vec2 v) { return vec2(probeSignNZ(v.x), probeSignNZ(v.y)); }

vec2 octEncode(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 p = n.xy;
    if (n.z < 0.0) p = (1.0 - abs(p.yx)) * probeSignNZ(p);
    return p;
}
vec3 octDecode(vec2 p) {
    vec3 n = vec3(p, 1.0 - abs(p.x) - abs(p.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * probeSignNZ(n.xy);
    return normalize(n);
}

ivec3 probeCountsI() { return ivec3(F.probeCounts.xyz + 0.5); }
int probeIndex(ivec3 c) {
    ivec3 n = probeCountsI();
    return c.x + n.x * (c.y + n.y * c.z);
}
ivec3 probeCoord(int i) {
    ivec3 n = probeCountsI();
    return ivec3(i % n.x, (i / n.x) % n.y, i / (n.x * n.y));
}
vec3 probePos(int i) { return F.probeOrigin.xyz + vec3(probeCoord(i)) * F.probeSpacing.xyz + probeState[i].xyz; }

// Atlas: probeParams.z tiles per row.
ivec2 probeTile(int i) {
    int cols = int(F.probeParams.z + 0.5);
    return ivec2(i % cols, i / cols);
}
vec2 probeAtlasUv(int i, vec3 dir, int interior, vec2 atlasSize) {
    vec2 o = vec2(probeTile(i) * (interior + 2) + 1);
    vec2 t = o + (octEncode(dir) * 0.5 + 0.5) * float(interior);
    return t / atlasSize;
}

// Ray r of n for this frame: spherical Fibonacci, randomly rotated per frame.
vec3 probeRayDir(uint r, uint n) {
    float fr = float(r);
    float phi = 6.2831853 * fract(fr * 0.6180339887);
    float cosT = 1.0 - (2.0 * fr + 1.0) / float(n);
    float sinT = sqrt(max(0.0, 1.0 - cosT * cosT));
    return mat3(F.probeRot) * vec3(cos(phi) * sinT, sin(phi) * sinT, cosT);
}

bool probesInGrid(vec3 P) {
    // The grid box is the room box: keep a margin so surfaces on its faces (walls, floor,
    // ceiling) do not flip in and out with depth precision.
    vec3 lo = F.probeOrigin.xyz - 0.75 * F.probeSpacing.xyz;
    vec3 hi = F.probeOrigin.xyz + (F.probeCounts.xyz - 0.25) * F.probeSpacing.xyz;
    return all(greaterThanEqual(P, lo)) && all(lessThanEqual(P, hi));
}

// Irradiance (lux) at P for normal N, V = towards the viewer (or the ray origin).
// w = 0: no usable probe (caller falls back).
vec4 probeIrradiance(vec3 P, vec3 N, vec3 V) {
    vec3 sp = F.probeSpacing.xyz;
    ivec3 cnt = probeCountsI();
    float minS = min(sp.x, min(sp.y, sp.z));
    vec3 Pb = P + (N * 0.2 + V * 0.8) * (0.75 * minS) * F.probeParams.y;
    vec3 g = (Pb - F.probeOrigin.xyz) / sp;
    ivec3 base = clamp(ivec3(floor(g)), ivec3(0), cnt - 2);
    vec3 a = clamp(g - vec3(base), vec3(0.0), vec3(1.0));
    vec2 irrSize = vec2(textureSize(uProbeIrr, 0)), depSize = vec2(textureSize(uProbeDepth, 0));
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int k = 0; k < 8; ++k) {
        ivec3 o = ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
        int idx = probeIndex(base + o);
        vec4 st = probeState[idx];
        if (st.w < 0.5) continue;
        vec3 pp = F.probeOrigin.xyz + vec3(base + o) * sp + st.xyz;
        vec3 tri = mix(1.0 - a, a, vec3(o));
        float w = 1.0;
        vec3 toProbe = pp - P;
        float lt = length(toProbe);
        vec3 dirToProbe = lt > 1e-5 ? toProbe / lt : N;
        float wrap = (dot(dirToProbe, N) + 1.0) * 0.5;
        w *= wrap * wrap + 0.2;
        // Chebyshev visibility from the probe towards the biased point
        vec3 pb = Pb - pp;
        float dist = length(pb);
        vec2 m = textureLod(uProbeDepth, probeAtlasUv(idx, pb / max(dist, 1e-5), kProbeDepthN, depSize), 0.0).rg;
        float cheb = 1.0;
        if (dist > m.x && F.probeOrigin.w < 1.5) {  // w = 2: debug, no visibility test
            float var = abs(m.y - m.x * m.x);
            float d = dist - m.x;
            cheb = var / (var + d * d);
            cheb = max(cheb * cheb * cheb, 0.0);
        }
        w *= max(0.05, cheb);
        w = max(w, 1e-6);
        const float crush = 0.2;
        if (w < crush) w *= w * w / (crush * crush);
        w *= tri.x * tri.y * tri.z;
        vec3 e = textureLod(uProbeIrr, probeAtlasUv(idx, N, kProbeIrrN, irrSize), 0.0).rgb;
        sum += e * w;
        wsum += w;
    }
    if (wsum <= 1e-8) return vec4(0.0);
    return vec4(sum / wsum / kProbeScale, 1.0);
}

#endif
