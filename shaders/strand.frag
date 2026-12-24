#version 450
#extension GL_GOOGLE_include_directive : require
// Pile strand shading: the base material (texture under the root) with self-shadowing
// towards the root (light reaching the bottom of the pile is mostly absorbed).
#define D3_FRAGMENT_DERIVATIVES
#include "lighting.glsl"
#include "materials.glsl"
#include "pile.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;
layout(location = 4) in float vT;
layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 1) uniform sampler2D uAo;

void main() {
    Surface s;
    s.P = vWorld;
    s.N = normalize(vNormal);
    s.V = normalize(F.camPos.xyz - vWorld);
    vec3 nDummy = s.N;
    evalMaterialUv(vMaterial, vWorld, vUv, nDummy, s.albedo, s.rough, s.metal, s.emission);
    s.rough = max(s.rough, 0.6);
    s.metal = 0.0;
    s.transmission = 0.0;
    // The lower part of each strand sits inside the pile and gets little light; the tip
    // is a touch brighter (fibre ends catch light). F.info.z is not available here, so
    // use a fixed physically-motivated profile.
    float rootDark = mix(0.45, 1.0, smoothstep(0.0, 0.7, vT));
    s.albedo *= rootDark * (1.0 + 0.12 * vT);
    vec2 uv = gl_FragCoord.xy * F.screen.zw;
    // Screen-space AO between neighbouring strands is noise (each strand occludes the next
    // in the depth buffer): keep only a little of it for large occluders (under a bed),
    // the in-pile darkening is the root profile above.
    float ao = mix(1.0, aoMultiBounce(textureLod(uAo, uv, 0.0).r, s.albedo), 0.3);
    vec3 L = shade(s, gl_FragCoord.xy, ao * rootDark);
    outColor = vec4(forFrame(min(L * E.exposure, vec3(60000.0)), gl_FragCoord.xy), 1.0);
}
