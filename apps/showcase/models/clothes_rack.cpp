// White metal rolling garment rack with clothes (owner's room, door wall): 1.10 x 1.55 x
// 0.52 m. White powder-coated tubes, chrome top bar, four small casters, a rail shelf at
// the bottom. On it: black jacket, pale shirt, teal damask towel (own pattern), black
// tote bag, green bag, a crumpled light garment, a kraft box and a black shoe box.
#include "model.h"

#include <algorithm>

namespace {
using namespace showcase;

// ---- textures ---------------------------------------------------------------
// Teal towel with a damask-like jacquard motif (own design). Tile = the whole towel
// (0.40 m wide x 0.80 m long); the pile is raised where the motif is.
struct Damask { vec3 c; float rough; float h; };
Damask damask(float u, float v) {
    const float W = 0.40f, L = 0.80f;
    float X = std::abs(u - 0.5f) * W;         // distance from the centre line, metres
    float Y = v * L;
    vec3 field = srgb(40, 128, 118), motif = srgb(150, 208, 190), line = srgb(212, 236, 224);
    float m = 0.0f;                             // 0 field, 1 motif
    float ln = 0.0f;
    // central rosette + two smaller rosettes
    struct R { float y, r; };
    const R ro[] = {{0.40f, 0.080f}, {0.13f, 0.050f}, {0.67f, 0.050f}};
    for (const R& r : ro) {
        float dx = X, dy = Y - r.y;
        float d = std::sqrt(dx * dx + dy * dy), a = std::atan2(dy, dx);
        float petal = r.r * (0.72f + 0.28f * std::cos(8.0f * a));
        if (d < petal) m = 1.0f;
        if (d < r.r * 0.52f) m = 0.0f;
        if (d < r.r * 0.30f) m = 1.0f;
        if (d < r.r * 0.12f) m = 0.0f;
        if (std::abs(d - petal) < 0.0015f) ln = 1.0f;
    }
    // leaves: rotated ellipses on both sides, mirrored by the symmetry
    const float lx[] = {0.115f, 0.125f, 0.115f, 0.125f, 0.10f, 0.10f};
    const float ly[] = {0.26f, 0.54f, 0.075f, 0.725f, 0.40f, 0.20f};
    const float la[] = {0.9f, -0.9f, -0.6f, 0.6f, 0.0f, 1.3f};
    for (int i = 0; i < 6; ++i) {
        float dx = X - lx[i], dy = Y - ly[i];
        float c = std::cos(la[i]), s = std::sin(la[i]);
        float ex = (dx * c + dy * s) / 0.065f, ey = (-dx * s + dy * c) / (i >= 4 ? 0.016f : 0.026f);
        float e = ex * ex + ey * ey;
        if (e < 1.0f) {
            m = 1.0f;
            if (std::abs(ey) < 0.10f) m = 0.0f;   // midrib
        }
        if (std::abs(std::sqrt(e) - 1.0f) < 0.045f) ln = 1.0f;
    }
    // vine along the length
    float vine = 0.045f + 0.02f * std::sin(Y * 6.2832f / 0.27f);
    if (std::abs(X - vine) < 0.0035f) m = 1.0f;
    // scattered dots between motifs
    float cell = std::fmod(Y, 0.0667f) - 0.0333f;
    if ((X - 0.165f) * (X - 0.165f) + cell * cell < 0.0045f * 0.0045f) m = 1.0f;
    // border bands along the long edges
    float edge = 0.20f - X;
    float border = 0.0f;
    if (edge < 0.030f) {
        border = 1.0f;
        m = 0.0f;
        float dd = std::fmod(Y, 0.04f) - 0.02f;
        if (std::abs(edge - 0.015f) + std::abs(dd) < 0.011f) m = 1.0f;
    }
    if (edge < 0.0045f && edge > 0.001f) ln = 1.0f;
    // fringe-less selvage ends: darker thin stripe
    float endS = std::min(Y, L - Y);
    float stripe = (endS < 0.035f && endS > 0.02f) ? 1.0f : 0.0f;

    float terry = fbm2(u * 90.0f, v * 160.0f, 811, 3, 90);
    vec3 col = field * (0.88f + 0.24f * terry);
    col = col * (1 - m) + motif * (0.92f + 0.14f * terry) * m;
    if (ln > 0.5f) col = line * (0.94f + 0.1f * terry);
    if (stripe > 0.5f) col = srgb(205, 225, 215);
    (void)border;
    float h = 0.35f + 0.30f * m + 0.20f * ln + 0.15f * terry;
    return {col, 0.92f - 0.05f * m, h};
}

// Neutral plain-weave cloth: albedo 1 (tinted by the material), roughness 0.85-0.95.
vec4 weaveAlbedo(float u, float v) {
    const float N = 56.0f;
    float tu = u * N, tv = v * N;
    float fu = tu - std::floor(tu), fv = tv - std::floor(tv);
    int cell = (int(std::floor(tu)) + int(std::floor(tv))) & 1;
    float warp = 0.5f + 0.5f * std::sin(fu * 3.14159f);
    float weft = 0.5f + 0.5f * std::sin(fv * 3.14159f);
    float t = cell ? warp : weft;
    float n = fbm2(u * 24.0f, v * 24.0f, 821, 3, 24);
    float a = 0.80f + 0.14f * t + 0.12f * n;
    return vec4(a, a, a, 0.86f + 0.07f * (1 - t));
}
float weaveHeight(float u, float v) {
    const float N = 56.0f;
    float tu = u * N, tv = v * N;
    float fu = tu - std::floor(tu), fv = tv - std::floor(tv);
    int cell = (int(std::floor(tu)) + int(std::floor(tv))) & 1;
    float warp = std::sin(fu * 3.14159f), weft = std::sin(fv * 3.14159f);
    return 0.5f + 0.35f * (cell ? warp : weft) + 0.1f * fbm2(u * 24.0f, v * 24.0f, 822, 2, 24);
}

// ---- geometry helpers --------------------------------------------------------
float smooth01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }

