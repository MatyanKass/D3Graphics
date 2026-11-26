// Pile surfaces (rugs, carpets, fleece): real strands generated on the GPU in a
// window of cells around the camera (the "detail radius"). Matches PileGPU in renderer.cpp.
#ifndef D3_PILE_GLSL
#define D3_PILE_GLSL

struct Pile {
    mat4 toWorld;   // patch space (XZ plane, centred, y up) -> world
    mat4 toLocal;   // world -> patch space
    vec4 size;      // x size X, y size Z (m), z cell size (m), w strands per cell
    vec4 strand;    // x height (m), y root width (m), z detail radius (m), w lean (tip offset / height)
    vec4 uvU;       // u = dot(uvU.xyz, vec3(x, z, 1))
    vec4 uvV;       // v = dot(uvV.xyz, vec3(x, z, 1))
    vec4 info;      // x material index, y grid N (cells per side), z root darkening (0..1), w curl
};

layout(std430, set = 0, binding = 9) readonly buffer Piles { Pile piles[]; };

uvec3 pcg3d(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
#endif
