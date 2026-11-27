#version 450
#extension GL_GOOGLE_include_directive : require
// One instance = one cell of the pile grid around the camera; 6 vertices per strand.
// Strand roots are hashed from (cell, index): stable in world space as the camera moves.
#include "common.glsl"
#include "pile.glsl"

layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;   // pile index
} pc;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv;
layout(location = 3) flat out uint vMaterial;
layout(location = 4) out float vT;
invariant gl_Position;

void main() {
    Pile p = piles[pc.flags];
    vMaterial = uint(p.info.x + 0.5);
    int N = int(p.info.y + 0.5);
    float cell = p.size.z;
    int s = gl_VertexIndex / 6, corner = gl_VertexIndex % 6;
    vec3 camL = (p.toLocal * vec4(F.camPos.xyz, 1.0)).xyz;
    ivec2 c0 = ivec2(floor(camL.xz / cell)) - ivec2(N / 2);
    ivec2 ci = c0 + ivec2(gl_InstanceIndex % N, gl_InstanceIndex / N);
    uvec3 h = pcg3d(uvec3(uint(ci.x + 65536), uint(ci.y + 65536), uint(s)));
    vec3 r = vec3(h) / 4294967295.0;
    vec2 root = (vec2(ci) + r.xy) * cell;
    vec2 halfSize = p.size.xy * 0.5;
    float dist = length(vec3(root.x, 0.0, root.y) - camL);
    // Inside the patch, inside the radius, and thinned out with distance (keeps the
    // number of visible strands per pixel roughly constant).
    float R = p.strand.z;
    float keep = clamp(0.40 / max(dist, 0.05), 0.15, 1.0);
    bool alive = all(lessThan(abs(root), halfSize)) && dist < R && r.z < keep;
    if (!alive) { gl_Position = vec4(0.0, 0.0, -1.0, 1.0); vWorld = vec3(0.0); vNormal = vec3(0, 1, 0); vUv = vec2(0.0); vT = 0.0; return; }
    float fade = smoothstep(R, R * 0.6, dist);
    uvec3 h2 = pcg3d(h + 7u);
    vec3 q = vec3(h2) / 4294967295.0;
    float height = p.strand.x * (0.65 + 0.7 * q.x) * fade;
    float ang = q.y * 6.2831853;
    vec2 lean = vec2(cos(ang), sin(ang)) * p.strand.w * (0.4 + 0.6 * q.z);
    vec3 rootL = vec3(root.x, 0.0, root.y);
    vec3 tipL = rootL + vec3(lean.x * height, height, lean.y * height);
    vec3 rootW = (p.toWorld * vec4(rootL, 1.0)).xyz;
    vec3 tipW = (p.toWorld * vec4(tipL, 1.0)).xyz;
    vec3 upW = normalize(mat3(p.toWorld) * vec3(0, 1, 0));
    vec3 axis = tipW - rootW;
    vec3 V = normalize(F.camPos.xyz - rootW);
    vec3 side = cross(axis, V);
    float sl = length(side);
    side = sl > 1e-8 ? side / sl : vec3(1, 0, 0);
    float w = p.strand.y * 0.5;
    vec3 a = rootW - side * w, b = rootW + side * w, c = tipW + side * w * 0.35, d = tipW - side * w * 0.35;
    vec3 pos; float t;
    if (corner == 0) { pos = a; t = 0.0; }
    else if (corner == 1) { pos = b; t = 0.0; }
    else if (corner == 2) { pos = c; t = 1.0; }
    else if (corner == 3) { pos = a; t = 0.0; }
    else if (corner == 4) { pos = c; t = 1.0; }
    else { pos = d; t = 1.0; }
    // Fibre normal: mostly the surface normal (a pile is lit like the surface it forms),
    // tilted a little towards the viewer around the strand axis for per-fibre variation.
    vec3 tang = normalize(axis);
    vec3 nFace = normalize(V - tang * dot(V, tang));
    vNormal = normalize(upW + 0.3 * nFace + 0.15 * vec3(q.y - 0.5, 0.0, q.z - 0.5));
    vWorld = pos;
    vUv = vec2(dot(p.uvU.xyz, vec3(root, 1.0)), dot(p.uvV.xyz, vec3(root, 1.0)));
    vT = t;
    gl_Position = F.viewProj * vec4(pos, 1.0);
}