// Cloth hung over a horizontal bar along X (bar axis through (., barY, barZ)).
// s runs along X, t from the front hem over the bar to the back hem.
void drape(MeshBuilder& b, float x0, float x1, float frontLen, float backLen, float barY, float barZ,
           float rad, float amp, float freq, uint32_t seed, float wobble = 0.012f) {
    const float arc = 3.14159f * rad, total = frontLen + arc + backLen;
    const float xc = 0.5f * (x0 + x1);
    b.sheet(44, 70, [=](float s, float t) {
        float d = t * total;
        float x = x0 + (x1 - x0) * s;
        float y, z, depth;
        if (d < frontLen) {
            depth = frontLen - d;
            y = barY - depth;
            float n = fbm2(x * freq + float(seed), depth * 4.0f, seed, 3);
            float dk = smooth01(depth / 0.5f);
            z = barZ + rad + 0.006f + amp * dk * (0.15f + 1.2f * n);
            x = xc + (x - xc) * (1.0f - 0.03f * dk) + wobble * dk * (n - 0.5f);
        } else if (d < frontLen + arc) {
            float th = (d - frontLen) / rad;
            y = barY + rad * std::sin(th);
            z = barZ + rad * std::cos(th);
            depth = 0;
        } else {
            depth = d - frontLen - arc;
            y = barY - depth;
            float n = fbm2(x * freq + float(seed) + 31.0f, depth * 4.0f, seed + 1, 3);
            float dk = smooth01(depth / 0.5f);
            z = barZ - rad - 0.006f - amp * dk * (0.15f + 1.2f * n);
            x = xc + (x - xc) * (1.0f - 0.03f * dk) + wobble * dk * (n - 0.5f);
        }
        // ragged hem
        if (d < 0.02f || d > total - 0.02f) y += 0.01f * (fbm2(x * 30.0f, 3.0f, seed + 5, 2) - 0.5f);
        return vec3(x, y, z);
    });
}

// Hanging sleeve / tube of cloth: from (sx, sy, sz) down by len, drifting by (fx, fz).
void sleeve(MeshBuilder& b, vec3 start, float len, float r0, float r1, float fwd, float side, uint32_t seed) {
    b.sheet(16, 14, [=](float s, float t) {
        float a = s * 6.28318f;
        float r = r0 + (r1 - r0) * t;
        float n = fbm2(s * 7.0f + float(seed), t * 5.0f, seed, 3, 7);
        r *= 0.85f + 0.4f * n;
        float cx = start.x + side * t * t * 0.05f;
        float cy = start.y - t * len;
        float cz = start.z + fwd * t;
        return vec3(cx + std::cos(a) * r * 1.1f, cy, cz + std::sin(a) * r * 0.8f);
    });
}

