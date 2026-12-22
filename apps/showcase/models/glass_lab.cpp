// Test bench for glass without water: a clear ball, a cobalt ball, a frosted block that touches a striped board
// at one end and stands off it at the other (sharp to blurred), a flat thick block, and a ribbed block. Every glass
// part is one closed mesh with outward normals.
#include "model.h"

namespace {
using namespace showcase;
vec4 stripes(float u, float v) {
    int i = int(u * 8.0f), j = int(v * 8.0f);
    static const int c[4][3] = {{196, 48, 40}, {236, 232, 220}, {40, 92, 168}, {240, 190, 60}};
    const int* k = c[(i + (j / 4) * 2) & 3];
    vec3 a = srgb(k[0], k[1], k[2]);
    if ((j & 3) == 3) a = srgb(30, 30, 32);
    return vec4(a.x, a.y, a.z, 0.7f);
}
}  // namespace

D3_MODEL(glass_lab, "Glass without water: clear and cobalt ball, frosted, thick and ribbed blocks", 0.60f, 0.24f, 0.30f) {
    using namespace showcase;
    auto glass = [&](const char* name, float rough, vec3 absorb, float abbe) {
        Material g;
        g.name = name;
        g.albedo = vec3(1.0f);
        g.roughness = rough;
        g.ior = 1.52f;
        g.abbe = abbe;
        g.absorption = absorb;
        return g;
    };
    Material wood;
    wood.name = "glass_lab/board";
    wood.albedo = vec3(1.0f);
    wood.roughness = 0.7f;
    wood.albedoTexture = m.texture("glass_lab/stripes", stripes);
    wood.uvScaleU = wood.uvScaleV = 1.0f / 0.16f;
    uint32_t boardM = m.material(wood);
    Material plinth;
    plinth.name = "glass_lab/plinth";
    plinth.albedo = srgb(170, 164, 150);
    plinth.roughness = 0.8f;
    uint32_t plinthM = m.material(plinth);
    // A plinth at table height, the base plate, the striped board behind
    const float y0 = 0.70f;
    m.b.roundedBox({-0.32f, 0.0f, -0.17f}, {0.32f, y0, 0.17f}, 0.004f, 2);
    m.emit(plinthM);
    m.b.quad({-0.30f, y0, -0.115f}, {0.60f, 0, 0}, {0, 0.24f, 0});
    m.b.quad({0.30f, y0, -0.120f}, {-0.60f, 0, 0}, {0, 0.24f, 0});
    m.emit(boardM);

    const vec3 clear(2.0f, 1.0f, 1.6f);
    m.b.sphere({-0.215f, y0 + 0.055f, 0.03f}, 0.055f, 96, 48);
    m.emit(m.material(glass("glass_lab/clear", 0.0f, clear, 58.0f)), false, false, DrawKind::Glass);
    m.b.sphere({-0.095f, y0 + 0.04f, 0.055f}, 0.04f, 80, 40);
    m.emit(m.material(glass("glass_lab/cobalt", 0.0f, vec3(38.0f, 22.0f, 2.5f), 0.0f)), false, false, DrawKind::Glass);
    // Frosted slab, turned: its left end touches the board, its right end stands 10 cm before it
    m.b.box({0.0f, 0.0f, 0.0f}, {0.16f, 0.15f, 0.008f});
    m.b.transform(translate({-0.04f, y0, -0.112f}) * rotateY(-40.0f * kDegToRad));
    m.emit(m.material(glass("glass_lab/frosted", 0.42f, clear, 0.0f)), false, false, DrawKind::Glass);
    // Thick clear block, turned: shifts the picture sideways
    m.b.box({-0.03f, 0.0f, -0.02f}, {0.03f, 0.12f, 0.02f});
    m.b.transform(translate({0.13f, y0, 0.06f}) * rotateY(25.0f * kDegToRad));
    m.emit(m.material(glass("glass_lab/block", 0.0f, vec3(9.0f, 4.0f, 7.0f), 58.0f)), false, false, DrawKind::GlassOuter);
    // Ribbed block: flat back, cylindrical ribs of 12 mm in front (door glass, close up)
    {
        const int ribs = 8, seg = 8;
        const float pitch = 0.012f, rise = 0.0022f, h = 0.14f, back = 0.006f;
        const float R = (pitch * pitch * 0.25f + rise * rise) / (2.0f * rise);
        std::vector<vec2> poly;  // (x, z), counter-clockwise seen from +Y as extrude() wants it
        poly.push_back({pitch * ribs, -back});
        poly.push_back({0.0f, -back});
        for (int r = 0; r < ribs; ++r)
            for (int k = 0; k <= seg; ++k) {
                if (r > 0 && k == 0) continue;
                float x = pitch * float(k) / seg - pitch * 0.5f;
                poly.push_back({pitch * (r + 0.5f) + x, std::sqrt(R * R - x * x) - (R - rise)});
            }
        m.b.extrude(poly, 0.0f, h);
        m.b.transform(translate({0.18f, y0, -0.02f}));
        m.emit(m.material(glass("glass_lab/ribbed", 0.0f, clear, 0.0f)), false, false, DrawKind::Glass);
    }
}
