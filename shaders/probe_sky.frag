#version 450
#extension GL_GOOGLE_include_directive : require
// Sky of a cube face, without the sun disk (far smaller than a texel; glass_refract.frag adds it).
#include "lighting.glsl"
layout(location = 0) in vec2 vUv;
layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;  // face
} pc;
layout(location = 0) out vec4 outColor;
void main() {
    // rows 0, 1 and 3 of the face matrix are its right, down and forward axes
    mat4 m = F.probeViewProj[pc.flags];
    vec2 q = vUv * 2.0 - 1.0;
    vec3 r = vec3(m[0][0], m[1][0], m[2][0]), u = vec3(m[0][1], m[1][1], m[2][1]), f = vec3(m[0][3], m[1][3], m[2][3]);
    outColor = vec4(min(skyLut(normalize(f + r * q.x + u * q.y)) * E.exposure, vec3(60000.0)), 1e4);
}
