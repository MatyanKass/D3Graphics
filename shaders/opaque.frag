#version 450
#extension GL_GOOGLE_include_directive : require
#define D3_FRAGMENT_DERIVATIVES
#define D3_SSR
#define D3_SWITCHES
#define D3_RT_SHADOW_MASK
#include "lighting.glsl"
#include "materials.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;

layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 1) uniform sampler2D uAo;   // full or half resolution
#ifndef D3_FLUX  // else the volume, see flux.glsl
layout(set = 1, binding = 2) uniform sampler2D uGi;   // half resolution, one-bounce sun (lux)
#endif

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
    float ao = 1.0;
    if (HAS(kHasAo, F.aoParams.z)) {
        vec2 at = 1.0 / vec2(textureSize(uAo, 0));
        float dC = max(textureLod(uSceneDepth, uv, 0.0).r, 1e-6);
        float aw = 0.0;
        ao = 0.0;
        for (int k = 0; k < 4; ++k) {
            vec2 o = vec2((k & 1) == 0 ? -0.75 : 0.75, (k & 2) == 0 ? -0.75 : 0.75) * at;
            float dT = max(textureLod(uSceneDepth, uv + o, 0.0).r, 1e-6);
            float w = exp(-abs(dC / dT - 1.0) * 60.0) + 1e-3;
            ao += textureLod(uAo, uv + o, 0.0).r * w;
            aw += w;
        }
        ao /= aw;
    }
#ifndef D3_FLUX
    // GI is quarter resolution: 3x3 depth-aware filter while upsampling (no light
    // bleeding across silhouettes).
    vec3 gi = vec3(0.0);
    if (HAS(kHasGi, F.giParams.z)) {
        vec2 gt = 1.0 / vec2(textureSize(uGi, 0));
        float myDist = length(vWorld - F.camPos.xyz);
        float gw = 0.0;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                vec4 g = textureLod(uGi, uv + vec2(x, y) * gt, 0.0);
                float w = exp(-abs(g.a - myDist) / (0.03 * myDist + 0.01)) * (x == 0 && y == 0 ? 2.0 : 1.0);
                gi += g.rgb * w;
                gw += w;
            }
        gi /= max(gw, 1e-4);
    }
#endif
    ao = aoMultiBounce(ao, (1.0 - s.metal) * s.albedo);
    vec3 L = shade(s, gl_FragCoord.xy, ao);
#ifndef D3_FLUX
    L += (1.0 - s.metal) * s.albedo / PI * gi * F.giParams.w * mix(1.0, ao, 0.5);
#endif
    outColor = vec4(forFrame(min(L * E.exposure, vec3(60000.0)), gl_FragCoord.xy), 1.0);
}
