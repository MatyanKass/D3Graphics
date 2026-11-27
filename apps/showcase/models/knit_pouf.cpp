// Chunky hand-knitted pouf, ~0.50 m across and 0.38 m high, slightly squashed from use.
// Stockinette knit in a thick dusty-sage wool-blend yarn: 40 columns of "V" stitches run
// up the side and converge in a rosette at the top, where the knitting is gathered into a
// small knot. The stitch relief is real geometry (column ridges, scalloped silhouette)
// plus a normal map with the individual stitch legs and fibre streaks.
// Frame: origin at the floor centre, +Y up.
#include "model.h"

namespace {
using namespace showcase;

constexpr int kCols = 40;        // stitch columns around
constexpr int kTile = 8;         // texture tile = 8 x 8 stitches
constexpr float kRowAspect = 0.80f;  // stitch height / width

float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
uint32_t hashi(int a, int b, uint32_t s) {
    uint32_t h = uint32_t(a) * 374761393u + uint32_t(b) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float hash01(int a, int b, uint32_t s) { return float(hashi(a, b, s) & 0xffffffu) / 16777216.0f; }
int wrapi(int a, int n) { return ((a % n) + n) % n; }

// One stitch leg: a slanted, rounded lobe. Returns height 0..1 and the coordinate
// across the leg (-1..1) for fibre streaks. (x, y) in stitch units (y scaled to metres).
struct Leg { float h, across, along; };
Leg legAt(float x, float y, float cx, float cy, float dirX) {
    // physical units: column width 1, row height kRowAspect
    float px = x - cx, py = (y - cy) * kRowAspect;
    float ax = dirX * 0.36f, ay = 0.93f;  // leg axis (bottom centre -> top outer)
    float l = std::sqrt(ax * ax + ay * ay);
    ax /= l; ay /= l;
    float a = px * ax + py * ay;       // along
    float b = -px * ay + py * ax;      // across
    // a loop of round yarn: circular cross-section, tapering where it dives under
    float ra = 0.54f, rb = 0.215f;
    float an = a / ra, bn = b / rb;
    float d = std::pow(std::fabs(an), 2.6f) + bn * bn;  // blunt, loop-like ends
    Leg o;
    // rounded yarn lobe, a little fuller across than along
    o.h = d < 1.0f ? std::pow(1.0f - d, 0.45f) * (1.0f - 0.15f * an * an) : 0.0f;
    o.across = b / rb;
    o.along = a / ra;
    return o;
}

// Knit relief in stitch space (U across columns, V along rows). Periodic in kTile.
struct Knit { float h, across, along; int col, row; };
Knit knit(float U, float V) {
    Knit best{0.0f, 0.0f, 0.0f, 0, 0};
    int c0 = int(std::floor(U)), r0 = int(std::floor(V));
    for (int dr = -1; dr <= 1; ++dr)
        for (int dc = -1; dc <= 1; ++dc) {
            int c = c0 + dc, r = r0 + dr;
            int hc = wrapi(c, kTile), hr = wrapi(r, kTile);
            float jx = 0.08f * (hash01(hc, hr, 3) - 0.5f), jy = 0.08f * (hash01(hc, hr, 4) - 0.5f);
            float sz = 0.93f + 0.12f * hash01(hc, hr, 5);
            for (int side = 0; side < 2; ++side) {
                float dir = side ? 1.0f : -1.0f;
                float cx = float(c) + 0.5f + dir * 0.215f + jx;
                float cy = float(r) + 0.62f + jy;
                Leg g = legAt(U, V, cx, cy, dir);
                // legs of the row above lie over the top of this row's legs
                float hh = g.h * sz * (1.0f + 0.04f * float(r - r0));
                if (hh > best.h) best = {hh, g.across, g.along, c, r};
            }
        }
    return best;
}
// Low-pass relief for the mesh (~4 vertices per stitch): one rounded ridge per stitch
// column with a gentle swell at each row of legs; the legs themselves are in the normal map.
float knitLow(float U, float V) {
    float fu = U - std::floor(U);
    float col = std::sin(kPi * fu);
    col *= col;
    col = std::pow(col, 0.6f);
    float rowb = 0.5f - 0.5f * std::cos(2.0f * kPi * (V - 0.62f + 0.5f));
    float analytic = 0.15f + 0.75f * col * (0.8f + 0.2f * rowb);
    // plus the real legs, heavily blurred (keeps the silhouette lumpy without facets)
    float s = 0;
    const float o = 0.24f;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) s += knit(U + float(i) * o, V + float(j) * o).h * ((i == 0 ? 2.0f : 1.0f) * (j == 0 ? 2.0f : 1.0f));
    s /= 16.0f;
    return 0.5f * analytic + 0.5f * s;
}

vec4 knitAlbedo(float u, float v) {
    float U = u * kTile, V = v * kTile;
    Knit k = knit(U, V);
    vec3 base = srgb(150, 160, 136);  // dusty sage
    int hc = wrapi(k.col, kTile), hr = wrapi(k.row, kTile);
    float tint = hash01(hc, hr, 9) - 0.5f;
    vec3 c = base * vec3(1.0f + 0.05f * tint, 1.0f + 0.04f * tint, 1.0f + 0.03f * tint);
    // fibre streaks along the leg (plied roving), domain-warped noise
    // plied, slightly twisted yarn: fine streaks running diagonally along the leg
    float st = fbm2(k.across * 8.0f + k.along * 3.0f + 17.0f * float(hc), k.along * 2.0f + 9.0f * float(hr), 21, 3);
    c = c * (0.94f + 0.12f * st);
    // crevices between legs are in shadow (cavity), tops catch a little more light
    float cav = sstep(0.0f, 0.55f, k.h);
    c = c * (0.42f + 0.58f * cav);
    // a few lighter fuzz specks
    float fz = noise2(U * 22.0f, V * 22.0f, 23, kTile * 22);
    c = c * (1.0f + 0.10f * sstep(0.78f, 0.95f, fz));
    float rough = 0.88f + 0.08f * (1.0f - cav);
    return vec4(c.x, c.y, c.z, rough);
}
float knitHeight(float u, float v) {
    float U = u * kTile, V = v * kTile;
    Knit k = knit(U, V);
    float st = fbm2(k.across * 8.0f + k.along * 3.0f, k.along * 2.0f + 5.0f, 21, 3);
    // the mesh already carries part of the relief: keep the leg detail strong
    return 0.75f * k.h + 0.05f * st * sstep(0.05f, 0.3f, k.h);
}

// Smooth meridian profile of the stuffed pouf (r, y) by Catmull-Rom through control points.
vec2 crom(const vec2& a, const vec2& b, const vec2& c, const vec2& d, float t) {
    float t2 = t * t, t3 = t2 * t;
    auto f = [&](float p0, float p1, float p2, float p3) {
        return 0.5f * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3);
    };
    return {f(a.x, b.x, c.x, d.x), f(a.y, b.y, c.y, d.y)};
}

