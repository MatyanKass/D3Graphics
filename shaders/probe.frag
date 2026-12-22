#version 450
#extension GL_GOOGLE_include_directive : require
// The surroundings of the glass: full material and light, no screen-space terms. Alpha: distance (m).
#define D3_FRAGMENT_DERIVATIVES
#include "lighting.glsl"
#include "materials.glsl"
layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;
layout(location = 0) out vec4 outColor;
void main() {
    if (materialOpacity(vMaterial, vUv) < 0.5) discard;
    Surface s;
    s.P = vWorld;
    s.N = normalize(vNormal);
    vec3 v = F.glassProbe.xyz - vWorld;
    s.V = normalize(v);
    if (dot(s.N, s.V) < 0.0) s.N = -s.N;  // no winding here: cube faces mirror it
    evalMaterialUv(vMaterial, vWorld, vUv, s.N, s.albedo, s.rough, s.metal, s.emission);
    s.rough = clamp(s.rough, 0.02, 1.0);
    s.transmission = materialTransmission(vMaterial);
    outColor = vec4(min(shade(s, gl_FragCoord.xy, 1.0) * E.exposure, vec3(60000.0)), length(v));
}
