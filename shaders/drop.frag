#version 450
#extension GL_GOOGLE_include_directive : require
// A droplet is a small ball lens: it shows the scene behind it squeezed and flipped,
// with a bright rim of reflection and sharp highlights from the lights.
#include "lighting.glsl"
#include "water.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in float vRadius;

layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 11) uniform sampler2D uScene;

vec2 toScreen(vec3 p) {
    vec4 c = F.viewProj * vec4(p, 1.0);
    return c.xy / max(c.w, 1e-4) * 0.5 + 0.5;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(F.camPos.xyz - vWorld);
    float cosI = clamp(dot(N, V), 0.0, 1.0);
    float R = 0.02 + 0.98 * pow(1.0 - cosI, 5.0);
    vec2 uv0 = gl_FragCoord.xy * F.screen.zw;
    // through the ball: the exit point is roughly opposite, so the image is inverted
    vec3 T = refract(-V, N, 1.0 / 1.333);
    vec2 uv = clamp(uv0 + (toScreen(vWorld + T * vRadius * 2.6) - toScreen(vWorld)), vec2(0.001), vec2(0.999));
    // ball lens: light is gathered towards the middle, the rim is dark
    float lens = mix(0.45, 1.35, pow(cosI, 1.5));
    vec3 scene = textureLod(uScene, uv, 0.0).rgb * (1.0 - R) * lens * exp(-Wt.absorb.rgb * vRadius * 1.5);
    Surface s;
    s.P = vWorld; s.N = N; s.V = V;
    s.albedo = vec3(0.0); s.rough = 0.04; s.metal = 0.0; s.emission = vec3(0.0); s.transmission = 0.0;
    float schlick = mix(0.04, 1.0, pow(1.0 - cosI, 5.0));
    vec3 refl = min(shade(s, gl_FragCoord.xy, 1.0) * (R / schlick) * E.exposure, vec3(60000.0));
    outColor = vec4(forFrame(scene + refl, gl_FragCoord.xy), 1.0);
}