struct Prof {
    std::vector<float> V, r, y, nr, ny;  // per sample: row coordinate, position, normal
};
Prof buildProfile() {
    const std::vector<vec2> cp = {{0.200f, -0.008f}, {0.204f, 0.0012f}, {0.231f, 0.011f}, {0.247f, 0.038f}, {0.255f, 0.085f},
                                  {0.257f, 0.155f},  {0.253f, 0.225f},  {0.240f, 0.287f}, {0.214f, 0.333f}, {0.172f, 0.361f},
                                  {0.118f, 0.373f},  {0.062f, 0.371f},  {0.022f, 0.367f}, {0.000f, 0.368f}};
    std::vector<vec2> pts;
    for (size_t i = 1; i + 2 < cp.size(); ++i)
        for (int k = 0; k < 64; ++k) pts.push_back(crom(cp[i - 1], cp[i], cp[i + 1], cp[i + 2], float(k) / 64.0f));
    pts.push_back(cp[cp.size() - 2]);
    Prof p;
    float V = 0.0f;
    for (size_t i = 0; i < pts.size(); ++i) {
        if (i > 0) {
            float dl = length(vec3(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y, 0));
            float rm = std::fmax(0.5f * (pts[i].x + pts[i - 1].x), 0.03f);
            V += dl / (kRowAspect * 2.0f * kPi * rm / float(kCols));
        }
        vec2 a = pts[i > 0 ? i - 1 : i], b = pts[i + 1 < pts.size() ? i + 1 : i];
        float tx = b.x - a.x, ty = b.y - a.y, tl = std::sqrt(tx * tx + ty * ty);
        p.V.push_back(V);
        p.r.push_back(pts[i].x);
        p.y.push_back(pts[i].y);
        p.nr.push_back(ty / tl);
        p.ny.push_back(-tx / tl);
    }
    return p;
}
void sampleProfile(const Prof& p, float V, float& r, float& y, float& nr, float& ny) {
    size_t n = p.V.size();
    if (V <= p.V[0]) { r = p.r[0]; y = p.y[0]; nr = p.nr[0]; ny = p.ny[0]; return; }
    size_t lo = 0, hi = n - 1;
    while (hi - lo > 1) {
        size_t mid = (lo + hi) / 2;
        if (p.V[mid] <= V) lo = mid; else hi = mid;
    }
    float t = clampf((V - p.V[lo]) / std::fmax(p.V[hi] - p.V[lo], 1e-6f), 0.0f, 1.0f);
    r = lerpf(p.r[lo], p.r[hi], t);
    y = lerpf(p.y[lo], p.y[hi], t);
    nr = lerpf(p.nr[lo], p.nr[hi], t);
    ny = lerpf(p.ny[lo], p.ny[hi], t);
    float l = std::sqrt(nr * nr + ny * ny);
    nr /= l; ny /= l;
}

}  // namespace

