#version 450
#extension GL_GOOGLE_include_directive : require
// Edge-aware 5x5 blur of the quarter-resolution one-bounce GI (taps 2 texels apart).
// The gather uses ~48 rays per pixel, so near small bright patches (a sunlit spot on a
// wall next to the ceiling) neighbouring pixels disagree; GI is low frequency, so a
// depth-weighted blur removes the blotches without leaking across silhouettes.
#include "common.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outE;
layout(set = 1, binding = 0) uniform sampler2D uGi;

void main() {
    vec2 t = 1.0 / vec2(textureSize(uGi, 0));
    vec4 c = textureLod(uGi, vUv, 0.0);
    float z = c.a;
    if (z >= 1e4) { outE = c; return; }
    const float k[5] = float[5](1.0, 4.0, 6.0, 4.0, 1.0);
    vec3 sum = vec3(0.0);
    float ws = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            vec4 g = textureLod(uGi, vUv + vec2(x, y) * 2.0 * t, 0.0);
            float w = k[x + 2] * k[y + 2] * exp(-abs(g.a - z) / (0.02 * z + 0.01));
            sum += g.rgb * w;
            ws += w;
        }
    outE = vec4(sum / ws, z);
}
