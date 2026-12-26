#version 450
#extension GL_GOOGLE_include_directive : require
// Temporal anti-aliasing: reproject last frame through depth (static scene, moving
// camera), clip history to the current 3x3 neighbourhood (variance clipping in YCoCg),
// blend ~10% of the new frame. Removes edge aliasing and averages shadow/AO noise.
#include "common.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 0) uniform sampler2D uCur;
layout(set = 1, binding = 1) uniform sampler2D uHist;
layout(set = 1, binding = 2) uniform sampler2D uDepth;

hvec3 toYCoCg(hvec3 c) {
    hfloat a = hfloat(0.25) * (c.r + c.b), g = hfloat(0.5) * c.g;
    return hvec3(a + g, hfloat(0.5) * (c.r - c.b), g - a);
}
hvec3 fromYCoCg(hvec3 c) { return hvec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
// Compress HDR before blending so bright pixels do not dominate (Karis). The way back needs all bits near white.
hvec3 tm(vec3 c) { return hvec3(c / (1.0 + luma(c))); }
vec3 itm(vec3 c) { return c / max(1.0 - luma(c), 1e-4); }

// 5-tap Catmull-Rom history fetch keeps the image sharp under motion.
vec3 sampleHistory(vec2 uv) {
    vec2 size = vec2(textureSize(uHist, 0));
    vec2 sp = uv * size;
    vec2 tp = floor(sp - 0.5) + 0.5;
    vec2 f = sp - tp;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 tc12 = (tp + w2 / w12) / size;
    vec2 tc0 = (tp - 1.0) / size;
    vec2 tc3 = (tp + 2.0) / size;
    vec3 r = textureLod(uHist, vec2(tc12.x, tc0.y), 0.0).rgb * (w12.x * w0.y) +
             textureLod(uHist, vec2(tc0.x, tc12.y), 0.0).rgb * (w0.x * w12.y) +
             textureLod(uHist, vec2(tc12.x, tc12.y), 0.0).rgb * (w12.x * w12.y) +
             textureLod(uHist, vec2(tc3.x, tc12.y), 0.0).rgb * (w3.x * w12.y) +
             textureLod(uHist, vec2(tc12.x, tc3.y), 0.0).rgb * (w12.x * w3.y);
    float wsum = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / wsum, vec3(0.0));
}

void main() {
    vec2 texel = F.screen.zw;
    vec3 cur = textureLod(uCur, vUv, 0.0).rgb;
    hvec3 curT = toYCoCg(tm(cur));
    // Mean and spread of the 3x3, both against the middle: small numbers, which 16 bits hold as well.
    hvec3 m1 = hvec3(0.0), m2 = hvec3(0.0);
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            hvec3 s = toYCoCg(tm(textureLod(uCur, vUv + vec2(x, y) * texel, 0.0).rgb)) - curT;
            m1 += s;
            m2 += s * s;
        }
    m1 *= hfloat(1.0 / 9.0);
    hvec3 sigma = sqrt(max(m2 * hfloat(1.0 / 9.0) - m1 * m1, hvec3(0.0)));

    float d = textureLod(uDepth, vUv, 0.0).r;
    vec4 w = F.invViewProj * vec4(vUv * 2.0 - 1.0, d, 1.0);
    vec4 pc = F.prevViewProj * w;
    // The pixel shows a point that belongs jitter pixels beside it. The history holds no jitter, so the way back is the
    // motion of that point alone: without this the whole picture shakes with the jitter and blurs.
    vec2 puv = pc.xy / pc.w * 0.5 + 0.5 + F.taa.xy * texel;
    bool valid = F.taa.w < 0.5 && all(greaterThanEqual(puv, vec2(0.0))) && all(lessThanEqual(puv, vec2(1.0)));
    if (!valid) { outColor = vec4(cur, 1.0); return; }

    hvec3 hist = toYCoCg(tm(sampleHistory(puv)));
    // clip towards the box centre
    hvec3 c = curT + m1, e = hfloat(1.25) * sigma + hfloat(1e-4);
    hvec3 v = hist - c;
    hvec3 a = abs(v / e);
    hfloat ma = max(a.x, max(a.y, a.z));
    if (ma > hfloat(1.0)) hist = c + v / ma;
    outColor = vec4(itm(vec3(fromYCoCg(mix(hist, curT, hfloat(0.1))))), 1.0);
}
