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
    // pale woven selvage along the long edges, slightly worn pile in the middle
    if (X > 0.1925f) { field = srgb(176, 204, 196); m = 0.0f; ln = 0.0f; }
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
    // low-frequency fade/wear (tile = 0.1 m) plus fibre fuzz, so clothes are never flat colour
    float fade = fbm2(u * 3.0f, v * 3.0f, 823, 3, 3);
    float fuzz = noise2(u * 140.0f, v * 140.0f, 824, 140);
    float a = (0.74f + 0.13f * t + 0.10f * n) * (0.84f + 0.30f * fade) * (0.96f + 0.08f * fuzz);
    return vec4(a, a, a, 0.84f + 0.07f * (1 - t) + 0.05f * fade);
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
struct DrapeP {
    float x0, x1, frontLen, backLen, barY, barZ, rad, amp, freq;
    uint32_t seed;
    float wobble;
};
vec3 drapePos(const DrapeP& p, float s, float t) {
    const float arc = 3.14159f * p.rad, total = p.frontLen + arc + p.backLen;
    const float xc = 0.5f * (p.x0 + p.x1);
    float d = t * total;
    float x = p.x0 + (p.x1 - p.x0) * s;
    float y, z, depth;
    // vertical pleats: soft sine folds along X whose depth grows with the distance from the bar
    float pleat = std::sin((s * 6.0f + 1.7f * float(p.seed % 5)) * 3.14159f + 2.0f * fbm2(s * 3.0f, 2.0f, p.seed + 3, 2));
    if (d < p.frontLen) {
        depth = p.frontLen - d;
        y = p.barY - depth;
        float n = fbm2(x * p.freq + float(p.seed), depth * 4.0f, p.seed, 3);
        float dk = smooth01(depth / 0.5f);
        z = p.barZ + p.rad + 0.006f + p.amp * dk * (0.15f + 1.2f * n + 0.07f * pleat);
        x = xc + (x - xc) * (1.0f - 0.03f * dk) + p.wobble * dk * (n - 0.5f);
    } else if (d < p.frontLen + arc) {
        float th = (d - p.frontLen) / p.rad;
        y = p.barY + p.rad * std::sin(th);
        z = p.barZ + p.rad * std::cos(th);
        depth = 0;
    } else {
        depth = d - p.frontLen - arc;
        y = p.barY - depth;
        float n = fbm2(x * p.freq + float(p.seed) + 31.0f, depth * 4.0f, p.seed + 1, 3);
        float dk = smooth01(depth / 0.5f);
        z = p.barZ - p.rad - 0.006f - p.amp * dk * (0.15f + 1.2f * n + 0.07f * pleat);
        x = xc + (x - xc) * (1.0f - 0.03f * dk) + p.wobble * dk * (n - 0.5f);
    }
    // ragged hem
    if (d < 0.02f || d > total - 0.02f) y += 0.01f * (fbm2(x * 30.0f, 3.0f, p.seed + 5, 2) - 0.5f);
    return vec3(x, y, z);
}
void drape(MeshBuilder& b, const DrapeP& p) {
    const float arc = 3.14159f * p.rad, total = p.frontLen + arc + p.backLen;
    (void)total;
    b.sheet(34, 52, [=](float s, float t) { return drapePos(p, s, t); });
}
// point on the front face at (s, distance below the bar), pushed out by `lift`
vec3 drapeFront(const DrapeP& p, float s, float below, float lift) {
    const float arc = 3.14159f * p.rad, total = p.frontLen + arc + p.backLen;
    float t = (p.frontLen - below) / total;
    vec3 q = drapePos(p, s, t);
    q.z += lift;
    return q;
}

