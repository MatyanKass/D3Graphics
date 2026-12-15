// SPIKE gi-probes: probe ray tracing, shared by both backends. One ray per invocation:
// x = ray of the probe, y = position in this frame's update list. Writes radiance (absolute,
// cd/m2) and hit distance (negative: back face, i.e. the probe is inside geometry).
#ifndef D3_RT_PROBE_GLSL
#define D3_RT_PROBE_GLSL
#include "probes.glsl"

layout(std430, set = 1, binding = 10) writeonly buffer ProbeRays { vec4 probeRay[]; };
layout(std430, set = 1, binding = 11) readonly buffer ProbeList { uint probeList[]; };

// Sky seen by a probe ray (no sun disk: the sun is direct light at the hit points).
vec3 probeSky(vec3 o, vec3 d) {
    vec3 L = skyLut(d);
    return insideRoom(o) ? L * F.windowMax.w : L;
}

// Diffuse radiance leaving a hit point towards the probe: emission, sun (shadow ray), lamp
// (its shadow map), and the previous probe irradiance there (multiple bounces).
vec3 probeShadeHit(HitInfo hi, vec3 d) {
    vec3 Ng = dot(hi.Ng, d) > 0.0 ? -hi.Ng : hi.Ng;
    vec3 N = dot(hi.Ns, d) > 0.0 ? -hi.Ns : hi.Ns;
    vec3 albedo, emission;
    float rough, metal;
    evalMaterialUv(hi.material, hi.P, hi.uv, N, albedo, rough, metal, emission);
    vec3 diff = (1.0 - metal) * albedo;
    vec3 col = emission;
    bool inside = insideRoom(hi.P);
    vec3 L = F.sunDir.xyz;
    float NoL = dot(N, L);
    if (F.sunDir.y > -0.02 && NoL > 0.0 && dot(Ng, L) > 0.0) {
        float eps = 2e-3;
        if (!rtOccluded(hi.P + Ng * eps, L, 0.0, 1e4, RT_MASK_OPAQUE_SHADOW)) {
            vec3 E = F.sunIlluminance.rgb * (inside ? F.windowMin.w : 1.0);
            col += diff / PI * E * NoL;
        }
    }
    if (F.lampIntensity.w > 0.5) {
        vec3 dl = F.lampPos.xyz - hi.P;
        float dist2 = max(dot(dl, dl), 1e-4);
        vec3 Ld = dl * inversesqrt(dist2);
        float emitCos = F.lampDir.w > 0.5 ? max(0.0, dot(-Ld, F.lampDir.xyz)) : 1.0;
        float nl = dot(N, Ld);
        if (emitCos > 0.0 && nl > 0.0)
            col += diff / PI * F.lampIntensity.rgb * emitCos / dist2 * nl * lampShadow(hi.P, N, vec2(0.0));
    }
    if (inside && probesInGrid(hi.P)) {
        vec4 pe = probeIrradiance(hi.P, N, -d);
        col += diff / PI * pe.rgb;
    } else if (!inside) {
        col += diff / PI * ambientCube(N);
    }
    return col;
}

void rtProbeMain(uvec2 id) {
    uint rays = uint(F.probeCounts.w + 0.5);
    if (id.x >= rays || id.y >= uint(F.probeParams.w + 0.5)) return;
    int p = int(probeList[id.y] & 0x7FFFFFFFu);
    vec3 o = probePos(p);
    vec3 d = probeRayDir(id.x, rays);
    vec4 outv;
    Hit h;
    if (!rtTraceClosest(o, d, 0.0, 1e4, RT_MASK_OPAQUE, h)) {
        outv = vec4(probeSky(o, d), 1e4);
    } else {
        HitInfo hi = rtDecode(h);
        bool twoSided = (hi.flags & 2u) != 0u;
        if (!twoSided && dot(hi.Ng, d) > 0.0) outv = vec4(0.0, 0.0, 0.0, -0.2 * h.t);  // inside a solid
        else outv = vec4(min(probeShadeHit(hi, d), vec3(1e5)), h.t);
    }
    probeRay[id.y * rays + id.x] = outv;
}
#endif