// Soft lumpy body of revolution-ish bag / heap: superellipse cross-section, height h.
// closedTop makes it a heap (ellipsoid-like); otherwise an open bag with a flared mouth.
void softBody(MeshBuilder& b, vec3 base, float w, float h, float d, float bulge, float crumple, bool closedTop,
              uint32_t seed) {
    b.sheet(40, 28, [=](float s, float t) {
        float a = s * 6.28318f;
        float ca = std::cos(a), sa = std::sin(a);
        float px = std::copysign(std::pow(std::abs(ca), 0.55f), ca);
        float pz = std::copysign(std::pow(std::abs(sa), 0.55f), sa);
        float prof = closedTop ? std::pow(std::max(0.0f, 1.0f - (2 * t - 1) * (2 * t - 1)), 0.45f)
                               : (1.0f + bulge * std::sin(3.14159f * t)) * (1.0f - 0.08f * t);
        float n = fbm2(s * 9.0f + float(seed), t * 6.0f, seed, 4, 9);
        prof *= 1.0f + crumple * (n - 0.5f) * 2.0f;
        float x = base.x + 0.5f * w * px * prof;
        float z = base.z + 0.5f * d * pz * prof * (1.0f + 0.15f * std::sin(t * 6.0f + float(seed)));
        float y = base.y + t * h + (closedTop ? 0.0f : 0.012f * std::sin(a * 3.0f + float(seed)) * t * t);
        return vec3(x, y, z);
    });
}

void caster(MeshBuilder& wheels, MeshBuilder& forks, float x, float z) {
    MeshBuilder w;
    w.cylinder({0, -0.010f, 0}, 0.030f, 0.020f, 20);
    w.transform(translate({x, 0.030f, z}) * rotZ(90.0f));
    wheels.append(w);
    forks.roundedBox({x - 0.016f, 0.030f, z - 0.010f}, {x + 0.016f, 0.074f, z + 0.010f}, 0.003f, 2);
}
}  // namespace

