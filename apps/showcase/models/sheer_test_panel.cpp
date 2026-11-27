// Test/demo for alpha-masked (sheer) fabric: a 1.0 x 1.4 m hanging panel with
// alternating opaque and sheer stripes, like a day-night blind. Not placed in the room.
#include "model.h"

D3_MODEL(sheer_test_panel, "Sheer striped fabric demo", 1.0f, 1.6f, 0.05f) {
    using namespace showcase;
    Material mat;
    mat.name = "sheer_test_panel/fabric";
    mat.albedo = srgb(232, 140, 50);
    mat.roughness = 0.9f;
    mat.albedoTexture = m.texture(
        "sheer_test_panel/fabric",
        [](float u, float v) {
            float weave = 0.9f + 0.1f * fbm2(u * 256.0f, v * 256.0f, 21, 2, 256);
            return vec4(weave, weave, weave, 0.92f);
        },
        nullptr, 1.0f,
        [](float, float v) {
            // 12 stripe pairs per tile: opaque 58 %, sheer 42 % (opacity ~0.35)
            float f = v * 12.0f - std::floor(v * 12.0f);
            return f < 0.58f ? 1.0f : 0.35f;
        });
    mat.normalTexture = mat.albedoTexture;
    mat.alphaMask = true;
    mat.transmission = 0.55f;
    mat.uvScaleU = 1.0f / 1.2f;
    mat.uvScaleV = 1.0f / 1.2f;
    uint32_t fab = m.material(mat);
    m.b.sheet(8, 40, [](float s, float t) {
        float x = (s - 0.5f) * 1.0f;
        float y = 1.55f - t * 1.4f;
        float z = 0.01f * std::sin(s * 9.0f) ;
        return vec3(x, y, z);
    });
    m.emit(fab, true);
    // A rod to hang it from
    m.b.cylinder({-0.55f, 1.55f, 0.0f}, 0.01f, 0.01f);
    m.b.tube({{-0.55f, 1.56f, 0.0f}, {0.55f, 1.56f, 0.0f}}, 0.012f, 12);
    Material rod; rod.name = "sheer_test_panel/rod"; rod.albedo = srgb(240, 240, 236); rod.roughness = 0.4f;
    m.emit(m.material(rod));
}
