// Water body: header + height field. Must match WaterGPU in d3graphics/src/renderer.cpp.
#ifndef D3_WATER_GLSL
#define D3_WATER_GLSL
layout(std430, set = 0, binding = 5) readonly buffer Water {
    mat4 toWorld;
    vec4 size;    // sizeX, sizeZ, nx, nz
    vec4 absorb;  // rgb 1/m
    float h[];
} Wt;

float waterH(ivec2 c) {
    ivec2 n = ivec2(Wt.size.zw);
    c = clamp(c, ivec2(0), n - 1);
    return Wt.h[c.y * n.x + c.x];
}
#endif
