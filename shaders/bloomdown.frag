#version 450
#extension GL_GOOGLE_include_directive : require
// Bloom downsample: 13-tap filter (Jimenez 2014). From the full-resolution frame the
// four 2x2 groups are Karis-weighted so single hot pixels do not flicker into blobs.
#include "common.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 0) uniform sampler2D uSrc;

vec2 gT;
vec3 s(float x, float y) { return min(textureLod(uSrc, vUv + vec2(x, y) * gT, 0.0).rgb, vec3(6.0e4)); }
hfloat kw(hvec3 c) { return hfloat(1.0) / (hfloat(1.0) + dot(c, hvec3(0.2126, 0.7152, 0.0722))); }

void main() {
    ivec2 size = textureSize(uSrc, 0);
    gT = 1.0 / vec2(size);
    if (F.shadowExtra.w > 0.0) {  // phones: 5 reads in place of 13, half of the weight in the middle
        hvec3 c0 = hvec3(s(0, 0)), c1 = hvec3(s(-1, -1)), c2 = hvec3(s(1, -1)), c3 = hvec3(s(-1, 1)), c4 = hvec3(s(1, 1));
        if (abs(float(size.x) - F.screen.x) < 0.5) {
            hfloat w0 = hfloat(4.0) * kw(c0), w1 = kw(c1), w2 = kw(c2), w3 = kw(c3), w4 = kw(c4);
            outColor = vec4((c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3 + c4 * w4) / (w0 + w1 + w2 + w3 + w4), 1.0);
        } else {
            const hfloat eighth = hfloat(0.125);  // each by itself: four bright ones together exceed 16 bits
            outColor = vec4(c0 * hfloat(0.5) + (c1 * eighth + c2 * eighth + c3 * eighth + c4 * eighth), 1.0);
        }
        return;
    }
    vec3 a = s(-2, -2), b = s(0, -2), c = s(2, -2);
    vec3 d = s(-2, 0), e = s(0, 0), f = s(2, 0);
    vec3 g = s(-2, 2), h = s(0, 2), i = s(2, 2);
    vec3 j = s(-1, -1), k = s(1, -1), l = s(-1, 1), m = s(1, 1);
    vec3 g0 = (j + k + l + m) * 0.25;
    vec3 g1 = (a + b + d + e) * 0.25, g2 = (b + c + e + f) * 0.25;
    vec3 g3 = (d + e + g + h) * 0.25, g4 = (e + f + h + i) * 0.25;
    vec3 col;
    if (abs(float(size.x) - F.screen.x) < 0.5) {
        float w0 = 0.5 * kw(hvec3(g0)), w1 = 0.125 * kw(hvec3(g1)), w2 = 0.125 * kw(hvec3(g2)), w3 = 0.125 * kw(hvec3(g3)), w4 = 0.125 * kw(hvec3(g4));
        col = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
    } else {
        col = g0 * 0.5 + (g1 + g2 + g3 + g4) * 0.125;
    }
    outColor = vec4(max(col, vec3(0.0)), 1.0);
}
