// Deep white PVC window sill (owner's room): 2.60 m long, 0.38 m deep, 3 cm thick, front
// edge rounded, end caps, low upstand where the window frame rests, drip lip underneath.
// y = 0 is the underside, the front faces +Z (into the room), the wall plane is z = 0:
// the sill runs 0.28 m into the wall and sticks 0.10 m out of it.
#include "model.h"

namespace {
using namespace showcase;

float smooth(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t ihash(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// Value noise with independent periods along both axes (tileable and stretchable).
float pnoise(float x, float y, int px, int py, uint32_t seed) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - xi, fy = y - yi;
    auto wx = [&](int a) { return ((a % px) + px) % px; };
    auto wy = [&](int a) { return ((a % py) + py) % py; };
    auto h = [&](int a, int b) { return float(ihash(wx(a), wy(b), seed) & 0xffff) / 65535.0f; };
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    float a = h(xi, yi), b = h(xi + 1, yi), c = h(xi, yi + 1), d = h(xi + 1, yi + 1);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}

// Hairline scratches (two directions) in [0, 1].
float scratches(float u, float v) {
    float a = pnoise(u * 5.0f, v * 220.0f, 5, 220, 911);
    float b = pnoise(u * 190.0f, v * 4.0f, 190, 4, 912);
    float c = pnoise(u * 60.0f, v * 70.0f, 60, 70, 913);
    float s = smooth(0.84f, 0.96f, a) * 0.6f + smooth(0.86f, 0.96f, b) * 0.5f + smooth(0.90f, 0.97f, c) * 0.3f;
    return clampf(s, 0.0f, 1.0f);
}

// Slightly cream, satin PVC with fine scratches, dull wear patches and a few grey smudges.
vec4 sillAlbedo(float u, float v) {
    float smudge = fbm2(u * 5.0f, v * 5.0f, 921, 4, 5);
    float fine = fbm2(u * 64.0f, v * 64.0f, 922, 2, 64);
    float s = scratches(u, v);
    vec3 base = srgb(236, 236, 231);
    vec3 grime = srgb(205, 203, 192);
    float k = clampf((smudge - 0.5f) * 1.8f, 0.0f, 0.55f);
    vec3 c = base * (1.0f - k) + grime * k;
    c = c * (0.985f + 0.03f * fine) * (1.0f - 0.05f * s);
    float rough = 0.34f + 0.10f * smudge + 0.12f * s + 0.04f * fine;
    return vec4(c.x, c.y, c.z, clampf(rough, 0.2f, 0.9f));
}
float sillHeight(float u, float v) {
    float peel = fbm2(u * 128.0f, v * 128.0f, 923, 2, 128);
    return clampf(0.55f + 0.18f * (peel - 0.5f) - 0.18f * scratches(u, v), 0.0f, 1.0f);
}
}  // namespace

D3_MODEL(window_sill, "Deep white PVC window sill, 2.60 m", 2.60f, 0.040f, 0.38f) {
    using namespace showcase;
    Material pvc;
    pvc.name = "window_sill/pvc";
    pvc.albedo = vec3(1.0f);
    pvc.albedoTexture = m.texture("window_sill/pvc", sillAlbedo, sillHeight, 0.10f);
    pvc.normalTexture = pvc.albedoTexture;
    pvc.uvScaleU = pvc.uvScaleV = 1.0f / 1.2f;
    uint32_t pvcM = m.material(pvc);

    const float L = 1.30f, zBack = -0.28f, zFront = 0.10f, T = 0.030f;
    // Main slab; the 14 mm radius makes the front edge a full round nose.
    m.b.roundedBox({-L, 0.0f, zBack}, {L, T, zFront}, 0.0138f, 6);
    m.emit(pvcM);
    // Upstand where the window frame ends, drip lip under the nose.
    m.b.roundedBox({-L + 0.004f, T - 0.002f, -0.216f}, {L - 0.004f, T + 0.009f, -0.194f}, 0.004f, 3);
    m.b.roundedBox({-L + 0.02f, -0.006f, 0.066f}, {L - 0.02f, 0.006f, 0.092f}, 0.0025f, 2);
    // End caps (separate parts, slightly proud of the slab).
    for (int e = 0; e < 2; ++e) {
        float x = e ? L : -L;
        float x0 = e ? x - 0.002f : x - 0.003f, x1 = e ? x + 0.003f : x + 0.002f;
        m.b.roundedBox({x0, -0.002f, zBack - 0.002f}, {x1, T + 0.002f, zFront + 0.002f}, 0.0025f, 3);
    }
    m.emit(pvcM);
}
