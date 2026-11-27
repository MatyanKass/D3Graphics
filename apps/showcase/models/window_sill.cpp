// Deep white PVC window sill (owner's room): 2.60 m long, 0.38 m deep, 3 cm thick, front
// edge rounded, end caps, rear lip, silicone bead where the window frame stands, drip lip
// underneath. The sill is the owner's workbench: the surface texture carries hairline
// scratches along the length, soldering-iron burns, dried glue, tape residue, cup rings and
// grime along the wall.
// y = 0 is the underside, the front faces +Z (into the room), the wall plane is z = 0:
// the sill runs 0.28 m into the wall and sticks 0.10 m out of it.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kLen = 2.6f;   // metres along x per texture tile (texture v)
constexpr float kDep = 0.4f;   // metres along z per texture tile (texture u)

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

// Hairline scratches in [0, 1]. u runs across the sill (0.4 m tile), v along it (2.6 m
// tile): long scratches follow the sill, short cross scuffs are rarer.
float scratches(float u, float v) {
    float a = pnoise(u * 260.0f, v * 10.0f, 260, 10, 911);
    float a2 = pnoise(u * 140.0f + 3.1f, v * 16.0f, 140, 16, 914);
    float b = pnoise(u * 16.0f, v * 420.0f, 16, 420, 912);
    float c = pnoise(u * 70.0f, v * 90.0f, 70, 90, 913);
    float s = smooth(0.86f, 0.97f, a) * 0.6f + smooth(0.88f, 0.97f, a2) * 0.45f +
              smooth(0.90f, 0.98f, b) * 0.4f + smooth(0.93f, 0.985f, c) * 0.3f;
    return clampf(s, 0.0f, 1.0f);
}

struct Spot { float x, z, r; };  // metres: x along the sill (from its left end), z from the back edge

float blob(float u, float v, const Spot& s, float rx, float rz) {
    float dz = u * kDep - s.z, dx = v * kLen - s.x;
    if (dx > kLen * 0.5f) dx -= kLen;
    if (dx < -kLen * 0.5f) dx += kLen;
    float wob = 1.0f + 0.35f * (pnoise(u * 12.0f + s.x * 5.0f, v * 12.0f, 12, 12, 931) - 0.5f);
    float d = std::sqrt((dx / rx) * (dx / rx) + (dz / rz) * (dz / rz)) * wob;
    return 1.0f - smooth(0.55f, 1.0f, d / s.r);
}

// Soldering-iron burns: small brown-black scorch marks.
const Spot kBurns[] = {{0.62f, 0.16f, 0.0045f}, {0.69f, 0.205f, 0.0030f}, {1.38f, 0.12f, 0.0058f},
                       {1.43f, 0.15f, 0.0028f}, {1.94f, 0.23f, 0.0038f}, {0.21f, 0.28f, 0.0030f}};
// Dried hot-glue / epoxy blobs: faintly yellow, glossy.
const Spot kGlue[] = {{0.83f, 0.20f, 0.0075f}, {1.12f, 0.08f, 0.0050f}, {1.70f, 0.26f, 0.0090f}};

struct SillSample { vec3 c; float rough; float h; };

SillSample sillSample(float u, float v) {
    float smudge = fbm2(u * 4.0f, v * 18.0f, 921, 4, 4);          // long soft smudges along x
    float fine = fbm2(u * 64.0f, v * 400.0f, 922, 2, 64);
    float s = scratches(u, v);
    float zt = u * kDep, xt = v * kLen;

    vec3 base = srgb(238, 238, 233);
    vec3 grime = srgb(200, 197, 184);
    float k = clampf((smudge - 0.46f) * 1.8f, 0.0f, 0.5f);
    // grime in the back 8 cm (against the window frame) and along the front nose
    float back = 1.0f - smooth(0.0f, 0.09f, zt);
    float nose = smooth(0.37f, 0.40f, zt);
    k = clampf(k + 0.35f * back * (0.5f + 0.5f * smudge) + 0.2f * nose, 0.0f, 0.65f);
    vec3 c = base * (1.0f - k) + grime * k;
    c = c * (0.985f + 0.03f * fine) * (1.0f - 0.05f * s);
    float rough = 0.26f + 0.10f * smudge + 0.16f * s + 0.03f * fine + 0.12f * k;
    float h = 0.55f + 0.05f * (fine - 0.5f) - 0.30f * s;

    // cup / tin rings: pale stained circles where cans stood
    {
        const Spot rings[] = {{0.45f, 0.20f, 0.034f}, {1.55f, 0.15f, 0.030f}};
        for (const Spot& r : rings) {
            float dz = zt - r.z, dx = xt - r.x;
            float d = std::sqrt(dx * dx + dz * dz);
            float ring = smooth(0.0035f, 0.0f, std::fabs(d - r.z * 0.0f - r.r)) * (0.6f + 0.4f * smudge);
            c = c * (1.0f - 0.07f * ring) + srgb(214, 206, 180) * (0.07f * ring);
            rough += 0.12f * ring;
        }
    }
    // tape residue: a dull, slightly grey rectangle with a ragged edge
    {
        float dx = xt - 1.02f, dz = zt - 0.14f;
        float edge = 0.012f * (pnoise(u * 30.0f, v * 90.0f, 30, 90, 941) - 0.5f);
        float inx = smooth(0.0f, 0.01f, 0.05f - std::fabs(dx) + edge);
        float inz = smooth(0.0f, 0.01f, 0.035f - std::fabs(dz) + edge);
        float tape = inx * inz;
        float streak = 0.5f + 0.5f * pnoise(u * 100.0f, v * 40.0f, 100, 40, 942);
        c = c * (1.0f - 0.07f * tape * streak) + srgb(196, 192, 176) * (0.07f * tape * streak);
        rough = rough * (1.0f - tape) + (0.62f + 0.2f * streak) * tape;
        h += 0.04f * tape;
    }
    for (const Spot& g : kGlue) {
        float b = blob(u, v, g, 1.0f, 1.0f);
        c = c * (1.0f - 0.6f * b) + srgb(224, 214, 170) * (0.6f * b);
        rough = rough * (1.0f - b) + 0.18f * b;
        h += 0.35f * b;
    }
    for (const Spot& g : kBurns) {
        float b = blob(u, v, g, 1.0f, 1.0f);
        float core = blob(u, v, {g.x, g.z, g.r * 0.5f}, 1.0f, 1.0f);
        vec3 scorch = srgb(120, 84, 48) * (1.0f - core) + srgb(52, 38, 28) * core;
        c = c * (1.0f - 0.9f * b) + scorch * (0.9f * b);
        rough = rough * (1.0f - b) + 0.72f * b;
        h -= 0.25f * b;
        // melted halo (slightly matte, a touch darker)
        float halo = blob(u, v, {g.x, g.z, g.r * 2.4f}, 1.0f, 1.0f) * (1.0f - b);
        c = c * (1.0f - 0.18f * halo) + srgb(210, 196, 168) * (0.18f * halo);
        rough += 0.22f * halo;
    }
    return {c, clampf(rough, 0.16f, 0.9f), clampf(h, 0.0f, 1.0f)};
}

