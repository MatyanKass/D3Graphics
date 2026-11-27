// Things on the deep window sill, left to right: an echeveria in a terracotta pot on its
// saucer (gravel top dressing), basil in a speckled stoneware pot, a small oak-framed
// print (an original landscape: sun over layered hills) leaning against the window frame,
// a candle in a heavy glass tumbler, a stack of three cloth-bound books and a sage
// stoneware mug.
// Origin: the sill top surface (y = 0), centred; front (+Z) faces into the room. The
// window frame stands at z = -0.115, the sill front edge at z = +0.20.
#include "model.h"

namespace {
using namespace showcase;
using d3::gfx::Vertex;

float smooth(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t ihash(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// Value noise with independent periods along both axes (0 = not periodic).
float pnoise(float x, float y, int px, int py, uint32_t seed) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - xi, fy = y - yi;
    auto wx = [&](int a) { return px > 0 ? ((a % px) + px) % px : a; };
    auto wy = [&](int a) { return py > 0 ? ((a % py) + py) % py : a; };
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

vec3 mix3(vec3 a, vec3 b, float t) { return a * (1.0f - t) + b * t; }

// ---- Atlas layout (texture "sill_decor/atlas", 1024 x 1024) ---------------------------
struct Rect { float u0, v0, u1, v1; };
const Rect kPrint = {0.0f, 0.0f, 0.5f, 0.5f};
const Rect kCloth[3] = {{0.5f, 0.0f, 0.6667f, 0.5f}, {0.6667f, 0.0f, 0.8333f, 0.5f}, {0.8333f, 0.0f, 1.0f, 0.5f}};
const Rect kPages = {0.0f, 0.5f, 0.25f, 0.75f};
const Rect kOak = {0.25f, 0.5f, 0.5f, 0.75f};
const Rect kSucc = {0.0f, 0.75f, 0.25f, 1.0f};
const Rect kBasil = {0.25f, 0.75f, 0.5f, 1.0f};
const Rect kGlaze = {0.5f, 0.5f, 1.0f, 1.0f};
// Texture "sill_decor/earth": terracotta, buff stoneware (unglazed feet), potting soil.
const Rect kTerra = {0.0f, 0.0f, 1.0f, 0.4f};
const Rect kBuff = {0.0f, 0.4f, 1.0f, 0.5f};
const Rect kSoil = {0.0f, 0.5f, 1.0f, 1.0f};

bool inRect(const Rect& r, float u, float v, float& lu, float& lv) {
    if (u < r.u0 || u >= r.u1 || v < r.v0 || v >= r.v1) return false;
    lu = (u - r.u0) / (r.u1 - r.u0);
    lv = (v - r.v0) / (r.v1 - r.v0);
    return true;
}
// Atlas coordinate of a local (0..1) position in a region, kept 4 texels off its border.
vec2 at(const Rect& r, float lu, float lv) {
    const float m = 4.0f / 1024.0f;
    lu = clampf(lu, 0.0f, 1.0f);
    lv = clampf(lv, 0.0f, 1.0f);
    return {r.u0 + m + lu * (r.u1 - r.u0 - 2 * m), r.v0 + m + lv * (r.v1 - r.v0 - 2 * m)};
}

struct Tex { vec3 c; float rough; float h; };

// The print: an original screen-print style landscape. lu across (0.11 m), lv down (0.16 m).
Tex printArt(float lu, float lv) {
    float grain = pfbm(lu * 90.0f, lv * 130.0f, 0, 0, 501, 2);
    float edge = 0.006f * (pfbm(lu * 40.0f, lv * 55.0f, 0, 0, 502, 3) - 0.5f);  // ragged ink edges
    vec3 paper = srgb(238, 230, 212);
    vec3 c = mix3(paper, srgb(232, 216, 190), 0.6f * smooth(0.0f, 0.5f, lv));  // warm sky gradient
    // sun (behind the hills), slightly off-register
    float dx = (lu - 0.63f) * 0.11f, dy = (lv - 0.31f) * 0.16f;
    float sun = 1.0f - smooth(-0.0006f, 0.0006f, std::sqrt(dx * dx + dy * dy) - 0.021f + edge * 0.3f);
    float inkTex = 0.92f + 0.08f * pfbm(lu * 30.0f, lv * 44.0f, 0, 0, 503, 3);
    c = mix3(c, srgb(204, 110, 76) * inkTex, sun * 0.95f);
    auto hill = [&](float base, float a1, float f1, float p1, float a2, float f2, float p2) {
        float y = base + a1 * std::cos(2.0f * kPi * (lu * f1 + p1)) + a2 * std::cos(2.0f * kPi * (lu * f2 + p2));
        return smooth(-0.004f, 0.004f, lv - y + edge);
    };
    float h1 = hill(0.50f, 0.045f, 0.7f, 0.15f, 0.020f, 1.6f, 0.4f);
    float h2 = hill(0.64f, 0.050f, 0.55f, 0.62f, 0.018f, 1.9f, 0.1f);
    float h3 = hill(0.79f, 0.035f, 0.8f, 0.30f, 0.015f, 2.3f, 0.7f);
    c = mix3(c, srgb(160, 170, 132) * inkTex, h1);
    c = mix3(c, srgb(96, 116, 98) * inkTex, h2);
    c = mix3(c, srgb(50, 64, 66) * inkTex, h3);
    // a thin river of paper showing through the front hill
    float riv = 1.0f - smooth(0.0f, 0.012f, std::fabs(lu - 0.36f - 0.12f * (lv - 0.8f) - 0.03f * std::cos(lv * 9.0f)));
    c = mix3(c, srgb(214, 206, 186), riv * h3 * smooth(0.82f, 0.9f, lv) * 0.8f);
    c = c * (0.97f + 0.05f * grain);
    return {c, 0.82f, 0.5f + 0.1f * (grain - 0.5f)};
}

// Book cloth: fine linen-like weave, mottled, rubbed lighter at the corners and edges.
Tex bookCloth(float lu, float lv, int book) {
    const vec3 cols[3] = {srgb(72, 104, 98), srgb(186, 146, 70), srgb(132, 60, 50)};
    float weave = pfbm(lu * 36.0f, lv * 60.0f, 0, 0, 511 + book, 2);
    float mott = pfbm(lu * 6.0f, lv * 8.0f, 0, 0, 515 + book, 3);
    float edge = std::fmin(std::fmin(lu, 1.0f - lu) * 0.16f, std::fmin(lv, 1.0f - lv) * 0.23f);  // metres-ish
    float corner = (1.0f - smooth(0.0f, 0.012f, std::fmin(lu, 1.0f - lu) * 0.16f)) * (1.0f - smooth(0.0f, 0.012f, std::fmin(lv, 1.0f - lv) * 0.23f));
    float rub = (1.0f - smooth(0.0f, 0.004f, edge)) * 0.35f + corner * 0.5f;
    rub *= 0.6f + 0.6f * pfbm(lu * 40.0f, lv * 50.0f, 0, 0, 519 + book, 2);
    vec3 c = cols[book] * (0.93f + 0.10f * mott + 0.06f * (weave - 0.5f));
    c = mix3(c, c * 1.35f + vec3(0.03f), clampf(rub, 0.0f, 0.7f));
    return {c, 0.78f + 0.08f * weave + 0.08f * rub, 0.5f + 0.25f * (weave - 0.5f) - 0.1f * rub};
}

// Page edges: lu across the block thickness, lv along the edge. Faint irregular striation,
// slightly yellowed and dusty towards the covers.
Tex pageEdges(float lu, float lv) {
    float str = pnoise(lu * 30.0f, lv * 3.0f, 0, 0, 521);
    float str2 = pnoise(lu * 60.0f + 3.0f, lv * 5.0f, 0, 0, 522);
    float yellow = 1.0f - smooth(0.0f, 0.12f, std::fmin(lu, 1.0f - lu));
    vec3 c = srgb(236, 228, 208) * (0.93f + 0.06f * str + 0.04f * str2);
    c = mix3(c, srgb(214, 196, 160), 0.5f * yellow);
    return {c, 0.86f, 0.5f + 0.25f * (str - 0.5f) + 0.15f * (str2 - 0.5f)};
}

// Light oak frame moulding, grain along lv (domain-warped, low frequency: no moire).
Tex oak(float lu, float lv) {
    float w = pfbm(lu * 3.0f, lv * 2.0f, 0, 0, 531, 3);
    float g = pfbm(lu * 22.0f + w * 3.0f, lv * 2.5f, 0, 0, 532, 4);
    float pores = pnoise(lu * 55.0f, lv * 18.0f, 0, 0, 533);
    float k = smooth(0.35f, 0.75f, g);
    vec3 c = mix3(srgb(204, 170, 126), srgb(170, 130, 88), k);
    c = c * (1.0f - 0.08f * smooth(0.7f, 0.95f, pores));
    return {c, 0.46f + 0.1f * k, 0.5f + 0.2f * (g - 0.5f) - 0.15f * smooth(0.7f, 0.95f, pores)};
}

// Echeveria leaf: lv base -> tip, lu around the cross-section (edges at 0, 0.5, 1).
Tex succLeaf(float lu, float lv) {
    float margin = std::pow(std::fabs(std::cos(2.0f * kPi * lu)), 6.0f);
    float bloom = pfbm(lu * 24.0f, lv * 30.0f, 24, 0, 541, 3);
    vec3 c = mix3(srgb(186, 200, 164), srgb(150, 180, 168), smooth(0.0f, 0.35f, lv));
    float blush = smooth(0.72f, 1.0f, lv) * (0.5f + 0.5f * margin) + 0.35f * margin * smooth(0.3f, 0.8f, lv);
    c = mix3(c, srgb(196, 124, 124), clampf(blush, 0.0f, 0.9f));
    c = mix3(c, srgb(206, 216, 210), 0.30f * bloom);  // farina, the powdery bloom
    return {c, 0.55f + 0.12f * bloom, 0.5f + 0.15f * (bloom - 0.5f)};
}

// Basil leaf: lv base -> tip, lu across (midrib at 0.5). Glossy, quilted between veins.
Tex basilLeaf(float lu, float lv) {
    float ax = std::fabs(lu - 0.5f);
    float mid = 1.0f - smooth(0.006f, 0.020f, ax);
    float w = lv * 6.0f - ax * 2.4f;
    float f = w - std::floor(w);
    float lat = (1.0f - smooth(0.0f, 0.09f, std::fmin(f, 1.0f - f))) * smooth(0.02f, 0.06f, ax) * (1.0f - smooth(0.36f, 0.46f, ax)) *
                smooth(0.05f, 0.15f, lv) * (1.0f - smooth(0.85f, 0.95f, lv));
    float veins = clampf(mid + 0.7f * lat, 0.0f, 1.0f);
    float n = pfbm(lu * 12.0f, lv * 12.0f, 0, 0, 551, 3);
    vec3 c = mix3(srgb(58, 120, 40), srgb(78, 140, 52), n);
    c = mix3(c, srgb(132, 178, 96), 0.55f * veins);
    c = c * (1.0f - 0.12f * smooth(0.40f, 0.5f, ax));  // darker margin
    float quilt = (1.0f - veins) * (0.5f + 0.5f * std::sin(kPi * clampf(f, 0.0f, 1.0f)));
    return {c, 0.36f + 0.1f * veins, 0.35f + 0.45f * quilt - 0.2f * veins};
}

// Speckled stoneware glaze (neutral; the materials tint it). lu around (periodic), lv up
// (height / 0.10 m). Iron speckles 2-3 texels, glaze breaking brown at the rim.
Tex glaze(float lu, float lv) {
    float sp = pnoise(lu * 120.0f, lv * 120.0f, 120, 0, 561);
    float sp2 = pnoise(lu * 80.0f + 7.0f, lv * 80.0f, 80, 0, 562);
    float speck = smooth(0.90f, 0.96f, sp) + 0.5f * smooth(0.92f, 0.97f, sp2);
    float pool = pfbm(lu * 8.0f, lv * 6.0f, 8, 0, 563, 3);
    vec3 c = vec3(0.80f, 0.79f, 0.76f) * (0.95f + 0.07f * pool);
    float rim = smooth(0.83f, 0.88f, lv) * (0.6f + 0.4f * pnoise(lu * 30.0f, lv * 10.0f, 30, 0, 564));
    c = mix3(c, vec3(0.62f, 0.50f, 0.38f), 0.55f * rim);
    c = mix3(c, vec3(0.30f, 0.24f, 0.18f), clampf(speck, 0.0f, 0.8f));
    return {c, 0.16f + 0.06f * pool + 0.1f * rim, 0.5f + 0.05f * (pool - 0.5f) - 0.06f * speck};
}

Tex atlasTex(float u, float v) {
    float lu = 0.0f, lv = 0.0f;
    if (inRect(kPrint, u, v, lu, lv)) return printArt(lu, lv);
    for (int i = 0; i < 3; ++i)
        if (inRect(kCloth[i], u, v, lu, lv)) return bookCloth(lu, lv, i);
    if (inRect(kPages, u, v, lu, lv)) return pageEdges(lu, lv);
    if (inRect(kOak, u, v, lu, lv)) return oak(lu, lv);
    if (inRect(kSucc, u, v, lu, lv)) return succLeaf(lu, lv);
    if (inRect(kBasil, u, v, lu, lv)) return basilLeaf(lu, lv);
    inRect(kGlaze, u, v, lu, lv);
    return glaze(lu, lv);
}

// Terracotta (lu around, periodic; lv = height / 0.12 m): mottled fired clay, pale
// efflorescence towards the rim and a darker damp band at the foot.
Tex terracotta(float lu, float lv) {
    float m = pfbm(lu * 10.0f, lv * 4.0f, 10, 0, 571, 4);
    float fine = pfbm(lu * 160.0f, lv * 60.0f, 160, 0, 572, 2);
    float bloom = smooth(0.45f, 0.85f, lv) * smooth(0.45f, 0.75f, pfbm(lu * 6.0f, lv * 5.0f, 6, 0, 573, 3));
    float damp = 1.0f - smooth(0.02f, 0.2f, lv);
    vec3 c = mix3(srgb(190, 104, 70), srgb(168, 86, 58), m);
    c = c * (0.94f + 0.1f * fine);
    c = mix3(c, srgb(214, 190, 170), 0.45f * bloom);
    c = c * (1.0f - 0.18f * damp);
    return {c, 0.86f + 0.06f * fine - 0.05f * damp, 0.5f + 0.25f * (fine - 0.5f)};
}
Tex buffClay(float lu, float lv) {
    float fine = pfbm(lu * 160.0f, lv * 20.0f, 160, 0, 581, 2);
    vec3 c = srgb(196, 178, 150) * (0.93f + 0.1f * fine);
    return {c, 0.8f, 0.5f + 0.2f * (fine - 0.5f)};
}
// Potting soil seen from above: dark crumbs, bits of bark, a few perlite grains.
Tex soil(float lu, float lv) {
    float crumbs = pfbm(lu * 60.0f, lv * 60.0f, 0, 0, 591, 3);
    float bark = smooth(0.80f, 0.88f, pnoise(lu * 30.0f, lv * 45.0f, 0, 0, 592));
    float perl = smooth(0.90f, 0.95f, pnoise(lu * 70.0f, lv * 70.0f, 0, 0, 593));
    vec3 c = mix3(srgb(44, 34, 28), srgb(74, 56, 42), crumbs);
    c = mix3(c, srgb(110, 74, 48), 0.7f * bark);
    c = mix3(c, srgb(214, 210, 200), perl);
    return {c, 0.93f - 0.2f * perl, 0.3f + 0.5f * crumbs + 0.3f * perl};
}
Tex earthTex(float u, float v) {
    float lu = 0.0f, lv = 0.0f;
    if (inRect(kTerra, u, v, lu, lv)) return terracotta(lu, lv);
    if (inRect(kBuff, u, v, lu, lv)) return buffClay(lu, lv);
    inRect(kSoil, u, v, lu, lv);
    return soil(lu, lv);
}

// ---- UV helpers -----------------------------------------------------------------------
// Lathe vertices from `b0`: lu = around (0..1), lv = height / hScale; caps planar.
void lathe(MeshBuilder& b, vec3 base, const std::vector<vec2>& prof, int seg, const Rect& r, float hScale,
           bool closeBottom = true, bool closeTop = true) {
    uint32_t b0 = uint32_t(b.vertices.size());
    b.lathe(base, prof, seg, closeBottom, closeTop);
    uint32_t ring = uint32_t(seg + 1), nSide = uint32_t(prof.size()) * ring;
    for (uint32_t i = b0; i < b.vertices.size(); ++i) {
        Vertex& v = b.vertices[i];
        vec2 t;
        if (i - b0 < nSide) {
            uint32_t k = (i - b0) % ring;
            t = at(r, float(k) / seg, (v.py - base.y) / hScale);
        } else {
            t = at(r, 0.5f + (v.px - base.x) * 2.0f, 0.5f + (v.pz - base.z) * 2.0f);
        }
        v.u = t.x;
        v.v = t.y;
    }
}
// Box faces: each face maps its own extent onto the region; lv runs along the longer side.
void boxUV(MeshBuilder& b, uint32_t b0, vec3 mn, vec3 mx, const Rect& r) {
    vec3 ext = mx - mn;
    for (uint32_t i = b0; i < b.vertices.size(); ++i) {
        Vertex& v = b.vertices[i];
        vec3 n(std::fabs(v.nx), std::fabs(v.ny), std::fabs(v.nz));
        int ax = (n.x > n.y && n.x > n.z) ? 0 : (n.y > n.z ? 1 : 2);
        int a = (ax + 1) % 3, c = (ax + 2) % 3;
        if (ext[a] > ext[c]) std::swap(a, c);
        vec3 p(v.px, v.py, v.pz);
        vec2 t = at(r, (p[a] - mn[a]) / ext[a], (p[c] - mn[c]) / ext[c]);
        v.u = t.x;
        v.v = t.y;
    }
}
void roundedBoxUV(MeshBuilder& b, vec3 mn, vec3 mx, float rad, int seg, const Rect& r) {
    uint32_t b0 = uint32_t(b.vertices.size());
    b.roundedBox(mn, mx, rad, seg);
    boxUV(b, b0, mn, mx, r);
}
void constUV(MeshBuilder& b, uint32_t b0, vec2 t) {
    for (uint32_t i = b0; i < b.vertices.size(); ++i) {
        b.vertices[i].u = t.x;
        b.vertices[i].v = t.y;
    }
}
void sheetUV(MeshBuilder& b, uint32_t b0, int nu, int nv, const Rect& r) {
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            vec2 t = at(r, float(i) / nu, float(j) / nv);
            Vertex& v = b.vertices[b0 + uint32_t(j * (nu + 1) + i)];
            v.u = t.x;
            v.v = t.y;
        }
}

// ---- Parts ----------------------------------------------------------------------------
// Fleshy echeveria leaf in local space: length along +X, width along Z, thickness along Y.
void succulentLeaf(MeshBuilder& b, float L, float W, float T, float cup, float bend, const mat4& xf) {
    MeshBuilder lf;
    const int nu = 10, nv = 8;
    lf.sheet(nu, nv, [&](float s, float t) {
        float a = 2.0f * kPi * (1.0f - s);
        float wt = t < 0.68f ? 0.40f + 0.60f * std::sin(t / 0.68f * kPi * 0.5f)
                             : std::sqrt(std::fmax(0.0f, 1.0f - std::pow((t - 0.68f) / 0.32f, 2.0f)));
        float tip = smooth(0.80f, 1.0f, t);
        float w = W * 0.5f * wt * (1.0f - 0.25f * tip);
        float th = T * 0.5f * (1.0f - 0.55f * t) * (1.0f - 0.7f * tip) + 0.0004f;
        float sa = std::sin(a), ca = std::cos(a);
        float y = th * sa * (sa > 0.0f ? 0.45f : 1.0f) + cup * (w / (W * 0.5f)) * ca * ca;
        float x = L * t + 0.0025f * tip * tip;  // small pointed tip
        return vec3(x, y + bend * t * t, w * ca);
    });
    sheetUV(lf, 0, nu, nv, kSucc);
    lf.transform(xf);
    b.append(lf);
}

// Ovate basil leaf: length along +X, width along Z, cupped (edges curl down), V at the midrib.
void basilLeaf(MeshBuilder& b, float L, float droop, float twist, const mat4& xf) {
    MeshBuilder lf;
    const int nu = 6, nv = 8;
    lf.sheet(nu, nv, [&](float s, float t) {
        float tt = std::fmin(t * 1.05f, 1.0f);
        float wt = std::pow(std::sin(kPi * std::pow(tt, 0.85f)), 0.6f) * (1.0f - 0.2f * t);
        float w = 0.36f * L * wt;
        float z = (s - 0.5f) * 2.0f * w;
        float zz = (s - 0.5f) * 2.0f;
        float y = -0.26f * L * zz * zz * wt + 0.06f * L * std::fabs(zz) * wt;  // dome + midrib crease
        y -= droop * L * t * t;
        y += twist * z;
        return vec3(L * t, y, z);
    });
    // lu across, lv along the leaf
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            vec2 t = at(kBasil, float(i) / nu, float(j) / nv);
            Vertex& v = lf.vertices[uint32_t(j * (nu + 1) + i)];
            v.u = t.x;
            v.v = t.y;
        }
    lf.transform(xf);
    b.append(lf);
}

// Hardcover book lying flat, spine towards +Z. Footprint L (x) by Wd (z), thickness T.
void book(MeshBuilder& cloth, MeshBuilder& pages, int idx, float L, float Wd, float T, const mat4& xf) {
    MeshBuilder c, p;
    const float bt = 0.0024f, over = 0.003f, sp = 0.007f;
    const float z1 = Wd * 0.5f, z0 = -Wd * 0.5f;
    // boards (a hair short of the spine: the joint groove)
    roundedBoxUV(c, {-L / 2, 0.0f, z0}, {L / 2, bt, z1 - sp - 0.0008f}, 0.0011f, 2, kCloth[idx]);
    roundedBoxUV(c, {-L / 2, T - bt, z0}, {L / 2, T, z1 - sp - 0.0008f}, 0.0011f, 2, kCloth[idx]);
    // rounded spine
    roundedBoxUV(c, {-L / 2, 0.0f, z1 - sp - 0.0012f}, {L / 2, T, z1}, std::fmin(T * 0.48f, 0.009f), 4, kCloth[idx]);
    // page block, inset from the board edges
    roundedBoxUV(p, {-L / 2 + over, bt, z0 + over}, {L / 2 - over, T - bt, z1 - 0.004f}, 0.0012f, 2, kPages);
    c.transform(xf);
    p.transform(xf);
    cloth.append(c);
    pages.append(p);
}

}  // namespace

