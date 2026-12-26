#version 450
#extension GL_GOOGLE_include_directive : require
// Bloom upsample: 3x3 tent of the coarser level, added (blend ONE, ONE) onto the finer one.
#include "common.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 0) uniform sampler2D uSrc;

void main() {
    vec2 t = 1.0 / vec2(textureSize(uSrc, 0));
    if (F.shadowExtra.w > 0.0) {  // phones: 4 reads that spread as wide as the tent
        vec2 o = 0.7071 * t;
        const hfloat quarter = hfloat(0.25);
        hvec3 a = hvec3(textureLod(uSrc, vUv - o, 0.0).rgb), b = hvec3(textureLod(uSrc, vUv + o, 0.0).rgb);
        hvec3 d = hvec3(textureLod(uSrc, vUv + vec2(o.x, -o.y), 0.0).rgb), e = hvec3(textureLod(uSrc, vUv + vec2(-o.x, o.y), 0.0).rgb);
        outColor = vec4(a * quarter + b * quarter + d * quarter + e * quarter, 1.0);
        return;
    }
    vec3 c = textureLod(uSrc, vUv, 0.0).rgb * 4.0;
    c += (textureLod(uSrc, vUv + vec2(-t.x, 0), 0.0).rgb + textureLod(uSrc, vUv + vec2(t.x, 0), 0.0).rgb +
          textureLod(uSrc, vUv + vec2(0, -t.y), 0.0).rgb + textureLod(uSrc, vUv + vec2(0, t.y), 0.0).rgb) * 2.0;
    c += textureLod(uSrc, vUv - t, 0.0).rgb + textureLod(uSrc, vUv + t, 0.0).rgb +
         textureLod(uSrc, vUv + vec2(t.x, -t.y), 0.0).rgb + textureLod(uSrc, vUv + vec2(-t.x, t.y), 0.0).rgb;
    outColor = vec4(c / 16.0, 1.0);
}
