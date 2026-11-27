#version 450
#extension GL_GOOGLE_include_directive : require
// One bounce of sunlight from the reflective shadow map, gathered at half resolution.
// Each sample stands for a patch of area A = pi R^2 / k (Monte Carlo over a disk of
// radius R in the light's projection plane). A patch is treated as a disk, whose
// irradiance at distance d is M A / (A + pi d^2): finite at d -> 0, unlike a point.
#include "common.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outE;
layout(set = 1, binding = 0) uniform sampler2D uDepth;
layout(set = 1, binding = 3) uniform sampler2D uRsmFlux;
layout(set = 1, binding = 4) uniform sampler2D uRsmNormal;
layout(set = 1, binding = 5) uniform sampler2D uRsmDepth;

vec3 worldPos(vec2 uv) {
    vec2 sz = vec2(textureSize(uDepth, 0));
    uv = (floor(uv * sz) + 0.5) / sz;
    float d = textureLod(uDepth, uv, 0.0).r;
    vec4 w = F.invViewProj * vec4(uv * 2.0 - 1.0, d, 1.0);
    return w.xyz / w.w;
}


// Accurate normal from depth: per axis, use the neighbour whose depth is closer to the
// centre (avoids the blocky errors of dFdx/dFdy on small steps and silhouettes).
vec3 reconstructNormal(vec2 uv, vec3 P) {
    vec2 px = 1.0 / vec2(textureSize(uDepth, 0));
    float dc = textureLod(uDepth, uv, 0.0).r;
    float dl = textureLod(uDepth, uv - vec2(px.x, 0), 0.0).r, dr = textureLod(uDepth, uv + vec2(px.x, 0), 0.0).r;
    float dd = textureLod(uDepth, uv - vec2(0, px.y), 0.0).r, du = textureLod(uDepth, uv + vec2(0, px.y), 0.0).r;
    vec3 ddx = abs(dr - dc) < abs(dc - dl) ? worldPos(uv + vec2(px.x, 0)) - P : P - worldPos(uv - vec2(px.x, 0));
    vec3 ddy = abs(du - dc) < abs(dc - dd) ? worldPos(uv + vec2(0, px.y)) - P : P - worldPos(uv - vec2(0, px.y));
    return normalize(cross(ddx, ddy));
}

void main() {
    float d0 = textureLod(uDepth, vUv, 0.0).r;
    if (d0 <= 0.0) { outE = vec4(0.0, 0.0, 0.0, 1e4); return; }
    vec3 P = worldPos(vUv);
    float viewDist = length(P - F.camPos.xyz);
    if (F.giParams.z < 0.5 || F.sunDir.y < -0.01) { outE = vec4(0.0, 0.0, 0.0, viewDist); return; }
    vec3 N = reconstructNormal(vUv, P);
    if (dot(N, F.camPos.xyz - P) < 0.0) N = -N;
    P += N * 0.02;

    vec4 lc = F.shadowViewProj * vec4(P, 1.0);
    vec2 uv0 = lc.xy / lc.w * 0.5 + 0.5;
    float R = F.giParams.x;
    int n = int(F.giParams.y);
    float rUv = R / F.sunRadiance.w;  // sunRadiance.w = side of the light-space square (m)
    float ang = ignT(gl_FragCoord.xy) * 6.2831853;
    float A = PI * R * R / float(n);
    vec3 E = vec3(0.0);
    for (int i = 0; i < 64; ++i) {
        if (i >= n) break;
        float t = (float(i) + 0.5) / float(n);
        float a = ang + float(i) * 2.39996323;
        vec2 uv = uv0 + vec2(cos(a), sin(a)) * sqrt(t) * rUv;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) continue;
        float dz = textureLod(uRsmDepth, uv, 0.0).r;
        if (dz >= 1.0) continue;
        vec4 xw = F.invShadowViewProj * vec4(uv * 2.0 - 1.0, dz, 1.0);
        vec3 X = xw.xyz / xw.w;
        vec3 Np = textureLod(uRsmNormal, uv, 0.0).xyz * 2.0 - 1.0;
        vec3 M = textureLod(uRsmFlux, uv, 0.0).rgb;
        vec3 v = P - X;
        float d2 = max(dot(v, v), 1e-4);
        float inv = inversesqrt(d2);
        float cp = max(0.0, dot(Np, v) * inv);
        float cr = max(0.0, -dot(N, v) * inv);
        E += M * (cp * cr * A / (A + PI * d2));
    }
    outE = vec4(E, viewDist);  // alpha: view distance for the depth-aware upsample
}
