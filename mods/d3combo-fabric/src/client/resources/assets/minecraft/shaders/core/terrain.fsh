#version 330
#extension GL_ARB_separate_shader_objects : require

// Vanilla terrain fragment shader + D3 Water: per-pixel light on the moving surface
// (slopes facing the sky brighten, slopes facing away darken, crests glint).

#include <minecraft:fog.glsl>
#include <minecraft:globals.glsl>
#include <minecraft:texture_sampling.glsl>
#include <minecraft:oit.glsl>
#include <minecraft:terrainglobals.glsl>
#ifndef MULTIDRAW_TERRAIN
    #include <minecraft:chunksection.glsl>
#endif
#include <minecraft:d3water.glsl>

uniform sampler2D Sampler0;

layout(location = 0) in float sphericalVertexDistance;
layout(location = 1) in float cylindricalVertexDistance;
layout(location = 2) in vec4 vertexColor;
layout(location = 3) in vec2 texCoord0;
layout(location = 4) in float chunkVisibility;
layout(location = 5) in vec3 d3Rel;
layout(location = 6) in float d3Water;

#ifndef OIT_ALPHA_ONLY
layout(location = 0) out vec4 fragColor;
#endif

vec4 calculateFinalColor(vec4 color) {
    #ifdef OIT_ACCUMULATE
    color = sampleColorForAccumulation(color);
    vec4 fogColor = vec4(FogColor.rgb * color.a, FogColor.a);
    #else
    vec4 fogColor = FogColor;
    #endif
    return apply_fog(color, sphericalVertexDistance, cylindricalVertexDistance, FogEnvironmentalStart, FogEnvironmentalEnd, FogRenderDistanceStart, FogRenderDistanceEnd, fogColor);
}

void main() {
    vec4 color = (UseRgss == 1 ? sampleRGSS(Sampler0, texCoord0, 1.0f / TextureSize) : sampleNearest(Sampler0, texCoord0, 1.0f / TextureSize)) * vertexColor;
    #ifndef OIT_ALPHA_ONLY
    if (d3Water > 0.5 && D3Water.w > 0.0) {
        float dist = length(d3Rel.xz);
        float h = 0.0;
        vec2 g = vec2(0.0);
        vec2 p = d3Rel.xz + D3CameraMod.xz;
        d3_swell(p, h, g);
        // short waves and rings alias into noise far away: fade them with distance
        float nearK = clamp(1.0 - (dist - 24.0) / 24.0, 0.0, 1.0);
        if (nearK > 0.0) {
            float h2 = 0.0;
            vec2 g2 = vec2(0.0);
            d3_chop(p, h2, g2);
            d3_ripples(d3Rel.xz, h2, g2);
            g += g2 * nearK;
        }
        vec3 n = normalize(vec3(-g.x, 1.0, -g.y));
        vec3 toEye = normalize(vec3(0.0, 0.0, 0.0) - (d3Rel + CameraOffset));
        // sky light from above and slightly from one side; a tight glint on steep crests
        const vec3 light = vec3(0.38, 0.86, 0.34);
        float diff = dot(n, light) - light.y;                 // 0 on flat water
        float fres = pow(1.0 - clamp(dot(n, toEye), 0.0, 1.0), 4.0);
        float spec = pow(clamp(dot(n, normalize(light + toEye)), 0.0, 1.0), 180.0);
        float k = D3Water.w;
        float lum = dot(vertexColor.rgb, vec3(0.3333));       // follows day, night and caves
        color.rgb *= 1.0 + k * (2.2 * diff + 0.35 * (fres - 0.05));
        color.rgb += k * spec * 0.9 * lum;
        color.a = clamp(color.a + k * (0.25 * fres + spec), 0.0, 1.0);
    }
    color = mix(FogColor * vec4(1, 1, 1, color.a), color, chunkVisibility);
    #endif
    #ifdef ALPHA_CUTOUT
    if (color.a < ALPHA_CUTOUT) {
        discard;
    }
    #endif

    #ifdef OIT_ALPHA_ONLY
    executeAlphaOnlyPhase(gl_FragCoord.z, color.a);
    #else
    fragColor = calculateFinalColor(color);
    #endif
}
