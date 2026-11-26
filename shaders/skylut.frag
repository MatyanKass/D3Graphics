#version 450
#extension GL_GOOGLE_include_directive : require
// Sky-view LUT: absolute sky radiance (cd/m2) per direction.
#include "atmosphere.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 d = skyLutDir(vUv);
    vec3 L = skyRadiance(d, F.sunDir.xyz, 20, 8);
    outColor = vec4(L * 1e-3, 1.0);  // stored in kcd/m2 to stay inside fp16 range
}
