// Small pine step stool (owner's room, by the wardrobe): 0.38 x 0.40 x 0.28 m,
// slightly splayed legs, two stretchers, worn oiled finish. Reference model: shows the
// conventions every model follows (see docs/MODELING.md).
#include "model.h"

namespace {
using namespace showcase;

// Oiled pine: warm straight grain with occasional darker rings, roughness follows
// the grain (earlywood is rougher than latewood). Tileable along U.
vec4 pineAlbedo(float u, float v) {
    float ring = fbm2(u * 3.0f, v * 40.0f, 501, 4, 0);
    float stripes = 0.5f + 0.5f * std::sin((v * 90.0f + ring * 9.0f) * 1.0f);
    vec3 light = srgb(214, 176, 124), dark = srgb(176, 128, 78);
    float k = clampf(0.25f + 0.55f * stripes * stripes - 0.2f * ring, 0.0f, 1.0f);
    vec3 c = light * (1 - k) + dark * k;
    float wear = fbm2(u * 12.0f, v * 12.0f, 502, 3, 12);
    c = c * (0.94f + 0.1f * wear);
    return vec4(c.x, c.y, c.z, 0.42f + 0.18f * stripes);
}
float pineHeight(float u, float v) { return 0.5f + 0.5f * std::sin(v * 90.0f + fbm2(u * 3.0f, v * 40.0f, 501, 3) * 9.0f); }
}  // namespace

D3_MODEL(wooden_stool, "Small pine step stool by the wardrobe", 0.40f, 0.38f, 0.28f) {
    using namespace showcase;
    Material pine;
    pine.name = "wooden_stool/pine";
    pine.albedo = vec3(1.0f);
    pine.albedoTexture = m.texture("wooden_stool/pine", pineAlbedo, pineHeight, 0.15f);
    pine.normalTexture = pine.albedoTexture;
    pine.uvScaleU = 1.0f / 0.6f;
    pine.uvScaleV = 1.0f / 0.6f;
    uint32_t wood = m.material(pine);

    const float W = 0.40f, Dd = 0.28f, Hh = 0.38f, top = 0.024f;
    // Seat with rounded edges
    m.b.roundedBox({-W / 2, Hh - top, -Dd / 2}, {W / 2, Hh, Dd / 2}, 0.006f, 3);
    m.emit(wood);
    // Four legs, 3 degree splay outwards
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        m.b.roundedBox({-0.018f, 0.0f, -0.018f}, {0.018f, Hh - top, 0.018f}, 0.004f, 2);
        m.b.transform(d3::translate({sx * (W / 2 - 0.045f), 0, sz * (Dd / 2 - 0.035f)}) * rotZ(-sx * 3.0f) * rotX(sz * 3.0f));
        m.emit(wood);
    }
    // Stretchers between the legs
    for (int k = 0; k < 2; ++k) {
        float z = (k ? 1.0f : -1.0f) * (Dd / 2 - 0.04f);
        m.b.roundedBox({-W / 2 + 0.06f, 0.10f, z - 0.010f}, {W / 2 - 0.06f, 0.14f, z + 0.010f}, 0.003f, 2);
        m.emit(wood);
    }
}
