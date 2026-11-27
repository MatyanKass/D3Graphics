// Soft beige pouf (owner's room: it used to lie on the upper bunk, now on the floor by the
// foot of the bed). A squat rounded cushion ~0.56 m across and 0.36 m high, cream velour
// cover with a piped seam round the middle, the top sagging where people sit, soft
// radial creases towards the seam, the bottom flattened by its own weight.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kR = 0.28f;   // radius at the seam
constexpr float kH = 0.36f;   // height

float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Velour: fine nap with soft directional sheen variation, slight soiling low down.
vec4 velourAlbedo(float u, float v) {
    float nap = fbm2(u * 160.0f, v * 160.0f, 9101, 3, 160);
    float crush = fbm2(u * 9.0f, v * 9.0f, 9102, 4, 9);  // crushed-pile patches
    vec3 base = srgb(212, 194, 160);
    vec3 c = base * (0.90f + 0.10f * nap) * (0.92f + 0.12f * crush);
    float rough = 0.80f + 0.12f * (1.0f - crush) + 0.05f * nap;
    return vec4(c.x, c.y, c.z, rough);
}
float velourHeight(float u, float v) {
    return 0.55f * fbm2(u * 160.0f, v * 160.0f, 9101, 3, 160) + 0.45f * fbm2(u * 9.0f, v * 9.0f, 9102, 4, 9);
}

// Surface point for azimuth a (0..2pi) and latitude p (-pi/2 bottom .. pi/2 top).
vec3 surface(float a, float p, uint32_t seed) {
    float cp = std::cos(p), sp = std::sin(p);
    // Superellipse profile: fuller than a sphere, nearly flat top and bottom.
    float r = kR * std::pow(std::fabs(cp), 0.55f);
    float y = 0.5f * kH * (sp >= 0 ? 1.0f : -1.0f) * std::pow(std::fabs(sp), 0.75f);
    // Bottom pressed flat on the floor.
    if (y < -0.5f * kH + 0.012f) y = -0.5f * kH + 0.012f + (y + 0.5f * kH - 0.012f) * 0.15f;
    // Uneven fill: the outline is not a perfect circle, one side slumps.
    float lumpy = 0.018f * (noise2(std::cos(a) * 1.6f + 3.0f, std::sin(a) * 1.6f + 3.0f, seed) - 0.5f) * 2.0f;
    r *= 1.0f + lumpy * 2.0f + 0.03f * std::cos(a - 0.7f) * (1.0f - std::fabs(sp));
    // Seat dent: top sags in an off-centre bowl.
    float tx = r * std::cos(a), tz = r * std::sin(a);
    float dx = tx - 0.04f, dz = tz + 0.03f;
    float dent = 0.045f * std::exp(-(dx * dx + dz * dz) / (0.14f * 0.14f)) * sstep(0.2f, 0.9f, sp);
    y -= dent;
    // Radial creases running from the dent to the seam, strongest just above the seam.
    float band = sstep(0.05f, 0.35f, sp) * (1.0f - sstep(0.55f, 0.95f, sp));
    float creases = 0.0f;
    for (int k = 0; k < 3; ++k) {
        float f = 5.0f + 3.0f * float(k);
        float ph = 6.0f * noise2(float(k) * 2.1f, 0.5f, seed + 7);
        creases += std::pow(std::fabs(std::sin(a * f + ph + 1.5f * noise2(a * 2.0f, sp * 3.0f, seed + 11))), 6.0f) / float(k + 1);
    }
    r -= 0.008f * band * creases;
    // Seam pinched in slightly under the piping.
    r -= 0.006f * std::exp(-sp * sp / 0.004f);
    return vec3(r * std::cos(a), y + 0.5f * kH, r * std::sin(a));
}
}  // namespace

D3_MODEL(pouf, "Soft beige velour pouf", 0.58f, 0.36f, 0.58f) {
    using namespace showcase;
    Material mat;
    mat.name = "pouf/velour";
    mat.albedo = vec3(1.0f);
    mat.albedoTexture = m.texture("pouf/velour", velourAlbedo, velourHeight, 0.30f);
    mat.normalTexture = mat.albedoTexture;
    mat.uvScaleU = mat.uvScaleV = 1.0f / 0.5f;
    uint32_t vel = m.material(mat);
    const uint32_t seed = uint32_t(m.rng.next() % 1000u) + 9200u;
    const float pi = kPi;
    // Cover: one closed sheet, s = azimuth, t = bottom -> top (normals face outwards).
    m.b.sheet(96, 56, [&](float s, float t) { return surface(-s * 2.0f * pi, (t - 0.5f) * pi, seed); });
    m.emit(vel);

    // Piping along the seam (follows the slumped outline).
    Material pm;
    pm.name = "pouf/piping";
    pm.albedo = srgb(196, 176, 140);
    pm.roughness = 0.75f;
    uint32_t pip = m.material(pm);
    std::vector<vec3> ring;
    for (int i = 0; i <= 96; ++i) {
        float a = float(i) / 96.0f * 2.0f * pi;
        vec3 p = surface(a, 0.0f, seed);
        vec3 radial = normalize(vec3(p.x, 0.0f, p.z));
        ring.push_back(p + radial * 0.002f);
    }
    m.b.tube(ring, 0.0045f, 8, false);
    m.emit(pip);
}