D3_MODEL(knit_pouf, "Chunky hand-knitted pouf", 0.52f, 0.38f, 0.52f) {
    using namespace showcase;
    Material mat;
    mat.name = "knit_pouf/yarn";
    mat.albedo = vec3(1.0f);
    mat.albedoTexture = m.texture("knit_pouf/knit", knitAlbedo, knitHeight, 1.4f);
    mat.normalTexture = mat.albedoTexture;
    mat.uvScaleU = 1.0f / float(kTile);
    mat.uvScaleV = 1.0f / float(kTile);
    mat.roughness = 0.9f;
    uint32_t yarn = m.material(mat);

    Prof prof = buildProfile();
    // stop the knit just before the centre; a gathered knot closes it
    float rEnd = 0.030f;
    float Vend = prof.V.back();
    for (size_t i = 0; i < prof.V.size(); ++i)
        if (prof.r[i] < rEnd && prof.y[i] > 0.2f) { Vend = prof.V[i]; break; }
    const float V0 = 0.0f;
    // whole number of rows for the texture is not needed; the mesh follows V
    const int perStitchU = 4;
    const float perRow = 3.6f;
    const int nu = kCols * perStitchU;
    const int nv = int(std::ceil((Vend - V0) * perRow));
    const float phase = m.rng.range(0.0f, 6.2831853f);
    const float sitX = m.rng.range(-0.04f, 0.04f), sitZ = m.rng.range(-0.04f, 0.04f);

    auto surf = [&](float s, float t) {
        float theta = -s * 2.0f * kPi;  // clockwise seen from above: outward normals
        float V = V0 + (Vend - V0) * t;
        float r, y, nr, ny;
        sampleProfile(prof, V, r, y, nr, ny);
        float ct = std::cos(theta), st = std::sin(theta);
        // squashed and lived-in: slightly oval, a soft dent where it is sat on, a lean
        float oval = 1.0f + 0.022f * std::cos(2.0f * theta + phase) + 0.010f * std::cos(3.0f * theta + 1.7f * phase);
        float bulge = sstep(0.02f, 0.12f, y) * (1.0f - sstep(0.30f, 0.37f, y));
        r *= 1.0f + (oval - 1.0f) * (0.4f + 0.6f * bulge);
        float x = r * ct, z = r * st;
        float dsx = x - sitX, dsz = z - sitZ;
        float dent = 0.016f * std::exp(-(dsx * dsx + dsz * dsz) / (0.13f * 0.13f)) * sstep(0.30f, 0.36f, y);
        y -= dent;
        // stitch relief along the surface normal; scaled with the stitch size near the top
        float U = s * float(kCols);
        float sc = clampf(r / 0.20f, 0.25f, 1.0f);
        float h = knitLow(U, V);
        float d = (h - 0.45f) * 0.013f * sc * sstep(0.0f, 0.03f, y);
        // the bottom edge rests on the floor: no relief below the floor
        float fy = std::fmax(y + ny * d, 0.0003f);
        return vec3(x + nr * ct * d, fy, z + nr * st * d);
    };
    m.b.sheet(nu, nv, surf);
    // stitch-space UVs (columns, rows) for the knit texture
    {
        size_t w = size_t(nu + 1);
        for (size_t j = 0; j <= size_t(nv); ++j)
            for (size_t i = 0; i < w; ++i) {
                auto& vtx = m.b.vertices[j * w + i];
                vtx.u = float(i) / float(nu) * float(kCols);
                vtx.v = V0 + (Vend - V0) * float(j) / float(nv);
            }
    }
    // gathered knot at the top centre: a small lumpy cushion of yarn
    {
        float r, y, nr, ny;
        sampleProfile(prof, Vend, r, y, nr, ny);
        MeshBuilder kb;
        std::vector<vec2> pr = {{0.0f, 0.0f}, {0.034f, 0.0f}, {0.036f, 0.006f}, {0.030f, 0.013f}, {0.018f, 0.018f}, {0.0f, 0.019f}};
        kb.lathe({0, 0, 0}, pr, 20, false, true);
        float dsx = -sitX, dsz = -sitZ;
        float dent = 0.016f * std::exp(-(dsx * dsx + dsz * dsz) / (0.13f * 0.13f));
        for (auto& vtx : kb.vertices) {
            float a = std::atan2(vtx.pz, vtx.px);
            float lump = 1.0f + 0.12f * std::sin(5.0f * a + 1.3f) * sstep(0.004f, 0.012f, vtx.py);
            vtx.px *= lump;
            vtx.pz *= lump;
            vtx.u = (a / (2.0f * kPi) + 0.5f) * 6.0f;
            vtx.v = vtx.py * 60.0f + 3.3f;
        }
        kb.transform(translate({0.0f, y - dent - 0.006f, 0.0f}));
        m.b.append(kb);
    }
    // closed bottom (hidden, keeps the silhouette solid from low angles)
    m.b.lathe({0, 0.0008f, 0}, {{0.0f, 0.0f}, {0.21f, 0.0f}}, 40, false, false);
    m.emit(yarn);
}
