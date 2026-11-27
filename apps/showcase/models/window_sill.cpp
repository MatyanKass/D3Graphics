// Deep white PVC window sill: 2.60 m long, 0.38 m deep, 3 cm thick, front
// edge rounded, end caps, rear lip, silicone bead where the window frame stands, drip lip
// underneath. A clean, well kept sill: satin foil surface with a slight sheen variation
// from wiping, a few very light hairline scratches along the length, and a faint line of
// dust in the corner against the window frame.
// y = 0 is the underside, the front faces +Z (into the room), the wall plane is z = 0:
// the sill runs 0.28 m into the wall and sticks 0.10 m out of it.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kDep = 0.40f;  // metres across the sill per texture tile (texture u, from the back edge)
constexpr float kLen = 0.80f;  // metres along the sill per texture tile (texture v)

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

float pfbm(float x, float y, int px, int py, uint32_t seed, int oct) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        s += amp * pnoise(x, y, px, py, seed + uint32_t(i) * 131u);
        norm += amp;
        x *= 2; y *= 2; px *= 2; py *= 2;
        amp *= 0.5f;
    }
    return s / norm;
}

// Very light hairline scratches in [0, 1], running along the sill (the wiping direction).
// u across (0.4 m tile, 0.39 mm per texel), v along (0.8 m tile, 0.78 mm per texel): the
// scratches are >= 3 texels wide and fade in and out along their length.
float scratches(float u, float v) {
    // warp the scratch lines a little so they are not perfectly straight
    float w = 0.6f * (pnoise(u * 8.0f, v * 6.0f, 8, 6, 951) - 0.5f);
    float a = pnoise(u * 240.0f + w * 6.0f, v * 7.0f, 240, 7, 952);
    float b = pnoise(u * 170.0f + w * 4.0f + 0.37f, v * 11.0f, 170, 11, 953);
    float fadeA = smooth(0.55f, 0.80f, pnoise(u * 20.0f, v * 9.0f, 20, 9, 954));
    float fadeB = smooth(0.60f, 0.85f, pnoise(u * 14.0f, v * 13.0f, 14, 13, 955));
    float s = smooth(0.80f, 0.93f, a) * fadeA + smooth(0.82f, 0.94f, b) * fadeB * 0.7f;
    return clampf(s, 0.0f, 1.0f);
}

struct SillSample { vec3 c; float rough; float h; };

