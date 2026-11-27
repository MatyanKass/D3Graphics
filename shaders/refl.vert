#version 450
#extension GL_GOOGLE_include_directive : require
// Mirrored view for the planar reflection of the window glass.
#include "common.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;
} pc;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv;
layout(location = 3) flat out uint vMaterial;

void main() {
    vec4 w = pc.model * vec4(inPos, 1.0);
    vWorld = w.xyz;
    vNormal = normalize(mat3(pc.model) * inNormal);
    vUv = inUv;
    vMaterial = pc.material;
    gl_Position = F.reflViewProj * w;
}
