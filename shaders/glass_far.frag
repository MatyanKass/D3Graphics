#version 450
#extension GL_GOOGLE_include_directive : require
// Below Ultra: the glass behind the nearest glass: no bending, one Fresnel reflection of the
// surroundings, blended over the frame (dst *= transmittance). One surface of a solid, unlike glass.frag.
#include "lighting.glsl"
#include "materials.glsl"
#include "water.glsl"
#include "glass_optics.glsl"
#include "cube_quick.glsl"
layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;
layout(location = 0) out vec4 outColor;
layout(set = 1, binding = 3) uniform sampler2D uFrontDepth;
layout(set = 1, binding = 4) uniform samplerCube uProbe;
void main() {
    vec3 V = normalize(F.camPos.xyz - vWorld), N = normalize(vNormal);
    bool wet = insideWater(vWorld + N * 1e-3);
    if (!wet && gl_FragCoord.z >= texelFetch(uFrontDepth, ivec2(gl_FragCoord.xy), 0).r * (1.0 - 2e-6)) discard;
    float cosI = clamp(dot(N, V), 0.0, 1.0), cosT, n = materialIor(vMaterial).x;
    // Seen through the surface of the water the bent ray is steep and meets the bottom, whichever pane is drawn at this pixel.
    // The straight ray would find a flat mirror there: bright spots.
    float cosUp = dot(V, Wt.toWorld[1].xyz);
    if (wet && cosUp > 0.02) cosI = sqrt(1.0 - (1.0 - cosUp * cosUp) / (kWaterIor.x * kWaterIor.x));
    float R1 = fresnelExact(cosI, (wet ? kWaterIor.x : 1.0) / n, cosT);
    float R = 2.0 * R1 / (1.0 + R1);  // both surfaces with all reflections between them
    vec3 env = F.glassProbe.w > 0.5 ? cubeQuick(uProbe, F.glassProbe.xyz, vWorld, reflect(-V, N), 0.0) : F.indirect.rgb / PI * E.exposure;
    float A = exp(-luma(materialAbsorption(vMaterial)) * kThinGlassThickness / max(cosT, 0.2));
    outColor = vec4(min(env * R, vec3(60000.0)), (1.0 - R) * A);
}
