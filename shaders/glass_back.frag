#version 450
#extension GL_GOOGLE_include_directive : require
// Back faces of solid glass: view-space normal; depth goes to the depth target. Used by glass_refract.frag.
// Flag bit 0: second layer, only faces farther away than the first layer's.
#include "common.glsl"
layout(location = 1) in vec3 vNormal;
layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;
} pc;
layout(set = 1, binding = 2) uniform sampler2D uBackDepth;
layout(location = 0) out vec2 outNormal;
void main() {
    if ((pc.flags & 1u) != 0u && gl_FragCoord.z >= texelFetch(uBackDepth, ivec2(gl_FragCoord.xy), 0).r * (1.0 - 2e-6)) discard;
    vec3 n = mat3(F.view) * normalize(vNormal);
    n.z = min(n.z, 0.0);  // interpolated normals at the outline
    outNormal = normalize(n).xy;
}
