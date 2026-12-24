#version 450
#extension GL_GOOGLE_include_directive : require
// Sky behind everything (drawn at depth 0 with reverse-Z) + the sun disk.
#include "lighting.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec2 ndc = vUv * 2.0 - 1.0;
    vec4 w = F.invViewProj * vec4(ndc, 0.5, 1.0);
    vec3 d = normalize(w.xyz / w.w - F.camPos.xyz);
    vec3 L = skyLut(d);
    // Sun disk with limb darkening (u = 0.6 linear law), radiance from illuminance.
    float cosA = dot(d, F.sunDir.xyz);
    float r = F.sunDir.w;
    if (cosA > cos(r) && F.sunDir.y > -r) {
        float x = acos(clamp(cosA, -1.0, 1.0)) / r;
        float mu = sqrt(max(0.0, 1.0 - x * x));
        float limb = (1.0 - 0.6 * (1.0 - mu)) / (1.0 - 0.6 / 3.0);
        float solid = PI * r * r;
        L += F.sunIlluminance.rgb / solid * limb;
    }
    outColor = vec4(forFrame(min(L * E.exposure, vec3(60000.0)), gl_FragCoord.xy), 1.0);
}
