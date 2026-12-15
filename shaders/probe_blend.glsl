// SPIKE gi-probes: blends this frame's probe rays into the atlases (one workgroup per updated
// probe, one invocation per texel including the 1-texel border). Hysteresis over updates;
// the irradiance variant also relocates / disables probes stuck in geometry and reports how
// much each probe changed (CPU uses it to prioritise the next updates).
// Define PROBE_DEPTH for the visibility (distance moments) variant.
#define D3_PROBE_STATE_WRITE
#include "probes.glsl"

#ifdef PROBE_DEPTH
#define TN 18
const int N = kProbeDepthN;
layout(set = 1, binding = 3, rgba16f) uniform image2D uOut;
#else
#define TN 10
const int N = kProbeIrrN;
layout(set = 1, binding = 2, rgba16f) uniform image2D uOut;
#endif
layout(local_size_x = TN, local_size_y = TN) in;
layout(std430, set = 1, binding = 0) readonly buffer ProbeRays { vec4 probeRay[]; };
layout(std430, set = 1, binding = 1) readonly buffer ProbeList { uint probeList[]; };
layout(std430, set = 1, binding = 5) buffer ProbeDelta { float probeDelta[]; };

shared vec4 sRay[256];
shared vec3 sDir[256];
shared float sNew[TN * TN], sOld[TN * TN];

void main() {
    uint slot = gl_WorkGroupID.x;
    uint entry = probeList[slot];
    int p = int(entry & 0x7FFFFFFFu);
    bool first = (entry & 0x80000000u) != 0u;
    uint rays = min(uint(F.probeCounts.w + 0.5), 256u);
    uint tid = gl_LocalInvocationIndex;
    for (uint r = tid; r < rays; r += uint(TN * TN)) {
        sRay[r] = probeRay[slot * uint(F.probeCounts.w + 0.5) + r];
        sDir[r] = probeRayDir(r, uint(F.probeCounts.w + 0.5));
    }
    barrier();
    ivec2 t = ivec2(gl_LocalInvocationID.xy);
    ivec2 src = t;
    bool bx = t.x == 0 || t.x == N + 1, by = t.y == 0 || t.y == N + 1;
    if (bx && by) src = ivec2(t.x == 0 ? N : 1, t.y == 0 ? N : 1);
    else if (by) src = ivec2(N + 1 - t.x, t.y == 0 ? 1 : N);
    else if (bx) src = ivec2(t.x == 0 ? 1 : N, N + 1 - t.y);
    vec3 dir = octDecode(((vec2(src) - 0.5) / float(N)) * 2.0 - 1.0);
    ivec2 texel = probeTile(p) * (N + 2) + t;
    vec4 old = imageLoad(uOut, texel);
    // Texels never written yet (alpha 0) take the new value as is.
    float h = first || old.a < 0.5 ? 0.0 : F.probeParams.x;
#ifdef PROBE_DEPTH
    float maxD = F.probeSpacing.w;
    vec2 sum = vec2(0.0);
    float ws = 0.0;
    for (uint r = 0u; r < rays; ++r) {
        float w = pow(max(0.0, dot(dir, sDir[r])), 50.0);
        float d = min(abs(sRay[r].w), maxD);
        sum += w * vec2(d, d * d);
        ws += w;
    }
    if (ws > 1e-5) imageStore(uOut, texel, vec4(mix(sum / ws, old.rg, h), 0.0, 1.0));
#else
    vec3 sum = vec3(0.0);
    float ws = 0.0;
    for (uint r = 0u; r < rays; ++r) {
        if (sRay[r].w < 0.0) continue;  // back faces carry no light
        float w = max(0.0, dot(dir, sDir[r]));
        sum += w * sRay[r].rgb;
        ws += w;
    }
    vec3 E = ws > 1e-5 ? PI * sum / ws * kProbeScale : vec3(0.0);
    vec3 nv = min(mix(E, old.rgb, h), vec3(60000.0));
    imageStore(uOut, texel, vec4(nv, 1.0));
    bool interior = !bx && !by;
    sNew[tid] = interior ? luma(nv) : 0.0;
    sOld[tid] = interior ? luma(old.rgb) : 0.0;
    barrier();
    if (tid == 0u) {
        float dn = 0.0, so = 0.0;
        for (int k = 0; k < TN * TN; ++k) {
            dn += abs(sNew[k] - sOld[k]);
            so += sOld[k];
        }
        probeDelta[slot] = first ? 1.0 : dn / max(so, 1e-4);
        // Relocation: a probe that sees many back faces is inside a solid - step it out
        // through the nearest back face; one too close to a surface is pushed away from it.
        int back = 0;
        float cb = 1e9, cf = 1e9;
        vec3 cbDir = vec3(0.0), cfDir = vec3(0.0);
        for (uint r = 0u; r < rays; ++r) {
            float tt = sRay[r].w;
            if (tt < 0.0) {
                ++back;
                if (-tt * 5.0 < cb) { cb = -tt * 5.0; cbDir = sDir[r]; }
            } else if (tt < cf) { cf = tt; cfDir = sDir[r]; }
        }
        vec3 sp = F.probeSpacing.xyz;
        float minS = min(sp.x, min(sp.y, sp.z));
        vec4 st = probeState[p];
        vec3 off = st.xyz;
        float frac = float(back) / float(max(rays, 1u));
        if (frac > 0.25) off += cbDir * (cb + 0.05 * minS);
        else if (cf < 0.2 * minS) off -= cfDir * (0.2 * minS - cf);
        off = clamp(off, -0.45 * sp, 0.45 * sp);
        probeState[p] = vec4(off, frac > 0.25 ? 0.0 : 1.0);
    }
#endif
}