SillSample sillSample(float u, float v) {
    const float zt = u * kDep;  // metres from the back edge of the slab (frame at ~0.065)
    // Satin variation: long soft wipe marks along the sill, and a broad cloudiness.
    float wipe = pfbm(u * 10.0f, v * 3.0f, 10, 3, 921, 3);
    float cloud = pfbm(u * 3.0f, v * 2.0f, 3, 2, 922, 3);
    float fine = pfbm(u * 96.0f, v * 48.0f, 96, 48, 923, 2);  // foil orange-peel, ~4 texels
    float s = scratches(u, v);

    vec3 base = srgb(237, 235, 228);   // PVC foil white is slightly warm
    vec3 warm = srgb(234, 231, 220);
    float kw = clampf((cloud - 0.45f) * 0.8f, 0.0f, 0.18f);
    vec3 c = base * (1.0f - kw) + warm * kw;
    c = c * (0.992f + 0.016f * fine) * (1.0f - 0.012f * s);
    float rough = 0.40f + 0.06f * (wipe - 0.5f) + 0.03f * (cloud - 0.5f) + 0.02f * fine + 0.05f * s;
    float h = 0.5f + 0.06f * (fine - 0.5f) - 0.10f * s;

    // Faint dust in the corner in front of the silicone bead (bead front at ~0.068 m),
    // patchy, fading out over ~2 cm; a lighter haze a few cm further.
    float patch = pfbm(u * 30.0f, v * 22.0f, 30, 22, 931, 3);
    float line = smooth(0.064f, 0.070f, zt) * (1.0f - smooth(0.072f, 0.090f, zt));
    float haze = (1.0f - smooth(0.070f, 0.13f, zt)) * smooth(0.064f, 0.072f, zt);
    float dust = clampf(line * (0.32f + 0.40f * patch) + haze * 0.12f * patch, 0.0f, 0.5f);
    // speckles of fluff in the line
    float speck = smooth(0.78f, 0.88f, pnoise(u * 300.0f, v * 150.0f, 300, 150, 932)) * line;
    dust = clampf(dust + 0.35f * speck, 0.0f, 0.6f);
    vec3 dustC = srgb(196, 192, 182);
    c = c * (1.0f - dust) + dustC * dust;
    rough = rough * (1.0f - dust) + 0.78f * dust;
    h += 0.04f * dust;

    // The part under the window frame (behind the bead) is never wiped: slightly duller.
    float under = 1.0f - smooth(0.060f, 0.064f, zt);
    rough += 0.10f * under;
    c = c * (1.0f - 0.03f * under);
    return {c, clampf(rough, 0.2f, 0.85f), clampf(h, 0.0f, 1.0f)};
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
    pvc.albedoTexture = m.texture("window_sill/pvc", sillAlbedo, sillHeight, 0.06f);
    pvc.normalTexture = pvc.albedoTexture;
    pvc.uvScaleU = 1.0f / kDep;
    pvc.uvScaleV = 1.0f / kLen;
    uint32_t pvcM = m.material(pvc);

    Material cap;   // end caps / silicone: smoother, a touch creamier than the slab foil
    cap.name = "window_sill/cap";
    cap.albedo = srgb(232, 231, 224);
    cap.roughness = 0.36f;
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
    // The 2.6 m slab is not perfectly straight: it sags ~1.2 mm between the wall
    // anchors and bows ~0.8 mm out at the middle of the nose.
    for (auto& v : m.b.vertices) {
        float t = v.px / L;
        float bow = 1.0f - t * t;
        v.py -= 0.0012f * bow * clampf((v.pz + 0.02f) / 0.12f, 0.0f, 1.0f);
        if (v.pz > 0.0f) v.pz += 0.0008f * bow * (v.pz / zFront);
    }
    m.emit(pvcM);

    // End caps (separate parts, slightly proud of the slab).
    for (int e = 0; e < 2; ++e) {
        float x = e ? L : -L;
        float x0 = e ? x - 0.002f : x - 0.003f, x1 = e ? x + 0.003f : x + 0.002f;
        m.b.roundedBox({x0, -0.002f, zBack - 0.002f}, {x1, T + 0.002f, zFront + 0.002f}, 0.0025f, 3);
    }
    // Silicone bead along the frame seat: a neat, slightly irregular white bead along the
    // window frame (frame front face is at z = -0.215).
    {
        std::vector<vec3> path;
        const int n = 60;
        for (int i = 0; i <= n; ++i) {
            float t = float(i) / n;
            float x = -1.10f + 2.20f * t;
            float wob = 0.0005f * (noise2(t * 40.0f, 0.5f, 76) - 0.5f) + 0.0004f * (noise2(t * 9.0f, 2.5f, 77) - 0.5f);
            path.push_back({x, T + 0.0012f, -0.2172f + wob});
        }
        MeshBuilder bead;
        bead.tube(path, 0.0024f, 8, true);
        // a tooled bead is flatter than round: squash it onto the sill surface
        bead.transform(translate({0, T, 0}) * scale(vec3(1.0f, 0.75f, 1.0f)) * translate({0, -T, 0}));
        m.b.append(bead);
    }
    // Small details: screw cover caps on the end caps, sealant joints against the reveal
    // walls and the wall plaster, the clip covering the slab joint under the frame, a
    // peeled-off scrap of protective film left in a corner.
    auto beadAlong = [&](vec3 a, vec3 b, float r, uint32_t seed) {
        std::vector<vec3> p;
        const int n = 18;
        for (int i = 0; i <= n; ++i) {
            float t = float(i) / n;
            vec3 q = a + (b - a) * t;
            q.y += 0.0004f * (noise2(t * 7.0f, 0.3f, seed) - 0.5f);
            p.push_back(q);
        }
        MeshBuilder bd;
        bd.tube(p, r, 7, true);
        bd.transform(translate({0, T, 0}) * scale(vec3(1.0f, 0.7f, 1.0f)) * translate({0, -T, 0}));
        m.b.append(bd);
    };
    for (int e = 0; e < 2; ++e) {
        float sx = e ? 1.0f : -1.0f;
        // reveal joint: sill meets the plastered reveal (opening at |x| = 1.10)
        beadAlong({sx * 1.1015f, T + 0.0010f, -0.214f}, {sx * 1.1015f, T + 0.0010f, -0.002f}, 0.0022f, 81 + e);
        // wall joint: the nose part beyond the opening meets the wall plane
        beadAlong({sx * 1.103f, T + 0.0010f, 0.0012f}, {sx * (L - 0.006f), T + 0.0010f, 0.0012f}, 0.0020f, 83 + e);
        // screw cover caps on the end caps (two per cap)
        for (float z : {-0.10f, 0.04f}) {
            MeshBuilder sc;
            sc.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0040f, 0.0f}, {0.0040f, 0.0005f}, {0.0032f, 0.0012f}, {0.0f, 0.0015f}}, 12, false, false);
            sc.transform(translate({sx * (L + 0.003f), T * 0.5f, z}) * rotZ(-sx * 90.0f));
            m.b.append(sc);
        }
    }
    // joint cover clip on the front edge where two sill lengths were butted (left third)
    m.b.roundedBox({-0.452f, T - 0.0012f, -0.200f}, {-0.448f, T + 0.0006f, zFront - 0.004f}, 0.0006f, 1);
    m.emit(capM);

    Material film;   // blue protective film scrap, satin, slightly translucent
    film.name = "window_sill/film";
    film.albedo = srgb(118, 160, 196);
    film.roughness = 0.45f;
    film.transmission = 0.3f;
    uint32_t filmM = m.material(film);
    {
        // a curled strip of film left in the right corner against the reveal
        std::vector<vec3> pts;
        for (int i = 0; i <= 10; ++i) {
            float t = float(i) / 10.0f;
            pts.push_back({1.090f - 0.060f * t, T + 0.0008f + 0.010f * t * t * t, -0.185f + 0.020f * t + 0.006f * std::sin(t * 3.0f)});
        }
        MeshBuilder f;
        f.tube(pts, 0.0060f, 6, true);
        f.transform(translate({0, T, 0}) * scale(vec3(1.0f, 0.12f, 1.0f)) * translate({0, -T, 0}));
        m.b.append(f);
        m.b.roundedBox({1.062f, T, -0.212f}, {1.099f, T + 0.0004f, -0.186f}, 0.0002f, 1);
    }
    m.emit(filmM, true);
}