// Hanging sleeve / tube of cloth: from `start` down by len, drifting by (fwd, side).
void sleeve(MeshBuilder& b, vec3 start, float len, float r0, float r1, float fwd, float side, uint32_t seed) {
    b.sheet(18, 14, [=](float s, float t) {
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

// Flat strap (two-sided ribbon) along a Catmull-Rom path; wdir = direction of the width.
void ribbon(MeshBuilder& b, const std::vector<vec3>& pts, vec3 wdir, float width, int n = 40) {
    const int cnt = int(pts.size());
    auto at = [&](float t) {
        float f = t * float(cnt - 1);
        int i = std::min(cnt - 2, int(f));
        float u = f - float(i);
        vec3 p0 = pts[size_t(std::max(0, i - 1))], p1 = pts[size_t(i)], p2 = pts[size_t(i + 1)], p3 = pts[size_t(std::min(cnt - 1, i + 2))];
        float u2 = u * u, u3 = u2 * u;
        return (p1 * 2.0f + (p2 - p0) * u + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * u2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * u3) * 0.5f;
    };
    b.sheet(2, n, [=](float s, float t) { return at(t) + wdir * ((s - 0.5f) * width); });
}

// Soft lumpy body of revolution-ish bag / heap: superellipse cross-section, height h.
// closedTop makes it a heap (ellipsoid-like); otherwise an open bag with a flared mouth.
void softBody(MeshBuilder& b, vec3 base, float w, float h, float d, float bulge, float crumple, bool closedTop,
              uint32_t seed) {
    b.sheet(30, 20, [=](float s, float t) {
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

// small helpers for parts along the X axis
void cylX(MeshBuilder& b, float x0, float x1, float y, float z, float r, int seg = 14) {
    MeshBuilder c;
    c.cylinder({0, 0, 0}, r, std::abs(x1 - x0), seg);
    c.transform(translate({std::max(x0, x1), y, z}) * rotZ(90.0f));   // +Y -> -X
    b.append(c);
}

// ---- caster: stem plate, fork, wheel + hub ------------------------------------------
void caster(MeshBuilder& wheels, MeshBuilder& hubs, MeshBuilder& forks, float x, float z, float turn) {
    MeshBuilder w, h, f;
    w.cylinder({-0.0085f, 0, 0}, 0.0345f, 0.017f, 24);
    w.transform(rotZ(90.0f));
    h.cylinder({0, 0, 0}, 0.017f, 0.021f, 14);
    h.transform(translate({0.0105f, 0, 0}) * rotZ(90.0f));
    // fork plates and the swivel stem
    f.roundedBox({-0.0140f, -0.026f, -0.012f}, {-0.0105f, 0.040f, 0.012f}, 0.0015f, 2);
    f.roundedBox({0.0105f, -0.026f, -0.012f}, {0.0140f, 0.040f, 0.012f}, 0.0015f, 2);
    f.roundedBox({-0.0140f, 0.034f, -0.014f}, {0.0140f, 0.043f, 0.014f}, 0.002f, 2);
    f.cylinder({0, 0.043f, 0}, 0.013f, 0.008f, 14);
    MeshBuilder wh = w;
    wh.append(h);
    wh.transform(translate({0, 0.0345f, 0}));
    f.transform(translate({0, 0.0345f, 0}));
    wh.transform(rotateY(turn));
    f.transform(rotateY(turn));
    wh.transform(translate({x, 0, z}));
    f.transform(translate({x, 0, z}));
    wheels.append(wh);
    forks.append(f);
    (void)hubs;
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

    uint32_t white = m.material(mat("clothes_rack/enamel", vec3(0.70f), 0.36f));
    uint32_t chrome = m.material(mat("clothes_rack/chrome", vec3(0.58f), 0.10f, 1.0f));
    uint32_t steel = m.material(mat("clothes_rack/screw", vec3(0.52f), 0.34f, 1.0f));
    uint32_t plastic = m.material(mat("clothes_rack/plastic", vec3(0.66f), 0.46f));
    uint32_t tyre = m.material(mat("clothes_rack/tyre", srgb(150, 150, 146), 0.62f));
    uint32_t black = cloth("clothes_rack/black", srgb(21, 22, 25));
    uint32_t jacketM = cloth("clothes_rack/jacket", srgb(32, 33, 36));
    uint32_t shirtM = cloth("clothes_rack/shirt", srgb(176, 190, 212));
    uint32_t greenM = cloth("clothes_rack/green", srgb(48, 148, 58));
    uint32_t greyM = cloth("clothes_rack/grey", srgb(166, 170, 174));
    uint32_t greyDM = cloth("clothes_rack/greyd", srgb(120, 124, 130));
    uint32_t creamM = cloth("clothes_rack/cream", srgb(224, 200, 170));
    uint32_t strapM = m.material(mat("clothes_rack/strap", srgb(18, 18, 20), 0.7f));
    uint32_t beltM = m.material(mat("clothes_rack/belt", srgb(14, 14, 15), 0.45f));
    uint32_t seamM = m.material(mat("clothes_rack/seam", srgb(40, 40, 44), 0.8f));
    uint32_t buttonM = m.material(mat("clothes_rack/button", srgb(224, 226, 230), 0.4f));
    uint32_t kraft = m.material(mat("clothes_rack/kraft", srgb(172, 134, 92), 0.85f));
    uint32_t paperM = m.material(mat("clothes_rack/paper", srgb(226, 224, 216), 0.8f));
    uint32_t labelM = m.material(mat("clothes_rack/label", srgb(214, 206, 184), 0.7f));
    uint32_t inkM = m.material(mat("clothes_rack/ink", srgb(40, 40, 44), 0.6f));
    uint32_t shoebox = m.material(mat("clothes_rack/shoebox", srgb(30, 30, 32), 0.55f));

    const float barY = 1.525f, barR = 0.0115f, XL = 0.50f, TR = 0.0155f;
    // ---- frame: white plastic-coated tube ----
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        m.b.tube({{sx * XL, 0.09f, -0.255f}, {sx * XL, 0.09f, 0.255f}}, TR, 12);            // foot runner
        m.b.tube({{sx * XL, 0.09f, 0.0f}, {sx * XL, 0.885f, 0.0f}}, TR, 12);                // lower upright
    }
    for (int k = 0; k < 2; ++k) {
        float z = k ? 0.20f : -0.20f;
        m.b.tube({{-XL, 0.17f, z}, {XL, 0.17f, z}}, 0.0085f, 8);                            // shelf rails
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
        m.b.tube({{sx * XL, 0.86f, 0.0f}, {sx * XL, barY - 0.02f, 0.0f}}, 0.0125f, 12);
    }
    m.b.tube({{-0.552f, barY, 0.0f}, {0.552f, barY, 0.0f}}, barR, 14);
    m.emit(chrome);
    // plastic: adjustment collars + knobs, top elbows, end caps, runner caps, base blocks
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        m.b.cylinder({sx * XL, 0.835f, 0.0f}, 0.0215f, 0.052f, 16);
        m.b.cylinder({sx * XL, 0.828f, 0.0f}, 0.0190f, 0.008f, 16);
        cylX(m.b, sx * XL, sx * (XL + 0.034f), 0.862f, 0.0f, 0.0075f, 10);        // clamp knob stem
        cylX(m.b, sx * (XL + 0.030f), sx * (XL + 0.038f), 0.862f, 0.0f, 0.0125f, 12);
        // elbow joint with a sleeve around the bar
        m.b.roundedBox({sx * XL - 0.0195f, barY - 0.060f, -0.0195f}, {sx * XL + 0.0195f, barY + 0.0185f, 0.0195f}, 0.007f, 3);
        cylX(m.b, sx * XL - 0.024f, sx * XL + 0.024f, barY, 0.0f, 0.0185f, 16);
        // cap on the bar end
        MeshBuilder cap;
        cap.sphere({0, 0, 0}, 0.0140f, 14, 8);
        cap.transform(translate({sx * 0.560f, barY, 0.0f}) * scale({0.9f, 1.0f, 1.0f}));
        m.b.append(cap);
        // runner end caps
        for (int k = 0; k < 2; ++k) m.b.sphere({sx * XL, 0.09f, (k ? 0.255f : -0.255f)}, 0.0162f, 12, 8);
        // moulded base block where the upright meets the runner
        m.b.roundedBox({sx * XL - 0.0215f, 0.065f, -0.030f}, {sx * XL + 0.0215f, 0.135f, 0.030f}, 0.008f, 3);
        // shelf-rail clips
        for (int k = 0; k < 2; ++k) {
            float z = k ? 0.20f : -0.20f;
            m.b.roundedBox({sx * XL - 0.015f, 0.155f, z - 0.015f}, {sx * XL + 0.015f, 0.185f, z + 0.015f}, 0.005f, 2);
        }
    }
    m.emit(plastic);
    {
        MeshBuilder wheels, hubs, forks;
        const float turns[4] = {0.25f, -0.15f, 0.55f, -0.35f};
        int n = 0;
        for (int i = 0; i < 2; ++i)
            for (int k = 0; k < 2; ++k) caster(wheels, hubs, forks, (i ? 1.0f : -1.0f) * XL, (k ? 1.0f : -1.0f) * 0.255f, turns[n++]);
        m.b.append(forks);
        m.emit(plastic);
        m.b.append(wheels);
        m.emit(tyre);
    }
    // screws / rivets on the joints
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        for (int k = 0; k < 2; ++k) {
            cylX(m.b, sx * (XL + 0.0215f), sx * (XL + 0.0245f), 0.100f, (k ? 0.014f : -0.014f), 0.0042f, 8);
            cylX(m.b, sx * (XL + 0.0185f), sx * (XL + 0.0210f), barY - 0.035f, (k ? 0.010f : -0.010f), 0.0034f, 8);
        }
        cylX(m.b, sx * (XL + 0.0215f), sx * (XL + 0.0240f), 0.855f, 0.0f, 0.0032f, 8);
    }
    m.emit(steel);

    // ---- clothes on the top bar (each piece on its own radius so they do not intersect) ----
    const float base = barR + 0.004f;
    // black trousers/jacket: body + short sleeves + collar
    const DrapeP jk{-0.540f, -0.205f, 0.80f, 0.74f, barY, 0.0f, base, 0.085f, 7.0f, 11, 0.03f};
    drape(m.b, jk);
    sleeve(m.b, {-0.520f, barY - 0.04f, 0.022f}, 0.60f, 0.040f, 0.030f, 0.05f, -1.0f, 21);
    sleeve(m.b, {-0.250f, barY - 0.04f, 0.048f}, 0.56f, 0.040f, 0.030f, 0.10f, 1.0f, 22);
    m.emit(jacketM, true);
    // shirt (pale blue-white) with collar band, placket seam and buttons
    const DrapeP sh{-0.235f, 0.055f, 0.56f, 0.50f, barY, 0.0f, base + 0.012f, 0.05f, 11.0f, 31, 0.03f};
    drape(m.b, sh);
    sleeve(m.b, {-0.185f, barY - 0.05f, 0.05f}, 0.42f, 0.030f, 0.022f, 0.08f, -1.0f, 32);
    m.emit(shirtM, true);
    {   // collar stand + two collar leaves folded over the bar
        for (int sd = 0; sd < 2; ++sd) {
            float o = sd ? 1.0f : -1.0f;
            m.b.sheet(8, 6, [=](float s, float t) {
                float x = -0.09f + o * (0.004f + 0.050f * s);
                float y = barY + 0.020f - 0.060f * t - 0.012f * s;
                float z = 0.030f + 0.034f * t + 0.012f * s * (1 - t);
                return vec3(x, y, z);
            });
        }
        m.emit(shirtM, true);
        std::vector<vec3> seam;
        for (int i = 0; i <= 14; ++i) seam.push_back(drapeFront(sh, 0.40f, 0.04f + 0.50f * i / 14.0f, 0.0018f));
        m.b.tube(seam, 0.0012f, 4, false);
        m.emit(seamM);
        for (int i = 0; i < 6; ++i) m.b.sphere(drapeFront(sh, 0.40f, 0.10f + 0.075f * i, 0.0030f), 0.0034f, 8, 5);
        m.emit(buttonM);
    }
    // belt with a buckle, hanging between the shirt and the towel
    {
        const float bx = 0.07f;
        std::vector<vec3> pts = {{bx, barY - 0.30f, base + 0.040f}, {bx + 0.004f, barY - 0.16f, base + 0.052f}, {bx, barY - 0.04f, base + 0.040f},
                                 {bx, barY + base + 0.020f, 0.0f}, {bx, barY - 0.04f, -base - 0.040f}, {bx - 0.004f, barY - 0.20f, -base - 0.052f}};
        ribbon(m.b, pts, vec3(1, 0, 0), 0.032f, 48);
        m.emit(beltM, true);
        m.b.roundedBox({bx - 0.020f, barY - 0.130f, base + 0.052f}, {bx + 0.020f, barY - 0.092f, base + 0.058f}, 0.0025f, 2);
        m.emit(chrome);
        m.b.roundedBox({bx - 0.012f, barY - 0.122f, base + 0.057f}, {bx + 0.012f, barY - 0.100f, base + 0.0585f}, 0.001f, 2);
        m.emit(beltM);
    }
    // towel
    const DrapeP tw{-0.025f, 0.355f, 0.84f, 0.78f, barY, 0.0f, base + 0.024f, 0.03f, 7.0f, 41, 0.01f};
    drape(m.b, tw);
    m.emit(towelM, true);

    // tote bag (black) hung by its handles at the right end, green bag + cream bag behind it
    const float toteX = 0.455f;
    // cream carrier bag with a pink-orange item showing (behind everything)
    softBody(m.b, {0.40f, barY - 0.42f, -0.095f}, 0.14f, 0.30f, 0.07f, 0.10f, 0.10f, false, 66);
    m.emit(creamM, true);
    softBody(m.b, {0.395f, barY - 0.37f, -0.090f}, 0.06f, 0.14f, 0.05f, 0.05f, 0.10f, true, 67);
    m.emit(greyDM, true);
    softBody(m.b, {toteX, barY - 0.62f, 0.075f}, 0.31f, 0.40f, 0.10f, 0.18f, 0.06f, false, 51);
    m.emit(black, true);
    m.b.roundedBox({toteX - 0.150f, barY - 0.627f, 0.026f}, {toteX + 0.150f, barY - 0.614f, 0.124f}, 0.005f, 2);
    m.emit(black);
    // wide flat straps looping over the bar, with a stitched box where they meet the bag
    for (int h = 0; h < 2; ++h) {
        float zz = 0.075f + (h ? -0.032f : 0.032f);
        std::vector<vec3> pts = {{toteX - 0.105f, barY - 0.225f, zz}, {toteX - 0.075f, barY - 0.10f, zz * 0.55f},
                                 {toteX - 0.035f, barY + barR + 0.010f, 0.0f}, {toteX + 0.035f, barY + barR + 0.010f, 0.0f},
                                 {toteX + 0.075f, barY - 0.10f, zz * 0.55f}, {toteX + 0.105f, barY - 0.225f, zz}};
        ribbon(m.b, pts, vec3(0.8f, 0.0f, 0.1f), 0.024f, 44);
    }
    m.emit(strapM, true);
    for (int h = 0; h < 2; ++h) {
        float zz = 0.075f + (h ? -0.05f : 0.05f);
        (void)zz;
    }
    {   // seams: rim stitching and side seams of the tote
        std::vector<vec3> rim;
        for (int i = 0; i <= 20; ++i) rim.push_back({toteX - 0.124f + 0.248f * i / 20.0f, barY - 0.236f, 0.1255f});
        m.b.tube(rim, 0.0012f, 4, false);
        m.b.tube({{toteX - 0.152f, barY - 0.62f, 0.100f}, {toteX - 0.158f, barY - 0.43f, 0.115f}, {toteX - 0.150f, barY - 0.23f, 0.118f}}, 0.0012f, 4, false);
        m.emit(seamM);
    }
    // green carrier bag behind, flat green straps
    softBody(m.b, {0.50f, barY - 0.52f, -0.075f}, 0.24f, 0.36f, 0.06f, 0.15f, 0.07f, false, 61);
    m.emit(greenM, true);
    for (int h = 0; h < 2; ++h) {
        float zz = -0.075f + (h ? -0.02f : 0.02f);
        std::vector<vec3> pts = {{0.44f, barY - 0.17f, zz}, {0.46f, barY - 0.07f, -0.03f}, {0.49f, barY + barR + 0.008f, -0.01f},
                                 {0.52f, barY + barR + 0.008f, -0.01f}, {0.55f, barY - 0.07f, -0.03f}, {0.57f, barY - 0.17f, zz}};
        ribbon(m.b, pts, vec3(0.9f, 0.0f, 0.1f), 0.022f, 36);
    }
    m.emit(greenM, true);

    // ---- bottom shelf: crumpled grey hoodie, kraft box with tissue paper, black shoe box ----
    softBody(m.b, {-0.13f, 0.18f, 0.035f}, 0.40f, 0.21f, 0.30f, 0.0f, 0.30f, true, 71);     // body
    m.emit(greyM, true);
    softBody(m.b, {0.04f, 0.18f, -0.045f}, 0.24f, 0.15f, 0.20f, 0.0f, 0.32f, true, 73);     // hood
    m.emit(greyDM, true);
    m.b.sheet(18, 14, [](float s, float t) {   // a sleeve lying out over the front rail
        float a = s * 6.28318f, r = 0.040f - 0.012f * t;
        float n = fbm2(s * 6.0f + 3.0f, t * 4.0f, 76, 3, 6);
        r *= (0.85f + 0.4f * n) * (1.0f - smooth01((t - 0.86f) / 0.14f) * 0.92f);   // closed tip
        float cx = -0.27f - 0.10f * t + 0.03f * std::sin(t * 5.0f);
        float cz = 0.10f + 0.20f * t;
        return vec3(cx + std::cos(a) * r * 1.1f, 0.205f + std::sin(a) * r * 0.8f - 0.012f * t, cz);
    });
    m.emit(greyM, true);
    {   // rib hem and kangaroo-pocket seam as thin rolled tubes, drawcord with aglets
        std::vector<vec3> hem;
        for (int i = 0; i <= 16; ++i) {
            float a = 6.2832f * float(i) / 16.0f;
            hem.push_back({-0.13f + 0.185f * std::cos(a), 0.186f + 0.004f * std::sin(a * 3.0f), 0.035f + 0.135f * std::sin(a)});
        }
        m.b.tube(hem, 0.0045f, 5, false);
        m.b.tube({{-0.06f, 0.27f, 0.20f}, {-0.05f, 0.23f, 0.215f}, {-0.07f, 0.20f, 0.19f}}, 0.0022f, 5);
        m.b.tube({{-0.03f, 0.26f, 0.205f}, {-0.02f, 0.22f, 0.225f}}, 0.0022f, 5);
        m.emit(greyDM);
    }
    // kraft box with flaps, a label and tissue paper
    m.b.roundedBox({-0.46f, 0.178f, -0.12f}, {-0.20f, 0.285f, 0.12f}, 0.003f, 2);
    m.emit(kraft);
    m.b.quad({-0.40f, 0.205f, 0.1225f}, {0.11f, 0, 0}, {0, 0.050f, 0});     // label on the front of the box
    m.emit(labelM);
    for (int r = 0; r < 4; ++r) m.b.quad({-0.390f, 0.212f + 0.010f * r, 0.1228f}, {0.05f + 0.012f * float(r % 2), 0, 0}, {0, 0.0028f, 0});
    m.emit(inkM);
    m.b.sheet(14, 8, [](float s, float t) {
        return vec3(-0.44f + 0.21f * s + 0.02f * t, 0.285f + 0.060f * std::sin(3.14159f * s) * (1 - t) * (0.8f + 0.5f * fbm2(s * 7.0f, t * 5.0f, 78, 3)) + 0.012f * t,
                    -0.08f + 0.15f * t);
    });
    m.emit(paperM, true);
    // black shoe box (body + lid with a visible gap), slightly rotated on the rails, with a label
    {
        MeshBuilder box, lid;
        box.roundedBox({-0.17f, 0.0f, -0.115f}, {0.17f, 0.092f, 0.115f}, 0.003f, 2);
        lid.roundedBox({-0.176f, 0.090f, -0.121f}, {0.176f, 0.125f, 0.121f}, 0.003f, 2);
        const mat4 pose = translate({0.30f, 0.178f, 0.0f}) * rotateY(-0.05f);
        box.transform(pose); lid.transform(pose);
        m.b.append(box); m.b.append(lid);
        m.emit(shoebox);
        m.b.quad({-0.10f, 0.1256f, 0.040f}, {0.075f, 0, 0}, {0, 0, -0.060f});
        m.b.transform(pose);
        m.emit(labelM);
    }
}
