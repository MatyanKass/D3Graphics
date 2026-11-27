#version 450
#extension GL_GOOGLE_include_directive : require
// Water droplets in flight: one unit sphere per droplet, instanced. Droplets live in the
// water buffer after the height field (x, y, z, radius in the water body's local space).
#include "common.glsl"
#include "water.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;   // index of the first droplet float in Wt.h
} pc;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out float vRadius;

void main() {
    int b = int(pc.flags) + gl_InstanceIndex * 4;
    vec4 d = vec4(Wt.h[b], Wt.h[b + 1], Wt.h[b + 2], Wt.h[b + 3]);
    vec4 w = Wt.toWorld * vec4(d.xyz + inPos * d.w, 1.0);
    vWorld = w.xyz;
    vNormal = normalize(mat3(Wt.toWorld) * inPos);
    vRadius = d.w;
    gl_Position = F.viewProj * w;
}
