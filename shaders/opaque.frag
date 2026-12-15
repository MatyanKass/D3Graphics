#version 450
#extension GL_GOOGLE_include_directive : require
#define D3_FRAGMENT_DERIVATIVES
#define D3_SSR
#define D3_RT_SHADOW_MASK
#include "lighting.glsl"
#include "materials.glsl"
#include "probes.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;

layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 1) uniform sampler2D uAo;   // full or half resolution
layout(set = 1, binding = 2) uniform sampler2D uGi;   // half resolution, one-bounce sun (lux)

void main() {
    Surface s;
    s.P = vWorld;
    s.N = normalize(vNormal);
    if (!gl_FrontFacing) s.N = -s.N;
    s.V = normalize(F.camPos.xyz - vWorld);
    evalMaterialUv(vMaterial, vWorld, vUv, s.N, s.albedo, s.rough, s.metal, s.emission);
    s.rough = clamp(s.rough, 0.02, 1.0);
    s.transmission = materialTransmission(vMaterial);
    // AO: 4-tap blur weighted by depth similarity (no darkening across silhouettes).
    // Reverse-Z infinite projection: view depth ~ 1/d, so depth ratios are scale-free.
    vec2 uv = gl_FragCoord.xy * F.screen.zw;
    vec2 at = 1.0 / vec2(textureSize(uAo, 0));
    float dC = max(textureLod(uSceneDepth, uv, 0.0).r, 1e-6);
    float ao = 0.0, aw = 0.0;
    for (int k = 0; k < 4; ++k) {
        vec2 o = vec2((k & 1) == 0 ? -0.75 : 0.75, (k & 2) == 0 ? -0.75 : 0.75) * at;
        float dT = max(textureLod(uSceneDepth, uv + o, 0.0).r, 1e-6);
        float w = exp(-abs(dC / dT - 1.0) * 60.0) + 1e-3;
        ao += textureLod(uAo, uv + o, 0.0).r * w;
        aw += w;
    }
    ao /= aw;
    // GI is quarter resolution: 3x3 depth-aware filter while upsampling (no light
    // bleeding across silhouettes).
    vec2 gt = 1.0 / vec2(textureSize(uGi, 0));
    float myDist = length(vWorld - F.camPos.xyz);
    vec3 gi = vec3(0.0);
    float gw = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            vec4 g = textureLod(uGi, uv + vec2(x, y) * gt, 0.0);
            float w = exp(-abs(g.a - myDist) / (0.03 * myDist + 0.01)) * (x == 0 && y == 0 ? 2.0 : 1.0);
            gi += g.rgb * w;
            gw += w;
        }
    gi /= max(gw, 1e-4);
    ao = aoMultiBounce(ao, (1.0 - s.metal) * s.albedo);
    if (F.probeOrigin.w > 0.5 && insideRoom(s.P) && probesInGrid(s.P)) {
        vec4 pe = probeIrradiance(s.P, s.N, s.V);
        gProbeOn = pe.w > 0.5;
        gProbeE = pe.rgb;
    }
    vec3 L = shade(s, gl_FragCoord.xy, ao);
    if (F.probeOrigin.w > 2.5) {  // debug: probe irradiance only (white surface), 4 = geometric normal
        vec3 Nd = F.probeOrigin.w > 3.5 ? normalize(gl_FrontFacing ? vNormal : -vNormal) : s.N;
        L = probeIrradiance(s.P, Nd, s.V).rgb / PI;
    }
    L += (1.0 - s.metal) * s.albedo / PI * gi * F.giParams.w * mix(1.0, ao, 0.5);
    outColor = vec4(min(L * E.exposure, vec3(60000.0)), 1.0);
}
