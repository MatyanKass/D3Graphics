#version 450
#extension GL_GOOGLE_include_directive : require
// Screen-space ambient occlusion at half resolution (Alchemy AO, McGuire et al. 2011):
// A = max(0, 1 - 2*sigma/k * sum(max(0, v.n - beta*z) / (v.v + eps)))^kappa.
// Normals come from depth derivatives; the result multiplies only indirect light.
#include "common.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outAo;
layout(set = 1, binding = 0) uniform sampler2D uDepth;

// Reconstruct at the centre of the depth texel actually read, otherwise slanted
// planes get a position error that looks like occlusion (stripes on walls).
vec3 viewPos(vec2 uv) {
    vec2 sz = vec2(textureSize(uDepth, 0));
    uv = (floor(uv * sz) + 0.5) / sz;
    float d = textureLod(uDepth, uv, 0.0).r;
    // Without a far plane, w depends on the depth alone: a point is the eye plus a direction over the depth.
    vec2 p = uv * 2.0 - 1.0;
    vec3 dir = F.invViewProj[0].xyz * p.x + F.invViewProj[1].xyz * p.y + F.invViewProj[3].xyz;
    return F.camPos.xyz + dir / (F.invViewProj[2].w * max(d, 1e-7));
}


// Accurate normal from depth: per axis, use the neighbour whose depth is closer to the
// centre (avoids the blocky errors of dFdx/dFdy on small steps and silhouettes).
vec3 reconstructNormal(vec2 uv, vec3 P) {
    vec2 px = 1.0 / vec2(textureSize(uDepth, 0));
    float dc = textureLod(uDepth, uv, 0.0).r;
    float dl = textureLod(uDepth, uv - vec2(px.x, 0), 0.0).r, dr = textureLod(uDepth, uv + vec2(px.x, 0), 0.0).r;
    float dd = textureLod(uDepth, uv - vec2(0, px.y), 0.0).r, du = textureLod(uDepth, uv + vec2(0, px.y), 0.0).r;
    vec3 ddx = abs(dr - dc) < abs(dc - dl) ? viewPos(uv + vec2(px.x, 0)) - P : P - viewPos(uv - vec2(px.x, 0));
    vec3 ddy = abs(du - dc) < abs(dc - dd) ? viewPos(uv + vec2(0, px.y)) - P : P - viewPos(uv - vec2(0, px.y));
    return normalize(cross(ddx, ddy));
}

void main() {
    float d0 = textureLod(uDepth, vUv, 0.0).r;
    if (d0 <= 0.0 || F.aoParams.z < 0.5) { outAo = vec4(1.0, d0, 0.0, 0.0); return; }
    vec3 P = viewPos(vUv);
    vec3 N = reconstructNormal(vUv, P);
    vec3 toCam = F.camPos.xyz - P;
    if (dot(N, toCam) < 0.0) N = -N;
    float dist = length(toCam);

    float radius = F.aoParams.x;                       // metres
    // Project the world radius to UV: focal length from the projection matrix.
    float focal = abs(F.viewProj[1][1]) * 0.5;
    float rUv = clamp(radius * focal / max(dist, 0.05), 0.002, 0.15);
    int n = int(F.aoParams.w);
    float ang = ignT(gl_FragCoord.xy) * 6.2831853;
    float sum = 0.0;
    for (int i = 0; i < 16; ++i) {
        if (i >= n) break;
        float t = (float(i) + 0.5) / float(n);
        float a = ang + float(i) * 2.39996323;          // golden angle spiral
        vec2 off = vec2(cos(a), sin(a)) * sqrt(t) * rUv;
        off.x *= F.screen.y * F.screen.z;               // aspect
        vec3 S = viewPos(vUv + off);
        vec3 v = S - P;
        float vv = dot(v, v);
        float fall = max(0.0, 1.0 - vv / (radius * radius * 4.0));
        sum += max(0.0, dot(v, N) - 0.002 * dist) / (vv + 1e-3) * fall;
    }
    float A = max(0.0, 1.0 - 2.0 * 0.5 / float(n) * sum * radius);
    A = pow(A, F.aoParams.y);
    outAo = vec4(A, d0, 0.0, 0.0);  // the depth is for the way back to full size
}