D3_MODEL(clothes_rack, "White rolling garment rack with clothes", 1.10f, 1.55f, 0.52f) {
    using namespace showcase;
    auto mat = [&](const char* name, vec3 albedo, float rough, float metal = 0.0f) {
        Material k;
        k.name = name; k.albedo = albedo; k.roughness = rough; k.metallic = metal;
        return k;
    };
    // textures (2): towel + generic cloth weave
    int towelTex = m.texture(
        "clothes_rack/towel",
        [](float u, float v) { Damask d = damask(u, v); return vec4(d.c.x, d.c.y, d.c.z, d.rough); },
        [](float u, float v) { return damask(u, v).h; }, 0.9f);
    int weaveTex = m.texture("clothes_rack/weave", weaveAlbedo, weaveHeight, 0.5f);

    auto cloth = [&](const char* name, vec3 albedo) {
        Material k = mat(name, albedo, 0.9f);
        k.albedoTexture = weaveTex; k.normalTexture = weaveTex;
        k.uvScaleU = k.uvScaleV = 1.0f / 0.10f;
        return m.material(k);
    };
    Material tk = mat("clothes_rack/towel", vec3(1.0f), 0.92f);
    tk.albedoTexture = towelTex; tk.normalTexture = towelTex;
    tk.uvScaleU = 1.0f / 0.40f; tk.uvScaleV = 1.0f / 0.80f;
    uint32_t towelM = m.material(tk);

    uint32_t white = m.material(mat("clothes_rack/enamel", vec3(0.72f), 0.38f));
    uint32_t chrome = m.material(mat("clothes_rack/chrome", vec3(0.58f), 0.12f, 1.0f));
    uint32_t plastic = m.material(mat("clothes_rack/plastic", vec3(0.70f), 0.45f));
    uint32_t black = cloth("clothes_rack/black", srgb(20, 21, 24));
    uint32_t shirtM = cloth("clothes_rack/shirt", srgb(188, 200, 218));
    uint32_t greenM = cloth("clothes_rack/green", srgb(52, 150, 62));
    uint32_t greyM = cloth("clothes_rack/grey", srgb(168, 172, 176));
    uint32_t strapM = m.material(mat("clothes_rack/strap", srgb(18, 18, 20), 0.7f));
    uint32_t kraft = m.material(mat("clothes_rack/kraft", srgb(176, 138, 96), 0.85f));
    uint32_t paperM = m.material(mat("clothes_rack/paper", srgb(222, 220, 212), 0.8f));
    uint32_t shoebox = m.material(mat("clothes_rack/shoebox", srgb(30, 30, 32), 0.55f));

    const float barY = 1.525f, barR = 0.0115f, XL = 0.50f;
    // ---- frame ----
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        m.b.tube({{sx * XL, 0.09f, -0.25f}, {sx * XL, 0.09f, 0.25f}}, 0.0125f, 10);       // foot
        m.b.tube({{sx * XL, 0.09f, 0.0f}, {sx * XL, 0.88f, 0.0f}}, 0.0125f, 10);          // lower upright
        m.b.tube({{sx * XL, 0.09f, -0.25f}, {sx * XL, 0.60f, 0.0f}}, 0.006f, 6);          // brace
        m.b.tube({{sx * XL, 0.09f, 0.25f}, {sx * XL, 0.60f, 0.0f}}, 0.006f, 6);
    }
    // bottom shelf frame (rails along X at the front/back, cross rails along Z)
    for (int k = 0; k < 2; ++k) {
        float z = k ? 0.20f : -0.20f;
        m.b.tube({{-XL, 0.17f, z}, {XL, 0.17f, z}}, 0.0085f, 8);
        for (int i = 0; i < 2; ++i) {
            float sx = i ? 1.0f : -1.0f;
            m.b.tube({{sx * XL, 0.09f, z * 1.2f}, {sx * XL, 0.17f, z}}, 0.0085f, 8);
        }
    }
    for (int k = -1; k <= 1; ++k)
        m.b.tube({{k * 0.30f, 0.17f, -0.20f}, {k * 0.30f, 0.17f, 0.20f}}, 0.0075f, 8);
    m.emit(white);
    // chrome: upper telescopic uprights and the top bar
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        m.b.tube({{sx * XL, 0.84f, 0.0f}, {sx * XL, barY - 0.012f, 0.0f}}, 0.0105f, 10);
    }
    m.b.tube({{-0.56f, barY, 0.0f}, {0.56f, barY, 0.0f}}, barR, 12);
    m.emit(chrome);
    // plastic: adjustable collars, top joints, end caps, wheels, forks
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        m.b.cylinder({sx * XL, 0.83f, 0.0f}, 0.0165f, 0.045f, 14);
        m.b.roundedBox({sx * XL - 0.016f, barY - 0.035f, -0.016f}, {sx * XL + 0.016f, barY + 0.016f, 0.016f}, 0.005f, 2);
        MeshBuilder cap;
        cap.sphere({0, 0, 0}, 0.0135f, 12, 8);
        cap.transform(translate({sx * 0.565f, barY, 0.0f}));
        m.b.append(cap);
    }
    {
        MeshBuilder wheels, forks;
        for (int i = 0; i < 2; ++i)
            for (int k = 0; k < 2; ++k) caster(wheels, forks, (i ? 1.0f : -1.0f) * XL, (k ? 1.0f : -1.0f) * 0.25f);
        m.b.append(forks);
        m.b.append(wheels);
    }
    m.emit(plastic);

    // ---- clothes on the top bar (each piece on its own radius so they do not intersect) ----
    const float base = barR + 0.004f;
    // jacket (black): body + sleeves
    drape(m.b, -0.57f, -0.20f, 0.80f, 0.74f, barY, 0.0f, base, 0.045f, 9.0f, 11);
    sleeve(m.b, {-0.55f, barY - 0.04f, 0.02f}, 0.62f, 0.040f, 0.032f, 0.05f, -1.0f, 21);
    sleeve(m.b, {-0.25f, barY - 0.04f, 0.045f}, 0.58f, 0.040f, 0.030f, 0.10f, 1.0f, 22);
    m.emit(black, true);
    // shirt (pale blue-white)
    drape(m.b, -0.23f, 0.06f, 0.56f, 0.50f, barY, 0.0f, base + 0.012f, 0.05f, 11.0f, 31, 0.03f);
    sleeve(m.b, {-0.18f, barY - 0.05f, 0.05f}, 0.42f, 0.030f, 0.024f, 0.08f, -1.0f, 32);
    m.emit(shirtM, true);
    // towel
    drape(m.b, -0.03f, 0.34f, 0.84f, 0.78f, barY, 0.0f, base + 0.024f, 0.03f, 7.0f, 41, 0.01f);
    m.emit(towelM, true);

    // tote bag (black) hung by its handles at the right end, green bag behind it
    const float toteX = 0.46f;
    softBody(m.b, {toteX, barY - 0.62f, 0.075f}, 0.30f, 0.40f, 0.10f, 0.18f, 0.06f, false, 51);
    m.emit(black, true);
    m.b.roundedBox({toteX - 0.145f, barY - 0.625f, 0.028f}, {toteX + 0.145f, barY - 0.615f, 0.122f}, 0.004f, 2);
    m.emit(black);
    for (int h = 0; h < 2; ++h) {
        float zz = 0.075f + (h ? -0.035f : 0.035f);
        m.b.tube({{toteX - 0.11f, barY - 0.22f, zz}, {toteX - 0.07f, barY - 0.06f, zz * 0.4f},
                  {toteX - 0.02f, barY + barR + 0.010f, 0.0f}, {toteX + 0.02f, barY + barR + 0.010f, 0.0f},
                  {toteX + 0.07f, barY - 0.06f, zz * 0.4f}, {toteX + 0.11f, barY - 0.22f, zz}},
                 0.0075f, 6);
    }
    m.emit(strapM);
    // green carrier bag behind
    softBody(m.b, {0.50f, barY - 0.52f, -0.075f}, 0.24f, 0.36f, 0.06f, 0.15f, 0.07f, false, 61);
    m.emit(greenM, true);
    for (int h = 0; h < 2; ++h) {
        float zz = -0.075f + (h ? -0.02f : 0.02f);
        m.b.tube({{0.44f, barY - 0.17f, zz}, {0.46f, barY - 0.05f, -0.03f}, {0.49f, barY + barR + 0.008f, -0.01f},
                  {0.52f, barY + barR + 0.008f, -0.01f}, {0.55f, barY - 0.05f, -0.03f}, {0.57f, barY - 0.17f, zz}},
                 0.006f, 6);
    }
    m.emit(greenM);

    // ---- bottom shelf: crumpled light garment, kraft box with paper, black shoe box ----
    softBody(m.b, {-0.10f, 0.18f, 0.02f}, 0.46f, 0.26f, 0.32f, 0.0f, 0.10f, true, 71);
    m.emit(greyM, true);
    // kraft box
    m.b.roundedBox({-0.46f, 0.178f, -0.12f}, {-0.20f, 0.30f, 0.12f}, 0.003f, 2);
    m.emit(kraft);
    m.b.sheet(10, 6, [](float s, float t) {
        return vec3(-0.43f + 0.17f * s + 0.02f * t, 0.30f + 0.06f * std::sin(3.14159f * s) * (1 - t) + 0.01f * t, -0.08f + 0.14f * t);
    });
    m.emit(paperM, true);
    // black shoe box (lid + body), slightly tilted on the rails
    {
        MeshBuilder box;
        box.roundedBox({-0.17f, 0.0f, -0.115f}, {0.17f, 0.115f, 0.115f}, 0.003f, 2);
        box.transform(translate({0.30f, 0.178f, 0.0f}) * rotateY(-0.05f));
        m.b.append(box);
        MeshBuilder lid;
        lid.roundedBox({-0.176f, 0.088f, -0.121f}, {0.176f, 0.123f, 0.121f}, 0.003f, 2);
        lid.transform(translate({0.30f, 0.178f, 0.0f}) * rotateY(-0.05f));
        m.b.append(lid);
        m.emit(shoebox);
    }
}
