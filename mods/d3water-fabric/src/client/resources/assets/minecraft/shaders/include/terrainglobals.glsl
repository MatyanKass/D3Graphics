#ifndef MINECRAFT_TERRAINGLOBLAS_GLSL
#define MINECRAFT_TERRAINGLOBALS_GLSL

// D3 Water: the vanilla block (ModelViewMat, TextureSize) with the wave data appended.
// Must match dev.d3.water.client.WaterUniform.
#define D3_MAX_RIPPLES 24

layout(std140) uniform TerrainUniform {
    mat4 ModelViewMat;
    ivec2 TextureSize;
    vec4 D3Water;                       // x time (s), y swell height (blocks), z ripple count, w shading (0 = off)
    vec4 D3CameraMod;                   // camera block position modulo 1024
    vec4 D3Ripples[D3_MAX_RIPPLES];     // x, z relative to the camera block; age (s); strength
};

#endif
