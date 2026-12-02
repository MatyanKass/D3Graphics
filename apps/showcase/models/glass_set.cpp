// Refraction set for the ray tracer: a solid crown-glass sphere (11 cm) resting on a black
// rubber ring, a dense-flint 60-degree prism (12 cm long) for dispersion in the sun, and a
// thick-walled crown-glass tumbler, all standing on a black-and-white checker card (1 cm
// squares) so the bending of the background through the glass is obvious.
//
// Every glass part is ONE closed, watertight mesh with outward normals: the ray tracer
// decides entering / exiting from the geometric normal. Glass casts no raster shadow
// (consistent with the other glass in the scenes).
#include "model.h"

namespace {
using namespace showcase;

constexpr float kCardW = 0.30f, kCardD = 0.24f, kCardT = 0.0015f;  // checker card (x, z, thickness)
constexpr float kCell = 0.01f;                                      // checker square, m
constexpr int kCellsPerTile = 8;                                    // texture tile = 8 x 8 squares

// Printed checker on matte card: off-white paper and near-black ink, crisp edges.
vec4 checkerAlbedo(float u, float v) {
    int cu = int(u * kCellsPerTile), cv = int(v * kCellsPerTile);
    bool dark = ((cu + cv) & 1) != 0;
    vec3 paper = srgb(228, 226, 218), ink = srgb(22, 22, 24);
    vec3 c = dark ? ink : paper;
    float grain = fbm2(u * 64.0f, v * 64.0f, 711, 3, 64);
    c = c * (0.96f + 0.06f * grain);
    return vec4(c.x, c.y, c.z, dark ? 0.55f : 0.7f);
}

}  // namespace

D3_MODEL(glass_set, "Refraction set: crown glass sphere, flint prism and thick tumbler on a checker card", kCardW, 0.115f,
         kCardD) {
    using namespace showcase;
    // ---- materials ----
    Material crown;
    crown.name = "glass_set/crown";
    crown.albedo = vec3(1.0f);
    crown.roughness = 0.0f;
    crown.ior = 1.52f;   // N-BK7-like crown
    crown.abbe = 58.0f;
    uint32_t crownM = m.material(crown);
    Material flint;
    flint.name = "glass_set/flint";
    flint.albedo = vec3(1.0f);
    flint.roughness = 0.0f;
    flint.ior = 1.62f;   // dense flint: strong dispersion
    flint.abbe = 36.0f;
    uint32_t flintM = m.material(flint);
    Material tumbler;
    tumbler.name = "glass_set/tumbler";
    tumbler.albedo = vec3(1.0f);
    tumbler.roughness = 0.0f;
    tumbler.ior = 1.52f;  // soda-lime glass
    tumbler.abbe = 58.0f;
    uint32_t tumblerM = m.material(tumbler);
    Material card;
    card.name = "glass_set/checker";
    card.albedo = vec3(1.0f);
    card.roughness = 0.7f;
    card.albedoTexture = m.texture("glass_set/checker", checkerAlbedo);
    card.uvScaleU = 1.0f / (kCell * kCellsPerTile);
    card.uvScaleV = 1.0f / (kCell * kCellsPerTile);
    uint32_t cardM = m.material(card);
    Material rubber;
    rubber.name = "glass_set/rubber";
    rubber.albedo = srgb(18, 18, 20);
    rubber.roughness = 0.6f;
    uint32_t rubberM = m.material(rubber);

    // ---- checker card ----
    m.b.roundedBox({-kCardW / 2, 0, -kCardD / 2}, {kCardW / 2, kCardT, kCardD / 2}, 0.0006f, 2);
    m.emit(cardM);
    const float y0 = kCardT;  // everything else stands on the card

    // ---- glass sphere on a rubber ring (front left) ----
    const float sr = 0.055f;                      // 11 cm diameter
    const float ringR = 0.020f, ringT = 0.003f;   // O-ring: centre radius, tube radius
    const vec2 sxz{-0.085f, 0.045f};
    {
        std::vector<vec2> torus;
        const int n = 16;
        for (int i = 0; i <= n; ++i) {  // counter-clockwise in (r, h): outward normals
            float a = 2.0f * kPi * float(i) / n;
            torus.push_back({ringR + ringT * std::cos(a), ringT + ringT * std::sin(a)});
        }
        m.b.lathe({sxz.x, y0, sxz.y}, torus, 40, false, false);
        m.emit(rubberM);
    }
    const float sy = y0 + ringT + std::sqrt((sr + ringT) * (sr + ringT) - ringR * ringR);
    m.b.sphere({sxz.x, sy, sxz.y}, sr, 96, 48);
    m.emit(crownM, false, false, DrawKind::Glass);

    // ---- flint prism (back, axis along X so the sun from behind passes through the
    //      triangular section and fans out into a spectrum towards the front) ----
    {
        const float side = 0.036f, len = 0.12f, h = side * std::sqrt(3.0f) * 0.5f;
        // Triangle in (x, z) before the rotation: x becomes -y, so the base (x = 0) lies
        // on the card and the apex (x = -h) points up.
        m.b.extrude({{0.0f, -side / 2}, {0.0f, side / 2}, {-h, 0.0f}}, -len / 2, len / 2);
        m.b.transform(translate({0.0f, y0, -0.070f}) * rotateY(8.0f * kDegToRad) * rotZ(-90.0f));
        m.emit(flintM, false, false, DrawKind::Glass);
    }

    // ---- thick-walled tumbler (front right): one closed solid of revolution ----
    {
        const float H = 0.100f, wall = 0.0035f, bottom = 0.012f;
        const float rb = 0.034f, rt = 0.040f;  // outer radius at the foot and at the rim
        auto outerR = [&](float y) { return rb + (rt - rb) * (y - 0.003f) / (H - 0.001f - 0.003f); };
        std::vector<vec2> p;
        // underside (cap at the first point faces -Y), small chamfer at the foot
        p.push_back({rb - 0.004f, 0.0f});
        p.push_back({rb - 0.0012f, 0.0006f});
        p.push_back({rb, 0.003f});
        // outer wall up
        p.push_back({outerR(0.03f), 0.03f});
        p.push_back({outerR(0.065f), 0.065f});
        // rounded rim: half circle over the wall, outside -> inside
        const float rc = rt - wall * 0.5f, yc = H - wall * 0.5f;
        for (int i = 0; i <= 8; ++i) {
            float a = kPi * float(i) / 8.0f;
            p.push_back({rc + wall * 0.5f * std::cos(a), yc + wall * 0.5f * std::sin(a)});
        }
        // inner wall down (normals point to the axis: out of the glass)
        const float fil = 0.003f;
        p.push_back({outerR(0.065f) - wall, 0.065f});
        p.push_back({outerR(0.03f) - wall, 0.03f});
        const float ri = outerR(bottom + fil) - wall;
        p.push_back({ri, bottom + fil});
        // fillet into the inside bottom
        for (int i = 1; i <= 4; ++i) {
            float a = -0.5f * kPi * float(i) / 4.0f;
            p.push_back({ri - fil + fil * std::cos(a), bottom + fil + fil * std::sin(a)});
        }
        // the cap at the last point (r = ri - fil, y = bottom) faces +Y: the inside bottom
        m.b.lathe({0.0f, 0.0f, 0.0f}, p, 72, true, true);
        m.b.transform(translate({0.090f, y0, 0.045f}));
        m.emit(tumblerM, false, false, DrawKind::Glass);
    }
}
