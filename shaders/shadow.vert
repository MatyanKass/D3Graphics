#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 inPos;

layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;
} pc;

void main() { gl_Position = F.shadowViewProj * (pc.model * vec4(inPos, 1.0)); }
