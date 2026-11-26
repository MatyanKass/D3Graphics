#version 450
#extension GL_GOOGLE_include_directive : require
#include "lighting.glsl"
#include "materials.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;

layout(location = 0) out vec4 outColor;

void main() {
    Surface s;
    s.P = vWorld;
    s.N = normalize(vNormal);
    if (!gl_FrontFacing) s.N = -s.N;
    s.V = normalize(F.camPos.xyz - vWorld);
    evalMaterial(vMaterial, vWorld, s.N, s.albedo, s.rough, s.metal, s.emission);
    s.rough = clamp(s.rough, 0.02, 1.0);
    vec3 L = shade(s, gl_FragCoord.xy);
    outColor = vec4(min(L * E.exposure, vec3(60000.0)), 1.0);
}
