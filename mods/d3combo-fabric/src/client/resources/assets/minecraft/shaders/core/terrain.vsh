#version 330
#extension GL_ARB_separate_shader_objects : require

// Vanilla terrain vertex shader + D3 Water: water vertices ride the swell.

#include <minecraft:fog.glsl>
#include <minecraft:globals.glsl>
#include <minecraft:projection.glsl>
#include <minecraft:sample_lightmap.glsl>
#include <minecraft:terrainglobals.glsl>
#ifndef MULTIDRAW_TERRAIN
    #include <minecraft:chunksection.glsl>
#endif
#include <minecraft:d3water.glsl>

layout(location = 0) in vec3 Position;
layout(location = 1) in vec4 Color;
layout(location = 2) in vec2 UV0;
layout(location = 3) in ivec2 UV2;
#ifdef MULTIDRAW_TERRAIN
layout(location = 4) in ivec3 ChunkPosition;
layout(location = 5) in float ChunkVisibility;
#endif

#ifndef OIT_ALPHA_ONLY
uniform sampler2D Sampler2;
#endif

layout(location = 0) out float sphericalVertexDistance;
layout(location = 1) out float cylindricalVertexDistance;
layout(location = 2) out vec4 vertexColor;
layout(location = 3) out vec2 texCoord0;
layout(location = 4) out float chunkVisibility;
layout(location = 5) out vec3 d3Rel;       // position relative to the camera block (still surface)
layout(location = 6) out float d3Water;    // 1 on the water surface

void main() {
    vec3 rel = Position + vec3(ChunkPosition - CameraBlockPos);
    float water = 0.0;
    vec4 color = Color;
    if (D3Water.w > 0.0 && d3_is_water(Color.a)) {
        color.a = 1.0;
        // Only the surface moves: the bottom of a water block sits on a whole number,
        // a full block of water under more water too.
        float f = fract(Position.y);
        if (f > 0.3) {
            water = 1.0;
            float h = 0.0;
            vec2 g = vec2(0.0);
            d3_swell(rel.xz + D3CameraMod.xz, h, g);
            // fade the motion out in shallow flowing water and far away
            float far = clamp(1.0 - (length(rel.xz) - 96.0) / 32.0, 0.0, 1.0);
            rel.y += h * far * smoothstep(0.3, 0.8, f);
        }
    }
    vec3 pos = rel + CameraOffset;
    gl_Position = ProjMat * ModelViewMat * vec4(pos, 1.0);

    sphericalVertexDistance = fog_spherical_distance(pos);
    cylindricalVertexDistance = fog_cylindrical_distance(pos);
    #ifndef OIT_ALPHA_ONLY
    vertexColor = color * sample_lightmap(Sampler2, UV2);
    #else
    vertexColor = color;
    #endif
    texCoord0 = UV0;
    d3Rel = rel;
    d3Water = water;

    const float chunkFullyVisibleRange = 16.0;
    float dist = length(pos);
    chunkVisibility = mix(1.0, ChunkVisibility, clamp((dist - chunkFullyVisibleRange) / chunkFullyVisibleRange, 0.0, 1.0));
}
