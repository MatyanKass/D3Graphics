#version 450
#extension GL_GOOGLE_include_directive : require
// Tonemap (AgX, Wrensch's polynomial fit), grading, dithering, output rotation.
#include "common.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 0) uniform sampler2D uHdr;
layout(set = 1, binding = 1) uniform sampler2D uBloom;

vec3 agxContrast(vec3 x) {
    vec3 x2 = x * x, x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}
vec3 agx(vec3 c) {
    const mat3 inMat = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                            0.0784335999999992, 0.878468636469772, 0.0784336,
                            0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 outMat = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                             -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                             -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    const float minEv = -12.47393, maxEv = 4.026069;
    c = inMat * max(c, vec3(1e-10));
    c = clamp(log2(c), minEv, maxEv);
    c = (c - minEv) / (maxEv - minEv);
    c = agxContrast(c);
    return outMat * c;  // display-encoded (~2.2)
}

void main() {
    // Output rotation for Android pre-rotation: 0 none, 1 = 90, 2 = 180, 3 = 270.
    vec2 uv = vUv;
    int rot = int(F.post.w + 0.5);
    if (rot == 1) uv = vec2(uv.y, 1.0 - uv.x);
    else if (rot == 2) uv = 1.0 - uv;
    else if (rot == 3) uv = vec2(1.0 - uv.y, uv.x);

    vec3 c = textureLod(uHdr, uv, 0.0).rgb;  // already exposed (x 1/(1.2 * 2^EV100))
    if (F.bloom.x > 0.0) c = mix(c, textureLod(uBloom, uv, 0.0).rgb * F.bloom.y, F.bloom.x);
    c *= E.wb.rgb;  // auto white balance (1 when off)
    // Saturation-based exposure 1/(1.2 * 2^EV100) puts the metered average at ~0.104;
    // x1.8 lands it on 0.18, AgX's middle grey.
    c *= 1.8;
    float l = luma(c);
    c = mix(vec3(l), c, F.post.x);
    vec3 d = agx(c);
    d = clamp((d - 0.5) * F.post.y + 0.5, 0.0, 1.0);
    float n = ign(gl_FragCoord.xy) - 0.5;
    d += n * F.post.z / 255.0;
    outColor = vec4(clamp(d, 0.0, 1.0), 1.0);
}
