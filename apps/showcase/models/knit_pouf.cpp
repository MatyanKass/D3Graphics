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
constexpr int kTile = 20;        // texture tile = 20 columns (half way round) x 10 rows
constexpr int kTileV = 10;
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
    o.h = d < 1.0f ? std::pow(1.0f - d, 0.45f) * sstep(0.0f, 0.18f, 1.0f - d) * (1.0f - 0.15f * an * an) : 0.0f;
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
            int hc = wrapi(c, kTile), hr = wrapi(r, kTileV);
            // hand-knit tension: each stitch a little tighter/looser, leaning one way
            float jx = 0.14f * (hash01(hc, hr, 3) - 0.5f), jy = 0.08f * (hash01(hc, hr, 4) - 0.5f);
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
    float U = u * kTile, V = v * kTileV;
    Knit k = knit(U, V);
    vec3 base = srgb(152, 160, 130);  // dusty sage (wool albedo ~0.3)
    int hc = wrapi(k.col, kTile), hr = wrapi(k.row, kTileV);
    // per stitch: yarn dye lots drift, some legs a touch greyer/yellower
    float tint = hash01(hc, hr, 9) - 0.5f, tint2 = hash01(hc, hr, 10) - 0.5f;
    vec3 c = base * vec3(1.0f + 0.07f * tint, 1.0f + 0.05f * tint + 0.03f * tint2, 1.0f + 0.03f * tint - 0.05f * tint2);
    // slow colour banding of a hand-dyed skein (several rows long, non-integer slope)
    float band = noise2(U * 0.3f, V * 0.6f, 24, 6) - 0.5f;
    c = c * vec3(1.0f + 0.08f * band, 1.0f + 0.07f * band, 1.0f + 0.03f * band);
    // plied, slightly twisted yarn: diagonal ply grooves along the leg (>= 3 texels apart)
    float ply = k.across * 1.3f + k.along * 1.4f + 3.7f * float(hc);
    float pf = ply - std::floor(ply);
    float groove = sstep(0.55f, 1.0f, std::fabs(2.0f * pf - 1.0f));
    float st = fbm2(k.across * 4.0f + k.along * 2.0f + 17.0f * float(hc), k.along * 1.5f + 9.0f * float(hr), 21, 3);
    c = c * (0.94f + 0.10f * st * sstep(0.15f, 0.5f, k.h) + 0.05f * (1.0f - sstep(0.15f, 0.5f, k.h))) * (1.0f - 0.09f * groove * sstep(0.25f, 0.6f, k.h));
    // crevices in shadow, but a fuzz halo of light fibres bridges them (no black voids)
    float cav = sstep(0.0f, 0.75f, k.h);
    float halo = noise2(U * 6.0f, V * 12.0f, 25, kTile * 6);
    c = c * (0.62f + 0.38f * cav + 0.10f * halo * (1.0f - cav));
    // pills: small felted balls of fibre, lighter and greyer, mostly on the belly rows
    float pn = noise2(U * 3.0f, V * 6.0f, 26, kTile * 3);
    float pill = sstep(0.80f, 0.88f, pn) * sstep(0.2f, 0.5f, k.h);
    vec3 grey = vec3((c.x + c.y + c.z) / 3.0f) * vec3(1.14f, 1.17f, 1.06f);
    c = c * (1.0f - 0.6f * pill) + grey * (0.6f * pill);
    // dust/grime in the deepest crevices
    c = c * (1.0f - 0.08f * (1.0f - cav) * halo);
    float rough = 0.86f + 0.08f * (1.0f - cav) + 0.05f * pill + 0.02f * (st - 0.5f);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.0f, 1.0f));
}
float knitHeight(float u, float v) {
    float U = u * kTile, V = v * kTileV;
    Knit k = knit(U, V);
    float st = fbm2(k.across * 4.0f + k.along * 2.0f, k.along * 1.5f + 5.0f, 21, 3);
    float ply = k.across * 1.3f + k.along * 1.4f + 3.7f * float(wrapi(k.col, kTile));
    float pf = ply - std::floor(ply);
    float pn = noise2(U * 3.0f, V * 6.0f, 26, kTile * 3);
    float pill = sstep(0.80f, 0.88f, pn) * sstep(0.2f, 0.5f, k.h);
    st += 0.35f * sstep(0.35f, 0.75f, k.h) * (0.5f - sstep(0.55f, 1.0f, std::fabs(2.0f * pf - 1.0f))) + 0.5f * pill;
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
    const std::vector<vec2> cp = {{0.200f, -0.008f}, {0.212f, 0.0010f}, {0.237f, 0.010f}, {0.252f, 0.034f}, {0.257f, 0.075f},
                                  {0.256f, 0.140f},  {0.249f, 0.210f},  {0.239f, 0.272f}, {0.212f, 0.322f}, {0.170f, 0.352f},
                                  {0.116f, 0.366f},  {0.060f, 0.363f},  {0.022f, 0.358f}, {0.000f, 0.359f}};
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
    mat.uvScaleV = 1.0f / float(kTileV);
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
        float V = V0 + (Vend - V0) * t;
        // hand knitting: the columns drift and twist a little instead of running dead straight
        float drift = 0.020f * (noise2(s * 6.0f, V * 0.18f, 811, 6) - 0.5f) + 0.0012f * V;
        float theta = -(s + drift) * 2.0f * kPi;  // clockwise seen from above: outward normals
        float r, y, nr, ny;
        sampleProfile(prof, V, r, y, nr, ny);
        float ct = std::cos(theta), st = std::sin(theta);
        // squashed and lived-in: slightly oval, a soft dent where it is sat on, a lean
        float oval = 1.0f + 0.022f * std::cos(2.0f * theta + phase) + 0.010f * std::cos(3.0f * theta + 1.7f * phase);
        float bulge = sstep(0.02f, 0.12f, y) * (1.0f - sstep(0.30f, 0.37f, y));
        // uneven stuffing: soft lumps and hollows on the side
        float lumpy = 0.030f * (fbm2(s * 5.0f + 3.0f, y * 7.0f, 812, 2, 5) - 0.5f);
        oval += lumpy;
        r *= 1.0f + (oval - 1.0f) * (0.4f + 0.6f * bulge);
        // the weight settles to one side: the belly sags lower and outwards there
        float side = 0.5f + 0.5f * std::cos(theta - 1.3f * phase);
        r *= 1.0f + 0.018f * side * sstep(0.01f, 0.08f, y) * (1.0f - sstep(0.16f, 0.30f, y));
        // weight on the floor: the bottom rows bulge out and roll under in a soft fold
        float squash = 1.0f - sstep(0.0f, 0.045f, y);
        r += 0.010f * squash * (0.8f + 0.4f * noise2(s * 9.0f, 1.0f, 815, 9));
        float x = r * ct, z = r * st;
        float dsx = x - sitX, dsz = z - sitZ;
        float dent = 0.026f * std::exp(-(dsx * dsx + dsz * dsz) / (0.14f * 0.14f)) * sstep(0.28f, 0.35f, y);
        // a slight lean of the top (stuffing settled)
        x += 0.008f * sstep(0.05f, 0.36f, y) * std::cos(phase);
        z += 0.008f * sstep(0.05f, 0.36f, y) * std::sin(phase);
        y -= dent;
        // stitch relief along the surface normal; scaled with the stitch size near the top
        float U = s * float(kCols);
        float sc = clampf(r / 0.20f, 0.25f, 1.0f);
        float h = knitLow(U, V);
        float d = (h - 0.45f) * 0.018f * sc * sstep(0.0f, 0.03f, y);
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
        float dent = 0.026f * std::exp(-(dsx * dsx + dsz * dsz) / (0.14f * 0.14f));
        for (auto& vtx : kb.vertices) {
            float a = std::atan2(vtx.pz, vtx.px);
            float lump = 1.0f + 0.12f * std::sin(5.0f * a + 1.3f) * sstep(0.004f, 0.012f, vtx.py);
            vtx.px *= lump;
            vtx.pz *= lump;
            vtx.u = (a / (2.0f * kPi) + 0.5f) * 6.0f;
            vtx.v = vtx.py * 60.0f + 3.3f;
        }
        kb.transform(translate({0.008f * std::cos(phase), y - dent - 0.006f, 0.008f * std::sin(phase)}));
        m.b.append(kb);
    }
    // closed bottom (hidden, keeps the silhouette solid from low angles)
    m.b.lathe({0, 0.0008f, 0}, {{0.0f, 0.0f}, {0.21f, 0.0f}}, 40, false, false);
    m.emit(yarn);

    float topY, topR, tnr, tny;
    sampleProfile(prof, Vend, topR, topY, tnr, tny);
    float kxc = 0.008f * std::cos(phase), kzc = 0.008f * std::sin(phase);
    float dsx0 = -sitX, dsz0 = -sitZ;
    float topDent = 0.026f * std::exp(-(dsx0 * dsx0 + dsz0 * dsz0) / (0.14f * 0.14f));
    float knotTop = topY - topDent + 0.012f;
    // Yarn bits (same yarn material, uv along the strand): untidy rosette coils, the cast-off
    // tail, a snagged loop, stray fuzz and pills.
    auto yarnTube = [&](const std::vector<vec3>& w, float r, int seg) {
        MeshBuilder tb;
        tb.tube(w, r, seg, true);
        for (auto& v : tb.vertices) { v.u *= 2.0f; v.v = v.v * 18.0f + 2.5f; }
        m.b.append(tb);
    };
    {
        // the gathering strand wraps the knot unevenly: two lumpy coils, one slipped
        for (int c = 0; c < 2; ++c) {
            std::vector<vec3> w;
            float R = 0.026f + 0.007f * float(c);
            for (int i = 0; i <= 28; ++i) {
                float a = 2.0f * kPi * float(i) / 28.0f * 0.92f + float(c) * 1.9f;
                float rr = R * (1.0f + 0.10f * std::sin(3.0f * a + float(c)));
                w.push_back({kxc + rr * std::cos(a), knotTop - 0.006f - 0.004f * float(c) + 0.003f * std::sin(2.0f * a), kzc + rr * std::sin(a)});
            }
            yarnTube(w, 0.0055f - 0.001f * float(c), 7);
        }
        // the cast-off tail: tucked in once, then flopping out over the top
        {
            float a0 = phase + 2.2f;
            std::vector<vec3> w;
            for (int i = 0; i <= 9; ++i) {
                float t = float(i) / 9.0f;
                float a = a0 + 0.9f * t;
                float rr = 0.020f + 0.075f * t;
                float yy = knotTop - 0.002f + 0.006f * std::sin(kPi * t * 0.7f) - 0.030f * t * t * t;
                w.push_back({kxc + rr * std::cos(a), yy, kzc + rr * std::sin(a)});
            }
            yarnTube(w, 0.0042f, 6);
            // its end unplies into two thinner strands
            vec3 e = w.back(), d = normalize(w.back() - w[w.size() - 2]);
            for (int k = 0; k < 2; ++k) {
                vec3 sd(-d.z, 0, d.x);
                float sg = k ? 1.0f : -1.0f;
                yarnTube({e - d * 0.003f, e + d * 0.008f + sd * (0.003f * sg), e + d * 0.016f + sd * (0.006f * sg) + vec3(0, -0.002f, 0)}, 0.0019f, 5);
            }
        }
        // a stitch on the belly snagged and pulled out into a loop
        {
            float th = -(0.37f) * 2.0f * kPi, y0 = 0.17f;
            float r0 = 0.262f;
            vec3 c(r0 * std::cos(th), y0, r0 * std::sin(th)), out(std::cos(th), 0, std::sin(th)), tg(-std::sin(th), 0, std::cos(th));
            std::vector<vec3> w;
            for (int i = 0; i <= 8; ++i) {
                float t = float(i) / 8.0f;
                float a = kPi * t;
                w.push_back(c + tg * (0.011f * (t - 0.5f) * 2.0f) + out * (0.014f * std::sin(a)) + vec3(0, -0.006f * std::sin(a) * std::sin(a), 0));
            }
            yarnTube(w, 0.0040f, 6);
        }
        // stray fuzz: fine fibres standing off the yarn, more on the worn top
        for (int k = 0; k < 22; ++k) {
            float s = m.rng.uniform(), Vq = m.rng.range(Vend * 0.25f, Vend * 0.98f);
            float r, y, nr, ny;
            sampleProfile(prof, Vq, r, y, nr, ny);
            float th = -s * 2.0f * kPi;
            vec3 n(nr * std::cos(th), ny, nr * std::sin(th));
            vec3 p(r * std::cos(th), y, r * std::sin(th));
            if (y > 0.3f) p.y -= 0.026f * std::exp(-((p.x - sitX) * (p.x - sitX) + (p.z - sitZ) * (p.z - sitZ)) / (0.14f * 0.14f));
            p = p + n * 0.006f;
            vec3 tg(-std::sin(th), 0, std::cos(th));
            float L = m.rng.range(0.006f, 0.016f), bend = m.rng.range(-1.0f, 1.0f);
            yarnTube({p, p + n * (L * 0.5f) + tg * (bend * L * 0.2f), p + n * (L * 0.8f) + tg * (bend * L * 0.6f) + vec3(0, -0.002f, 0)}, 0.00035f, 3);
        }
        // pills: little bobbles of felted fibre where it is sat on
        for (int k = 0; k < 16; ++k) {
            float a = m.rng.range(0.0f, 6.28f), rr = m.rng.range(0.05f, 0.15f);
            float x = sitX + rr * std::cos(a), z = sitZ + rr * std::sin(a);
            float r2 = std::sqrt(x * x + z * z);
            if (r2 > 0.19f) continue;
            float r, y, nr, ny;
            // find the top surface height at this radius
            float yTop = 0.0f;
            for (size_t i = 0; i < prof.V.size(); ++i)
                if (prof.y[i] > 0.25f && prof.r[i] <= r2) { yTop = prof.y[i]; break; }
            (void)r; (void)y; (void)nr; (void)ny;
            float dsx = x - sitX, dsz = z - sitZ;
            yTop -= 0.026f * std::exp(-(dsx * dsx + dsz * dsz) / (0.14f * 0.14f));
            MeshBuilder sb;
            float pr = m.rng.range(0.0018f, 0.0032f);
            sb.sphere({x + 0.008f * std::cos(phase), yTop + 0.0075f, z + 0.008f * std::sin(phase)}, pr, 7, 4);
            m.b.append(sb);
        }
    }
    m.emit(yarn);

    // a plain sewn-in care label (no text) peeking out of the bottom edge, and the
    // hand-sewn joining seam of the base in a slightly darker yarn
    {
        Material lab;
        lab.name = "knit_pouf/label";
        lab.albedo = srgb(214, 206, 188);
        lab.roughness = 0.75f;
        uint32_t labM = m.material(lab);
        float th = -0.62f * 2.0f * kPi;
        vec3 out(std::cos(th), 0, std::sin(th)), tg(-std::sin(th), 0, std::cos(th));
        float r0 = 0.262f;
        m.b.sheet(4, 6, [&](float s, float t) {
            // a folded loop of tape: sticks out ~2.5 cm, curls down onto the floor
            float w = (s - 0.5f) * 0.018f;
            float len = t * 0.026f;
            float y = 0.010f - 0.008f * std::sin(0.5f * kPi * t) + 0.0012f * std::sin(kPi * s) * t;
            return out * (r0 - 0.004f + len) + tg * w + vec3(0, std::fmax(y, 0.0006f), 0);
        });
        m.emit(labM, true);
    }
    {
        // an elastic hair tie left on top
        Material ht;
        ht.name = "knit_pouf/hairtie";
        ht.albedo = srgb(92, 62, 58);
        ht.roughness = 0.6f;
        uint32_t htM = m.material(ht);
        float x0 = sitX + 0.07f, z0 = sitZ - 0.05f;
        std::vector<vec3> w;
        for (int i = 0; i <= 32; ++i) {
            float a = 2.0f * kPi * float(i) / 32.0f;
            float R = 0.016f * (1.0f + 0.15f * std::sin(2.0f * a + 1.0f));
            float x = x0 + R * std::cos(a), z = z0 + R * std::sin(a) * 0.9f;
            float r2 = std::sqrt(x * x + z * z);
            float yTop = 0.30f;
            for (size_t k = 0; k < prof.V.size(); ++k)
                if (prof.y[k] > 0.25f && prof.r[k] <= r2) { yTop = prof.y[k]; break; }
            float dsx = x - sitX, dsz = z - sitZ;
            yTop -= 0.026f * std::exp(-(dsx * dsx + dsz * dsz) / (0.14f * 0.14f));
            w.push_back({x + 0.008f * std::cos(phase), yTop + 0.0085f + 0.0012f * std::sin(3.0f * a), z + 0.008f * std::sin(phase)});
        }
        w.back() = w.front();
        m.b.tube(w, 0.0022f, 8, false);
        m.emit(htM);
    }
}