D3_MODEL(sill_decor, "Sill things: echeveria, basil, framed print, candle in glass, books, mug", 1.80f, 0.27f, 0.24f) {
    using namespace showcase;
    // ---- Materials ----
    int atlasT = m.texture(
        "sill_decor/atlas", [](float u, float v) { Tex t = atlasTex(u, v); return vec4(t.c.x, t.c.y, t.c.z, t.rough); },
        [](float u, float v) { return atlasTex(u, v).h; }, 0.25f);
    int earthT = m.texture(
        "sill_decor/earth", [](float u, float v) { Tex t = earthTex(u, v); return vec4(t.c.x, t.c.y, t.c.z, t.rough); },
        [](float u, float v) { return earthTex(u, v).h; }, 0.35f);
    auto texMat = [&](const char* name, int tex, vec3 tint, float transmission) {
        Material mt;
        mt.name = name;
        mt.albedo = tint;
        mt.albedoTexture = tex;
        mt.normalTexture = tex;
        mt.transmission = transmission;
        return m.material(mt);
    };
    auto plainMat = [&](const char* name, vec3 albedo, float rough, float transmission = 0.0f) {
        Material mt;
        mt.name = name;
        mt.albedo = albedo;
        mt.roughness = rough;
        mt.transmission = transmission;
        return m.material(mt);
    };
    uint32_t atlasM = texMat("sill_decor/atlas", atlasT, vec3(1.0f), 0.0f);
    uint32_t basilM = texMat("sill_decor/basil", atlasT, vec3(0.86f, 0.80f, 0.86f), 0.5f);
    uint32_t cupM = texMat("sill_decor/glaze-sage", atlasT, vec3(0.62f, 0.78f, 0.66f), 0.0f);
    uint32_t potM = texMat("sill_decor/glaze-cream", atlasT, vec3(0.98f, 0.92f, 0.80f), 0.0f);
    uint32_t earthM = texMat("sill_decor/earth", earthT, vec3(1.0f), 0.0f);
    uint32_t glassM = plainMat("sill_decor/glass", vec3(1.0f), 0.02f);
    uint32_t waxM = plainMat("sill_decor/wax", srgb(232, 224, 204), 0.5f, 0.3f);
    uint32_t wickM = plainMat("sill_decor/wick", srgb(30, 26, 22), 0.85f);
    uint32_t matboardM = plainMat("sill_decor/matboard", srgb(236, 234, 226), 0.9f);
    uint32_t pebbleM = plainMat("sill_decor/pebbles", srgb(200, 194, 182), 0.7f);

    MeshBuilder atlasB, basilB, cupB, potB, earthB, glassB, waxB, wickB, matB, pebB;

    // =========== 1. Echeveria in a terracotta pot on a saucer ===========
    {
        const vec3 c(-0.76f, 0.0f, 0.03f);
        lathe(earthB, c, {{0.0f, 0.0f}, {0.046f, 0.0f}, {0.049f, 0.0015f}, {0.0555f, 0.0125f}, {0.0590f, 0.0155f},
                          {0.0602f, 0.0148f}, {0.0560f, 0.0128f}, {0.0500f, 0.0062f}, {0.0460f, 0.0055f}, {0.0f, 0.0055f}},
              40, kTerra, 0.12f, true, false);
        const float y0 = 0.0055f;
        lathe(earthB, c + vec3(0, y0, 0),
              {{0.0f, 0.0f}, {0.0365f, 0.0f}, {0.0392f, 0.0028f}, {0.0470f, 0.0700f}, {0.0478f, 0.0712f}, {0.0532f, 0.0722f},
               {0.0556f, 0.0745f}, {0.0560f, 0.0905f}, {0.0550f, 0.0930f}, {0.0525f, 0.0940f}, {0.0502f, 0.0928f},
               {0.0494f, 0.0890f}, {0.0472f, 0.0800f}},
              40, kTerra, 0.12f, true, false);
        // soil, slightly domed, with gravel top dressing
        const float ys = y0 + 0.0795f;
        {
            uint32_t b0 = uint32_t(earthB.vertices.size());
            earthB.lathe(c + vec3(0, ys, 0), {{0.0474f, 0.0f}, {0.035f, 0.0025f}, {0.015f, 0.0040f}, {0.0f, 0.0042f}}, 32, false, false);
            for (uint32_t i = b0; i < earthB.vertices.size(); ++i) {
                vec2 t = at(kSoil, 0.5f + (earthB.vertices[i].px - c.x) * 8.0f, 0.5f + (earthB.vertices[i].pz - c.z) * 8.0f);
                earthB.vertices[i].u = t.x;
                earthB.vertices[i].v = t.y;
            }
        }
        for (int i = 0; i < 34; ++i) {
            float a = m.rng.range(0.0f, 2.0f * kPi), r = 0.044f * std::sqrt(m.rng.uniform());
            float rr = m.rng.range(0.0028f, 0.0050f);
            float yy = ys + 0.0042f * (1.0f - (r / 0.047f) * (r / 0.047f)) + rr * 0.25f;
            MeshBuilder pb;
            pb.sphere({0, 0, 0}, rr, 7, 4);
            pb.transform(translate(c + vec3(r * std::cos(a), yy, r * std::sin(a))) * rotateY(m.rng.range(0.0f, 3.0f)) *
                         scale(vec3(1.0f, m.rng.range(0.5f, 0.75f), m.rng.range(0.7f, 1.0f))));
            pebB.append(pb);
        }
        // rosette: golden-angle spiral, outer leaves long and flat, inner short and upright
        const int nLeaves = 28;
        for (int i = 0; i < nLeaves; ++i) {
            float f = float(i) / (nLeaves - 1);  // 0 outer .. 1 inner
            float az = float(i) * 137.508f * kDegToRad + 0.3f;
            float L = 0.041f - 0.022f * f + m.rng.range(-0.002f, 0.002f);
            float W = (0.027f - 0.011f * f) * m.rng.range(0.92f, 1.08f);
            float T = 0.0066f - 0.0016f * f;
            float elev = (12.0f + 58.0f * std::pow(f, 1.2f) + m.rng.range(-4.0f, 4.0f)) * kDegToRad;
            float r0 = 0.004f + 0.008f * (1.0f - f);
            mat4 xf = translate(c + vec3(r0 * std::cos(az), ys + 0.006f + 0.010f * f, r0 * std::sin(az))) *
                      rotateY(-az) * rotZ(elev / kDegToRad);
            succulentLeaf(atlasB, L, W, T, 0.0018f + 0.0015f * f, 0.004f * (1.0f - f), xf);
        }
    }

    // =========== 2. Basil in a cream speckled stoneware pot ===========
    {
        const vec3 c(-0.55f, 0.0f, -0.01f);
        // unglazed foot ring (buff clay), then the glazed body (outside, rim, inside)
        lathe(earthB, c, {{0.0f, 0.0015f}, {0.036f, 0.0015f}, {0.0385f, 0.0f}, {0.0405f, 0.0008f}, {0.0412f, 0.0055f}}, 40,
              kBuff, 0.10f, true, false);
        lathe(potB, c, {{0.0412f, 0.0055f}, {0.0418f, 0.0080f}, {0.0438f, 0.0400f}, {0.0452f, 0.0760f}, {0.0455f, 0.0832f},
                        {0.0447f, 0.0858f}, {0.0428f, 0.0866f}, {0.0410f, 0.0852f}, {0.0404f, 0.0800f}, {0.0392f, 0.0740f}},
              40, kGlaze, 0.10f, false, false);
        const float ys = 0.0740f;
        {
            uint32_t b0 = uint32_t(earthB.vertices.size());
            earthB.lathe(c + vec3(0, ys, 0), {{0.0394f, 0.0f}, {0.030f, 0.0030f}, {0.012f, 0.0048f}, {0.0f, 0.0050f}}, 32, false, false);
            for (uint32_t i = b0; i < earthB.vertices.size(); ++i) {
                vec2 t = at(kSoil, 0.5f + (earthB.vertices[i].px - c.x) * 8.0f + 0.2f, 0.5f + (earthB.vertices[i].pz - c.z) * 8.0f);
                earthB.vertices[i].u = t.x;
                earthB.vertices[i].v = t.y;
            }
        }
        // three stems with opposite, decussate leaf pairs; leaves shrink towards the tip
        const vec2 stemUV = at(kBasil, 0.5f, 0.02f);
        struct StemDef { float x, z, h, lean, az; int pairs; };
        const StemDef stems[4] = {{0.004f, 0.003f, 0.105f, 6.0f, 0.4f, 5}, {-0.013f, -0.006f, 0.090f, 14.0f, 2.6f, 4},
                                  {0.012f, -0.012f, 0.080f, 17.0f, 4.4f, 4}, {-0.004f, 0.015f, 0.068f, 20.0f, 1.3f, 3}};
        for (int si = 0; si < 4; ++si) {
            const StemDef& sd = stems[si];
            vec3 base = c + vec3(sd.x, ys + 0.004f, sd.z);
            vec3 dir = normalize(vec3(std::sin(sd.lean * kDegToRad) * std::cos(sd.az), std::cos(sd.lean * kDegToRad),
                                      std::sin(sd.lean * kDegToRad) * std::sin(sd.az)));
            std::vector<vec3> path;
            for (int k = 0; k <= 6; ++k) {
                float t = float(k) / 6.0f;
                path.push_back(base + dir * (sd.h * t) + vec3(0.003f * std::sin(t * 2.0f + si), 0, 0.002f * std::cos(t * 3.0f + si)));
            }
            uint32_t b0 = uint32_t(basilB.vertices.size());
            basilB.tube(path, 0.0019f - 0.0002f * si, 6, true);
            constUV(basilB, b0, stemUV);
            for (int pi = 0; pi <= sd.pairs; ++pi) {
                float t = (0.22f + 0.78f * std::pow(float(pi) / sd.pairs, 0.85f));
                vec3 node = base + dir * (sd.h * t);
                bool top = (pi == sd.pairs);
                float L = top ? 0.016f : (0.060f - 0.0085f * pi) * m.rng.range(0.9f, 1.08f);
                for (int side = 0; side < 2; ++side) {
                    float az = sd.az + (pi % 2 ? 1.5708f : 0.0f) + (side ? kPi : 0.0f) + m.rng.range(-0.25f, 0.25f);
                    float elev = top ? 60.0f : 8.0f + 9.0f * pi + m.rng.range(-6.0f, 6.0f);
                    // petiole
                    vec3 pd(std::cos(az) * std::cos(elev * kDegToRad), std::sin(elev * kDegToRad), std::sin(az) * std::cos(elev * kDegToRad));
                    float pl = top ? 0.002f : 0.009f;
                    vec3 pe = node + pd * pl;
                    if (!top) {
                        uint32_t p0 = uint32_t(basilB.vertices.size());
                        basilB.tube({node, pe}, 0.0009f, 4, false);
                        constUV(basilB, p0, stemUV);
                    }
                    mat4 xf = translate(pe) * rotateY(-az) * rotZ(elev * 0.6f);
                    basilLeaf(basilB, L, top ? 0.1f : 0.22f + m.rng.range(-0.05f, 0.08f), m.rng.range(-0.15f, 0.15f), xf);
                }
            }
        }
    }

    // =========== 3. Framed print leaning against the window frame ===========
    {
        const float W = 0.180f, H = 0.240f, D = 0.020f, mw = 0.017f;
        const float lean = 6.0f;
        MeshBuilder fr, mat, art, gl;
        // frame mouldings in local space: front at z = 0, back at z = -D, bottom at y = 0
        roundedBoxUV(fr, {-W / 2, 0.0f, -D}, {W / 2, mw, 0.0f}, 0.0022f, 2, kOak);
        roundedBoxUV(fr, {-W / 2, H - mw, -D}, {W / 2, H, 0.0f}, 0.0022f, 2, kOak);
        roundedBoxUV(fr, {-W / 2, mw + 0.0004f, -D}, {-W / 2 + mw, H - mw - 0.0004f, 0.0f}, 0.0022f, 2, kOak);
        roundedBoxUV(fr, {W / 2 - mw, mw + 0.0004f, -D}, {W / 2, H - mw - 0.0004f, 0.0f}, 0.0022f, 2, kOak);
        // moulding profile: a raised rounded lip along the inner (sight) edge and a small
        // step on the outer edge, so the frame is not four flat sticks
        const float lw = 0.0045f, lh = 0.0028f;
        roundedBoxUV(fr, {-W / 2 + mw - lw, mw - lw, -0.002f}, {W / 2 - mw + lw, mw, lh}, 0.0013f, 2, kOak);
        roundedBoxUV(fr, {-W / 2 + mw - lw, H - mw, -0.002f}, {W / 2 - mw + lw, H - mw + lw, lh}, 0.0013f, 2, kOak);
        roundedBoxUV(fr, {-W / 2 + mw - lw, mw, -0.002f}, {-W / 2 + mw, H - mw, lh}, 0.0013f, 2, kOak);
        roundedBoxUV(fr, {W / 2 - mw, mw, -0.002f}, {W / 2 - mw + lw, H - mw, lh}, 0.0013f, 2, kOak);
        // mat board with a bevelled window: four strips with sloped inner edges
        const float zm = -0.0045f, mt = 0.0016f, ow = 0.112f, oh = 0.158f, oy = H * 0.5f + 0.006f;
        float ix0 = -W / 2 + mw - 0.004f, ix1 = W / 2 - mw + 0.004f, iy0 = mw - 0.004f, iy1 = H - mw + 0.004f;
        float wx0 = -ow / 2, wx1 = ow / 2, wy0 = oy - oh / 2, wy1 = oy + oh / 2;
        // the window is cut with a 45 degree bevel: the strips stop bv short of the opening
        // at the front, the sloped bevel faces fill the rest (the white core shows)
        const float bv = 0.0016f;
        mat.roundedBox({ix0, iy0, zm - mt}, {ix1, wy0 - bv, zm}, 0.0004f, 1);
        mat.roundedBox({ix0, wy1 + bv, zm - mt}, {ix1, iy1, zm}, 0.0004f, 1);
        mat.roundedBox({ix0, wy0 - bv, zm - mt}, {wx0 - bv, wy1 + bv, zm}, 0.0004f, 1);
        mat.roundedBox({wx1 + bv, wy0 - bv, zm - mt}, {ix1, wy1 + bv, zm}, 0.0004f, 1);
        auto bevel = [&](vec3 p0, vec3 p1, vec3 out) {
            vec3 a = p1 - p0, b = out * bv + vec3(0, 0, mt);
            vec3 n = cross(a, b);
            if (n.z > 0) mat.quad(p0, a, b);
            else mat.quad(p0, b, a);
        };
        bevel({wx0, wy0, zm - mt}, {wx1, wy0, zm - mt}, {0, -1, 0});
        bevel({wx0, wy1, zm - mt}, {wx1, wy1, zm - mt}, {0, 1, 0});
        bevel({wx0, wy0, zm - mt}, {wx0, wy1, zm - mt}, {-1, 0, 0});
        bevel({wx1, wy0, zm - mt}, {wx1, wy1, zm - mt}, {1, 0, 0});
        // backing board
        mat.roundedBox({ix0, iy0, -D + 0.002f}, {ix1, iy1, -D + 0.0045f}, 0.0005f, 1);
        // the print behind the mat window
        uint32_t a0 = uint32_t(art.vertices.size());
        art.quad({wx0 - 0.004f, wy1 + 0.004f, zm - mt - 0.0004f}, {0, -(oh + 0.008f), 0}, {ow + 0.008f, 0, 0});
        for (uint32_t i = a0; i < art.vertices.size(); ++i) {
            float lu = (art.vertices[i].px - (wx0 - 0.004f)) / (ow + 0.008f);
            float lv = ((wy1 + 0.004f) - art.vertices[i].py) / (oh + 0.008f);
            vec2 t = at(kPrint, lu, lv);
            art.vertices[i].u = t.x;
            art.vertices[i].v = t.y;
        }
        // glass just behind the frame lip
        gl.quad({ix0 + 0.001f, iy0 + 0.001f, -0.0022f}, {ix1 - ix0 - 0.002f, 0, 0}, {0, iy1 - iy0 - 0.002f, 0});
        // lean back against the frame: rotate about the bottom front edge, then place
        // it rests on its back bottom edge, so lift it by D * sin(lean)
        mat4 xf = translate({-0.21f, D * std::sin(lean * kDegToRad), -0.074f}) * rotateY(0.035f) * rotX(-lean);
        fr.transform(xf);
        mat.transform(xf);
        art.transform(xf);
        gl.transform(xf);
        atlasB.append(fr);
        atlasB.append(art);
        matB.append(mat);
        glassB.append(gl);
    }

    // =========== 4. Candle in a heavy glass tumbler ===========
    {
        const vec3 c(0.10f, 0.0f, 0.035f);
        // glass: outside up, rounded rim, inside down to the thick base
        glassB.lathe(c, {{0.0f, 0.0f}, {0.0355f, 0.0f}, {0.0368f, 0.0012f}, {0.0372f, 0.0040f}, {0.0400f, 0.0880f},
                         {0.0398f, 0.0893f}, {0.0389f, 0.0898f}, {0.0380f, 0.0892f}, {0.0377f, 0.0880f},
                         {0.0352f, 0.0115f}, {0.0335f, 0.0098f}, {0.0f, 0.0092f}},
                     40, false, false);
        // wax with a shallow melt pool and a raised rim where it clings to the glass
        // (the glass inside radius is 35.2 mm at 11.5 mm and 37.7 mm at 88 mm)
        waxB.lathe(c, {{0.0f, 0.0102f}, {0.0331f, 0.0102f}, {0.0347f, 0.0118f}, {0.03645f, 0.0600f}, {0.0362f, 0.0617f},
                       {0.0346f, 0.0609f}, {0.0250f, 0.0593f}, {0.0100f, 0.0587f}, {0.0f, 0.0586f}},
                   40, false, false);
        // wick: cotton core, bent over, charred tip
        wickB.tube({c + vec3(0, 0.0580f, 0), c + vec3(0.0003f, 0.0640f, 0.0002f), c + vec3(0.0012f, 0.0685f, 0.0006f),
                    c + vec3(0.0030f, 0.0705f, 0.0012f)},
                   0.0007f, 6, true);
        wickB.sphere(c + vec3(0.0032f, 0.0706f, 0.0013f), 0.0011f, 6, 4);
    }

    // =========== 5. Stack of three books ===========
    {
        MeshBuilder cloth, pages;
        book(cloth, pages, 0, 0.240f, 0.165f, 0.028f, translate({0.45f, 0.0f, 0.015f}) * rotateY(0.04f) * rotX(0.25f));
        book(cloth, pages, 1, 0.215f, 0.150f, 0.022f, translate({0.441f, 0.0290f, 0.022f}) * rotateY(-0.09f) * rotZ(-0.35f));
        book(cloth, pages, 2, 0.190f, 0.128f, 0.019f, translate({0.462f, 0.0520f, 0.031f}) * rotateY(0.16f) * rotX(-0.45f));
        atlasB.append(cloth);
        atlasB.append(pages);
    }

    // =========== 6. Sage stoneware mug ===========
    {
        const vec3 c(0.76f, 0.0042f, 0.045f);  // stands on the cork coaster
        lathe(earthB, c, {{0.0f, 0.0016f}, {0.033f, 0.0016f}, {0.0345f, 0.0f}, {0.0365f, 0.0006f}, {0.0372f, 0.0050f}}, 40,
              kBuff, 0.10f, true, false);
        lathe(cupB, c, {{0.0372f, 0.0050f}, {0.0382f, 0.0090f}, {0.0405f, 0.0300f}, {0.0412f, 0.0600f}, {0.0404f, 0.0860f},
                        {0.0400f, 0.0893f}, {0.0389f, 0.0903f}, {0.0376f, 0.0895f}, {0.0372f, 0.0860f}, {0.0378f, 0.0600f},
                        {0.0370f, 0.0300f}, {0.0345f, 0.0100f}, {0.0300f, 0.0072f}, {0.0f, 0.0068f}},
              40, kGlaze, 0.10f, false, false);
        // handle: a D-shaped loop on the +X side, pulled from the body
        std::vector<vec3> hp;
        for (int i = 0; i <= 16; ++i) {
            float t = float(i) / 16.0f;
            float a = -1.35f + 2.7f * t;
            float rx = 0.026f, ry = 0.029f;
            hp.push_back(c + vec3(0.0365f + rx * std::cos(a) * (0.85f + 0.15f * std::cos(a)), 0.050f + ry * std::sin(a), 0.0f));
        }
        uint32_t h0 = uint32_t(cupB.vertices.size());
        MeshBuilder hb;
        hb.tube(hp, 0.0050f, 10, true);
        hb.transform(translate(c) * scale(vec3(1.0f, 1.0f, 0.8f)) * translate(-c));  // oval section
        cupB.append(hb);
        constUV(cupB, h0, at(kGlaze, 0.3f, 0.5f));
        // turn the handle a little towards the room
        cupB.transform(translate(c) * rotateY(-0.5f) * translate(-c));
    }

    // ---- Emit, merged per material ----
    auto emitB = [&](MeshBuilder& b, uint32_t mat, bool twoSided = false, DrawKind kind = DrawKind::Opaque, bool shadow = true) {
        m.b.append(b);
        m.emit(mat, twoSided, shadow, kind);
    };

    // =========== 7. Small things of daily life ===========
    uint32_t corkM = plainMat("sill_decor/cork", srgb(168, 128, 88), 0.85f);
    uint32_t steelM = [&] {
        Material mt;
        mt.name = "sill_decor/steel";
        mt.albedo = vec3(0.62f, 0.60f, 0.57f);
        mt.metallic = 1.0f;
        mt.roughness = 0.32f;
        return m.material(mt);
    }();
    uint32_t brassM = [&] {
        Material mt;
        mt.name = "sill_decor/coin-brass";
        mt.albedo = vec3(0.86f, 0.70f, 0.42f);
        mt.metallic = 1.0f;
        mt.roughness = 0.45f;
        return m.material(mt);
    }();
    uint32_t kraftM = plainMat("sill_decor/kraft", srgb(176, 140, 98), 0.8f);
    uint32_t fabricM = plainMat("sill_decor/fabric", srgb(120, 40, 48), 0.75f, 0.1f);
    MeshBuilder corkB, steelB, brassB, kraftB, fabB;
    {
        // cork coaster under the mug (4 mm, bevelled edge, a little off-centre)
        corkB.lathe({0.765f, 0.0f, 0.048f}, {{0.0f, 0.0f}, {0.0480f, 0.0f}, {0.0498f, 0.0012f}, {0.0498f, 0.0030f},
                                             {0.0484f, 0.0042f}, {0.0f, 0.0042f}}, 40, false, false);
        // teaspoon put down next to the coaster: oval bowl + tapering handle
        {
            MeshBuilder sp;
            // dished bowl: thin shell with a real hollow, oval in plan
            sp.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0060f, 0.0004f}, {0.0110f, 0.0022f}, {0.0135f, 0.0046f}, {0.0128f, 0.0052f},
                                 {0.0104f, 0.0034f}, {0.0055f, 0.0019f}, {0.0f, 0.0015f}}, 24, false, false);
            sp.transform(scale(vec3(1.45f, 1.0f, 1.0f)));
            MeshBuilder hd;
            std::vector<vec3> hp;
            for (int i = 0; i <= 10; ++i) {
                float t = float(i) / 10.0f;
                hp.push_back({0.018f + 0.105f * t, 0.0042f + 0.0050f * std::sin(t * 2.2f) * (1.0f - t) + 0.0016f * t, 0.0f});
            }
            hd.tube(hp, 0.0034f, 8, true);
            hd.transform(translate({0.0f, 0.0040f, 0.0f}) * scale(vec3(1.0f, 0.38f, 1.0f)) * translate({0.0f, -0.0040f, 0.0f}));
            sp.append(hd);
            MeshBuilder tip;
            tip.sphere({0.125f, 0.0026f, 0.0f}, 0.0042f, 8, 4);
            tip.transform(translate({0.125f, 0.0026f, 0.0f}) * scale(vec3(1.4f, 0.55f, 1.0f)) * translate({-0.125f, -0.0026f, 0.0f}));
            sp.append(tip);
            sp.transform(translate({0.705f, 0.0f, 0.118f}) * rotateY(2.75f));
            steelB.append(sp);
        }
        // two coins left in front of the books, one half over the other
        auto coin = [&](vec3 p, float r, float tilt, float rotY) {
            MeshBuilder cb;
            cb.lathe({0, 0, 0}, {{0.0f, 0.0f}, {r - 0.0006f, 0.0f}, {r, 0.0005f}, {r, 0.0013f}, {r - 0.0006f, 0.0018f},
                                 {r - 0.0012f, 0.0018f}, {r - 0.0013f, 0.0014f}, {0.0f, 0.0014f}}, 28, false, false);
            cb.transform(translate(p) * rotateY(rotY) * rotX(tilt));
            brassB.append(cb);
        };
        coin({0.585f, 0.0f, 0.085f}, 0.0118f, 0.0f, 0.3f);
        coin({0.600f, 0.0011f, 0.092f}, 0.0101f, -5.5f, 1.1f);
        // hair tie dropped by the books: soft fabric ring, slightly oval and twisted
        {
            std::vector<vec3> ring;
            for (int i = 0; i <= 28; ++i) {
                float a = float(i) / 28.0f * 2.0f * kPi;
                float rr = 0.0135f * (1.0f + 0.08f * std::sin(a * 2.0f + 0.4f));
                ring.push_back({0.31f + rr * std::cos(a), 0.0021f + 0.0009f * std::sin(a * 3.0f) * 0.5f + 0.0004f,
                                0.085f + rr * 0.85f * std::sin(a)});
            }
            fabB.tube(ring, 0.0021f, 7, false);
        }
        // bookmark ribbon hanging out of the top book's head down onto the sill
        fabB.tube({{0.378f, 0.0615f, 0.040f}, {0.366f, 0.0610f, 0.041f}, {0.359f, 0.052f, 0.043f}, {0.355f, 0.032f, 0.047f},
                   {0.352f, 0.012f, 0.052f}, {0.349f, 0.0016f, 0.060f}, {0.340f, 0.0012f, 0.071f}, {0.333f, 0.0012f, 0.074f}},
                  0.0011f, 5, true);
        // matchbox beside the candle (plain kraft, dark striker strip) and a spent match
        kraftB.roundedBox({0.150f, 0.0f, 0.054f}, {0.203f, 0.0145f, 0.090f}, 0.0012f, 2);
        kraftB.roundedBox({0.156f, 0.0145f, 0.056f}, {0.197f, 0.0152f, 0.088f}, 0.0004f, 1);  // drawer lip line
        wickB.roundedBox({0.2026f, 0.0035f, 0.058f}, {0.2034f, 0.0110f, 0.086f}, 0.0003f, 1);  // striker on the end
        kraftB.tube({{0.160f, 0.0012f, 0.104f}, {0.199f, 0.0012f, 0.116f}}, 0.0011f, 5, true);  // match stick
        wickB.sphere({0.157f, 0.0014f, 0.103f}, 0.0019f, 8, 5);                                // charred head
        // folded paper note leaning on the frame foot (a little tent of two leaves)
        {
            MeshBuilder n;
            n.roundedBox({-0.040f, 0.0f, -0.0003f}, {0.040f, 0.052f, 0.0003f}, 0.0002f, 1);
            n.transform(rotX(-14.0f));
            MeshBuilder n2;
            n2.roundedBox({-0.040f, 0.0f, -0.0003f}, {0.040f, 0.052f, 0.0003f}, 0.0002f, 1);
            n2.transform(rotX(16.0f));
            n.append(n2);
            n.transform(translate({-0.065f, 0.0f, 0.045f}) * rotateY(-0.25f));
            matB.append(n);
        }
        // a fallen basil leaf on the sill in front of the pot
        basilLeaf(basilB, 0.040f, 0.05f, 0.1f, translate({-0.53f, 0.0016f, 0.075f}) * rotateY(0.9f) * rotZ(-4.0f));
        // crumbs of soil spilt when watering
        const vec2 soilUV = at(kSoil, 0.55f, 0.45f);
        for (int i = 0; i < 9; ++i) {
            float rr = m.rng.range(0.0009f, 0.0022f);
            uint32_t s0 = uint32_t(earthB.vertices.size());
            earthB.sphere({-0.55f + m.rng.range(-0.035f, 0.045f), rr * 0.5f, 0.052f + m.rng.range(0.0f, 0.03f)}, rr, 6, 4);
            constUV(earthB, s0, soilUV);
        }
        // sawtooth hanger and two felt pads on the back of the frame
        {
            const float lean = 6.0f, D = 0.020f, H = 0.240f;
            MeshBuilder h;
            h.roundedBox({-0.016f, H - 0.034f, -D - 0.0008f}, {0.016f, H - 0.026f, -D + 0.0002f}, 0.0005f, 1);
            h.transform(translate({-0.21f, D * std::sin(lean * kDegToRad), -0.074f}) * rotateY(0.035f) * rotX(-lean));
            steelB.append(h);
        }
        // wax drips / soot ring on the candle glass rim
        wickB.tube({{0.0632f, 0.0882f, 0.034f}, {0.0640f, 0.0886f, 0.040f}, {0.0650f, 0.0889f, 0.046f}}, 0.0004f, 4, true);
    }
    emitB(corkB, corkM);
    emitB(steelB, steelM);
    emitB(brassB, brassM);
    emitB(kraftB, kraftM);
    emitB(fabB, fabricM);
    emitB(atlasB, atlasM);
    emitB(basilB, basilM, true);
    emitB(cupB, cupM);
    emitB(potB, potM);
    emitB(earthB, earthM);
    emitB(waxB, waxM);
    emitB(wickB, wickM);
    emitB(matB, matboardM);
    emitB(pebB, pebbleM);
    emitB(glassB, glassM, false, DrawKind::Glass, false);
}
