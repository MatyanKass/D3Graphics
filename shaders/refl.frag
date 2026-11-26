#version 450
#extension GL_GOOGLE_include_directive : require
// Planar reflection (room seen in the window glass): full material and direct light,
// no screen-space terms (they belong to the main view).
#define D3_FRAGMENT_DERIVATIVES
#include "lighting.glsl"
#include "materials.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;
layout(location = 0) out vec4 outColor;

void main() {
    if (dot(F.reflPlane.xyz, vWorld) + F.reflPlane.w < 0.0) discard;  // behind the mirror
    Surface s;
    s.P = vWorld;
    s.N = normalize(vNormal);
    if (!gl_FrontFacing) s.N = -s.N;
    // View direction from the mirrored camera (the reflection of the real one).
    vec3 cam = F.camPos.xyz - 2.0 * (dot(F.reflPlane.xyz, F.camPos.xyz) + F.reflPlane.w) * F.reflPlane.xyz;
    s.V = normalize(cam - vWorld);
    evalMaterialUv(vMaterial, vWorld, vUv, s.N, s.albedo, s.rough, s.metal, s.emission);
    s.rough = clamp(s.rough, 0.02, 1.0);
    s.transmission = materialTransmission(vMaterial);
    vec3 L = shade(s, gl_FragCoord.xy, 1.0);
    outColor = vec4(min(L * E.exposure, vec3(60000.0)), 1.0);
}