vec4 sillAlbedo(float u, float v) {
    SillSample s = sillSample(u, v);
    return vec4(s.c.x, s.c.y, s.c.z, s.rough);
}
float sillHeight(float u, float v) { return sillSample(u, v).h; }
}  // namespace

D3_MODEL(window_sill, "Deep white PVC window sill, 2.60 m", 2.60f, 0.040f, 0.38f) {
    using namespace showcase;
    Material pvc;
    pvc.name = "window_sill/pvc";
    pvc.albedo = vec3(1.0f);
    pvc.albedoTexture = m.texture("window_sill/pvc", sillAlbedo, sillHeight, 0.10f);
    pvc.normalTexture = pvc.albedoTexture;
    pvc.uvScaleU = 1.0f / kDep;
    pvc.uvScaleV = 1.0f / kLen;
    uint32_t pvcM = m.material(pvc);

    Material cap;   // end caps / silicone: smoother, a touch creamier than the textured slab
    cap.name = "window_sill/cap";
    cap.albedo = srgb(232, 231, 224);
    cap.roughness = 0.38f;
    uint32_t capM = m.material(cap);

    const float L = 1.30f, zBack = -0.28f, zFront = 0.10f, T = 0.030f;
    // Main slab; the 14 mm radius makes the front edge a full round nose.
    m.b.roundedBox({-L, 0.0f, zBack}, {L, T, zFront}, 0.0138f, 6);
    // Rear lip where the sill goes into the wall plaster.
    m.b.roundedBox({-L + 0.004f, T - 0.002f, zBack + 0.002f}, {L - 0.004f, T + 0.009f, zBack + 0.016f}, 0.003f, 3);
    // Drip lip under the nose, and two longitudinal ribs on the underside.
    m.b.roundedBox({-L + 0.02f, -0.006f, 0.066f}, {L - 0.02f, 0.006f, 0.092f}, 0.0025f, 2);
    m.b.roundedBox({-L + 0.02f, -0.008f, -0.17f}, {L - 0.02f, 0.002f, -0.158f}, 0.002f, 2);
    m.b.roundedBox({-L + 0.02f, -0.008f, -0.045f}, {L - 0.02f, 0.002f, -0.033f}, 0.002f, 2);
    m.emit(pvcM);

    // End caps (separate parts, slightly proud of the slab, with a screw-hole plug).
    for (int e = 0; e < 2; ++e) {
        float x = e ? L : -L;
        float x0 = e ? x - 0.002f : x - 0.003f, x1 = e ? x + 0.003f : x + 0.002f;
        m.b.roundedBox({x0, -0.002f, zBack - 0.002f}, {x1, T + 0.002f, zFront + 0.002f}, 0.0025f, 3);
    }
    // Silicone bead along the frame seat: a slightly wavy white worm along the window
    // frame (frame front face is at z = -0.215), with a gap at one end where it was cut.
    {
        std::vector<vec3> path;
        const int n = 60;
        for (int i = 0; i <= n; ++i) {
            float t = float(i) / n;
            float x = -1.12f + 2.24f * t;
            float wob = 0.0006f * std::sin(t * 90.0f) + 0.0008f * (noise2(t * 12.0f, 0.5f, 77, 12) - 0.5f);
            path.push_back({x, T + 0.0016f, -0.2175f + wob});
        }
        m.b.tube(path, 0.0026f, 8, true);
    }
    m.emit(capM);
}
