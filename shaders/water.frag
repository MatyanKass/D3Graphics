#version 450
#extension GL_GOOGLE_include_directive : require
// Water: exact dielectric Fresnel (n = 1.333), reflection lit like any glossy surface
// (sun, window, lamp, SSR), refraction of the already lit scene behind it with
// Beer-Lambert absorption along the path, and light focusing on the bottom (caustics)
// from the curvature of the surface.
#define D3_SSR
#include "lighting.glsl"
#include "water.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec3 vInfo;
layout(location = 3) in vec3 vLocal;

layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 11) uniform sampler2D uScene;  // lit opaque scene, pre-exposed

#ifdef D3_ROOM_MIRROR
// The cube that the glass uses: window and walls, where the frame does not show them.
layout(set = 1, binding = 4) uniform samplerCube uProbe;
#include "cube_quick.glsl"
vec3 roomMirror(vec3 P, vec3 R) {
    return F.glassProbe.w < 0.5 ? F.indirect.rgb / PI : cubeQuick(uProbe, F.glassProbe.xyz, P, R, 0.0) / max(E.exposure, 1e-12);
}
#endif

float fresnel(float cosI, float n1, float n2, out float cosT) {
    float sinT2 = sq(n1 / n2) * (1.0 - cosI * cosI);
    if (sinT2 >= 1.0) { cosT = 0.0; return 1.0; }  // total internal reflection
    cosT = sqrt(1.0 - sinT2);
    float rs = sq((n1 * cosI - n2 * cosT) / (n1 * cosI + n2 * cosT));
    float rp = sq((n2 * cosI - n1 * cosT) / (n2 * cosI + n1 * cosT));
    return 0.5 * (rs + rp);
}

vec2 toScreen(vec3 p) {
    vec4 c = F.viewProj * vec4(p, 1.0);
    return c.xy / max(c.w, 1e-4) * 0.5 + 0.5;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(F.camPos.xyz - vWorld);
    bool side = vInfo.z > 0.5;
    bool under = dot(N, V) < 0.0;   // looking at the surface from inside the water
    mat3 toLocal = transpose(mat3(Wt.toWorld));
    if (side && under) {
        // The far sides, seen from outside through the water. They were drawn over the surface in front of them, which so lost
        // its reflections; what they show is the business of the glass and of the refraction. Kept for an eye in the water.
        vec3 eye = toLocal * (F.camPos.xyz - Wt.toWorld[3].xyz);
        if (eye.y > vInfo.x || eye.y < 0.0 || any(greaterThan(abs(eye.xz), 0.5 * Wt.size.xy))) discard;
    }
    if (under) N = -N;
    float cosI = clamp(dot(N, V), 0.0, 1.0);
    float n1 = under ? 1.333 : 1.0, n2 = under ? 1.0 : 1.333;
    float cosT;
    float R = fresnel(cosI, n1, n2, cosT);
    vec2 uv0 = gl_FragCoord.xy * F.screen.zw;

    // Refracted ray and how far it travels through the water
    vec3 T = refract(-V, N, n1 / n2);
    vec3 Tl = toLocal * T;
    float dist = 0.0;
    if (!under) {
        if (side) dist = 0.5 * min(Wt.size.x, Wt.size.y) / max(cosT, 0.35);
        else dist = vInfo.x / max(-Tl.y, 0.2);
    }
    dist = min(dist, 0.8);
    vec3 trans = vec3(0.0);
    if (R < 1.0) {
        // what the refracted ray hits is taken from the screen at that point's projection
        vec2 uv = uv0 + (toScreen(vWorld + T * dist) - toScreen(vWorld));
        uv = clamp(uv, vec2(0.001), vec2(0.999));
        vec3 scene = textureLod(uScene, uv, 0.0).rgb;
        if (!under && !side) {
            // Caustics: a surface patch of curvature c focuses the light onto the bottom
            // like a thin lens; irradiance scales as 1 / (1 + depth * (1 - 1/n) * c).
            // (softened: the exact thin-lens factor saturates into hard blotches on tiny ripples)
            float focus = exp(-clamp(vInfo.x * 0.08 * vInfo.y, -0.55, 0.55));
            scene *= focus;
        }
        trans = scene * exp(-Wt.absorb.rgb * dist) * (1.0 - R);
    }

    vec3 refl;
    if (under) {
        refl = textureLod(uScene, uv0, 0.0).rgb * 0.85 * R;  // mirror-like underside: reuse what is there
    } else {
        Surface s;
        s.P = vWorld; s.N = N; s.V = V;
        s.albedo = vec3(0.0); s.rough = 0.03; s.metal = 0.0; s.emission = vec3(0.0); s.transmission = 0.0;
        // shade() assumes F0 = 0.04 (Schlick); rescale to water's exact Fresnel.
        float schlick = mix(0.04, 1.0, pow(1.0 - cosI, 5.0));
        refl = min(shade(s, gl_FragCoord.xy, 1.0) * (R / schlick) * E.exposure, vec3(60000.0));
    }
    outColor = vec4(forFrame(refl + trans, gl_FragCoord.xy), 1.0);
}
