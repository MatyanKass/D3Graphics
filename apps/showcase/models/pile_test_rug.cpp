// Test/demo for pile strands: a 1.2 x 0.8 m rug with a two-colour pattern and real
// strands near the camera. Not placed in the room; used to check the pile renderer.
#include "model.h"

D3_MODEL(pile_test_rug, "Pile strands demo rug", 1.2f, 0.01f, 0.8f) {
    using namespace showcase;
    Material mat;
    mat.name = "pile_test_rug/wool";
    mat.albedo = vec3(1.0f);
    mat.albedoTexture = m.texture("pile_test_rug/pattern", [](float u, float v) {
        bool stripe = (int(std::floor(u * 8.0f)) + int(std::floor(v * 8.0f))) % 2 == 0;
        vec3 c = stripe ? srgb(70, 120, 60) : srgb(200, 170, 60);
        float n = fbm2(u * 128.0f, v * 128.0f, 9, 3, 128);
        c = c * (0.85f + 0.3f * n);
        return vec4(c.x, c.y, c.z, 0.95f);
    }, [](float u, float v) { return fbm2(u * 256.0f, v * 256.0f, 10, 3, 256); }, 0.6f);
    mat.normalTexture = mat.albedoTexture;
    mat.uvScaleU = 1.0f / 1.2f;
    mat.uvScaleV = 1.0f / 0.8f;
    uint32_t wool = m.material(mat);
    // Base: thin slab, UVs in metres from the corner (roundedBox UVs start at the min corner)
    m.b.roundedBox({-0.6f, 0.0f, -0.4f}, {0.6f, 0.008f, 0.4f}, 0.003f, 2);
    m.emit(wool);
    d3::gfx::PileSurface p;
    p.placement = translate({0.0f, 0.004f, 0.0f});
    p.sizeX = 1.2f;
    p.sizeZ = 0.8f;
    p.material = wool;
    // roundedBox top face: u runs along z, v along x, both from the min corner.
    p.uvU = vec3(0.0f, 1.0f, 0.4f);
    p.uvV = vec3(1.0f, 0.0f, 0.6f);
    p.height = 0.009f;
    m.pile(p);
}
