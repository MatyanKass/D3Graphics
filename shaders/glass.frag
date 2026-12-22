#version 450
#extension GL_GOOGLE_include_directive : require
// Thin flat glass pane (and, with RenderSettings::glassQuality = 0, any glass): Fresnel reflection of what the pane faces, the rest
// transmitted by blending (src = reflected radiance, dst *= transmittance).
// A flat pane shifts the image by ~1 mm, so no refraction offset is applied.
#define D3_SSR
#include "lighting.glsl"
#include "materials.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;

layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 7) uniform sampler2D uReflection;  // planar reflection (pre-exposed)

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(F.camPos.xyz - vWorld);
    if (dot(N, V) < 0.0) N = -N;
    float cosI = clamp(dot(N, V), 0.0, 1.0);
    // Dielectric Fresnel, n = 1.52, unpolarised; two surfaces (thin slab).
    float n = 1.52;
    float sinT2 = (1.0 - cosI * cosI) / (n * n);
    float cosT = sqrt(max(0.0, 1.0 - sinT2));
    float rs = sq((cosI - n * cosT) / (cosI + n * cosT));
    float rp = sq((n * cosI - cosT) / (n * cosI + cosT));
    float R1 = 0.5 * (rs + rp);
    float T1 = 1.0 - R1;
    float absorb = exp(-0.004 / max(cosT, 0.2) * luma(mats[vMaterial].glass.rgb));  // 4 mm
    float R = R1 + T1 * T1 * R1 * absorb * absorb / (1.0 - R1 * R1 * absorb * absorb);
    float T = T1 * T1 * absorb / (1.0 - R1 * R1 * absorb * absorb);

    // The window pane (a big plane at the glass z inside the opening) mirrors the room via
    // the planar reflection; every other glass object (tumblers, picture glass, vases) is
    // lit like any glossy dielectric: sun, lamp and window highlights, SSR, room average.
    float gz = F.bloom.z;
    bool pane = gz != 0.0 && abs(vWorld.z - gz) < 0.03 && abs(N.z) > 0.9 &&
                all(greaterThan(vWorld.xy, F.windowMin.xy - 0.15)) && all(lessThan(vWorld.xy, F.windowMax.xy + 0.15));
    vec3 refl;
    if (pane) {
        vec3 Rdir = reflect(-V, N);
        bool fromInside = V.z < 0.0;  // looking out of the room (pane normal is +Z)
        vec3 env;
        if (fromInside) {
            env = F.indirect.rgb / PI;            // room reflected in the pane
            if (F.reflPlane.w != 0.0) {
                vec3 pr = textureLod(uReflection, gl_FragCoord.xy * F.screen.zw, 0.0).rgb / max(E.exposure, 1e-12);
                env = pr;
            } else {
                vec4 rr = traceSSR(vWorld, Rdir, 0.0, gl_FragCoord.xy);
                env = mix(env, rr.rgb, rr.a);
            }
        } else {
            env = skyLut(normalize(vec3(Rdir.x, max(Rdir.y, 0.01), Rdir.z)));
        }
        refl = env * R;
    } else {
        Surface s;
        s.P = vWorld; s.N = N; s.V = V;
        s.albedo = vec3(0.0); s.rough = 0.04; s.metal = 0.0; s.emission = vec3(0.0); s.transmission = 0.0;
        // shade() uses F0 = 0.04 for one interface; scale to the two-surface slab.
        refl = shade(s, gl_FragCoord.xy, 1.0) * (R / mix(0.04, 1.0, pow(1.0 - cosI, 5.0)));
    }
    outColor = vec4(min(refl * E.exposure, vec3(60000.0)), T);
}
