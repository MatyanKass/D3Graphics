#version 450
#extension GL_GOOGLE_include_directive : require
// Reflective shadow map (Dachsbacher & Stamminger 2005). Stores the flux each texel
// reflects per unit of *projected* area: albedo * E_sun (lux). Reflected flux of a
// texel = that * its projected area, independent of the incidence angle.
#include "lighting.glsl"
#include "materials.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) flat in uint vMaterial;
layout(location = 3) in vec2 vUv;
layout(location = 0) out vec4 outFlux;
layout(location = 1) out vec4 outNormal;

void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 albedo, emission;
    float rough, metal;
    evalMaterialUv(vMaterial, vWorld, vUv, N, albedo, rough, metal, emission);
    float lit = dot(N, F.sunDir.xyz) > 0.0 ? 1.0 : 0.0;
    vec3 E = F.sunRadiance.rgb * (insideRoom(vWorld) ? F.windowMin.w : 1.0);
    outFlux = vec4(albedo * (1.0 - metal) * E * lit, 1.0);
    outNormal = vec4(N * 0.5 + 0.5, 1.0);
}
