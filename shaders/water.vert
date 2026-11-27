#version 450
#extension GL_GOOGLE_include_directive : require
// Water surface: a grid displaced by the height field, plus a skirt down the sides.
#include "common.glsl"
#include "water.glsl"

layout(location = 0) in vec3 inPos;     // x, z = sample coordinates; y = 1 on the surface, 0 at the bottom
layout(location = 1) in vec3 inNormal;  // (0,1,0) for the surface, outward for the sides
layout(location = 2) in vec2 inUv;      // x = 1 on the sides

layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;
} pc;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec3 vInfo;   // depth of water here (m), surface curvature (1/m), side flag
layout(location = 3) out vec3 vLocal;

void main() {
    ivec2 c = ivec2(inPos.xz + 0.5);
    vec2 n = Wt.size.zw;
    vec2 cell = Wt.size.xy / (n - 1.0);
    float h = waterH(c);
    float hl = waterH(c + ivec2(-1, 0)), hr = waterH(c + ivec2(1, 0));
    float hd = waterH(c + ivec2(0, -1)), hu = waterH(c + ivec2(0, 1));
    vec3 local = vec3((inPos.x / (n.x - 1.0) - 0.5) * Wt.size.x, inPos.y > 0.5 ? h : 0.0,
                      (inPos.z / (n.y - 1.0) - 0.5) * Wt.size.y);
    vec3 nl = inUv.x > 0.5 ? inNormal
                           : normalize(vec3(-(hr - hl) / (2.0 * cell.x), 1.0, -(hu - hd) / (2.0 * cell.y)));
    float lap = (waterH(c + ivec2(-3, 0)) + waterH(c + ivec2(3, 0)) - 2.0 * h) / (9.0 * cell.x * cell.x) +
                (waterH(c + ivec2(0, -3)) + waterH(c + ivec2(0, 3)) - 2.0 * h) / (9.0 * cell.y * cell.y);
    vec4 w = pc.model * vec4(local, 1.0);
    vWorld = w.xyz;
    vNormal = normalize(mat3(pc.model) * nl);
    vInfo = vec3(h, lap, inUv.x);
    vLocal = local;
    gl_Position = F.viewProj * w;
}
