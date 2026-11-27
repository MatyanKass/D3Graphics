// Ergonomic children's desk (owner's room): solid beech, honey-coloured lacquer, glued
// lamella tops (split in two, both tilted towards the child, lime pencil rails on their
// low edges), a raised back shelf, a pedestal with two drawers and a shallow pencil
// drawer, lime-green tubular C-shaped side leg. 1.20 x 0.70 m footprint, writing
// surface at 0.76 m (reference plane through z = +0.10), shelf top at 0.905 m.
//
// Coordinates: x across (+X to the child's right), y up, z towards the child (front).
// desk_clutter relies on the same tilt: surface height at depth z is
//   y(z) = 0.76 - (z - 0.10) * tan(7 deg)   (kTilt below).
#include "model.h"

#include <algorithm>

namespace {
using namespace showcase;

constexpr float kT = 0.76f;        // writing-surface reference height
constexpr float kTiltDeg = 7.0f;   // tilt of the two writing tops
constexpr float kPivotZ = 0.10f;   // z where the tilted surface crosses kT

// ---- procedural texture helpers -------------------------------------------------------
uint32_t hash2(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float h01(int x, int y, uint32_t s) { return float(hash2(x, y, s) & 0xFFFFFFu) / 16777216.0f; }
// Value noise tileable over the unit square with px x py lattice cells.
float tn(float u, float v, int px, int py, uint32_t s) {
    float x = u * px, y = v * py;
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    auto at = [&](int i, int j) { return h01(((i % px) + px) % px, ((j % py) + py) % py, s); };
    float a = at(xi, yi), b = at(xi + 1, yi), c = at(xi, yi + 1), d = at(xi + 1, yi + 1);
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}

// Beech lamella board. u runs ALONG the grain, v across. One tile = 1.2 m, 24 lamellas of 5 cm,
// so a whole writing top shows no repeat. Honey-amber aged lacquer with wear, scratches and ink.
constexpr int kLam = 24;
struct BeechSample { vec3 c; float rough; float h; };
// distance from p to segment ab
float segDist(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float t = clampf(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    float ex = px - (ax + dx * t), ey = py - (ay + dy * t);
    return std::sqrt(ex * ex + ey * ey);
}
BeechSample beech(float u, float v) {
    float sf = v * kLam;
    int s = int(std::floor(sf));
    float t = sf - s;
    int sw = ((s % kLam) + kLam) % kLam;
    float tone = 0.86f + 0.30f * h01(sw, 1, 11);                    // lamella to lamella
    float hue = h01(sw, 2, 12);
    // growth lines: long streaks along the grain, warped slowly
    float warp = (tn(u, v, 4, 48, 21) - 0.5f) * 3.4f + (tn(u, v, 12, 96, 28) - 0.5f) * 1.1f;
    float w = t * 2.6f + h01(sw, 3, 13) * 5.0f + warp;
    float lines = 0.5f + 0.5f * std::sin(w * 6.2832f);
    lines = lines * lines * lines * (0.4f + 0.9f * tn(u, v, 6, 12, 29));
    float streak = tn(u, v, 8, 280, 22);
    float fine = tn(u, v, 24, 560, 23);
    float pore = tn(u, v, 200, 640, 24);
    pore = pore > 0.72f ? (pore - 0.72f) / 0.28f : 0.0f;           // short dark dashes (pores)
    float ray = tn(u, v, 120, 180, 25);
    ray = ray > 0.78f ? 1.0f : 0.0f;                               // medullary-ray flecks
    float blotch = tn(u, v, 6, 6, 26);                              // lacquer yellowing
    float wear = tn(u, v, 12, 12, 27) * 0.6f + tn(u, v, 28, 28, 30) * 0.4f;

    vec3 light = srgb(234, 152, 62), dark = srgb(180, 98, 34);
    float k = clampf(0.15f + 0.45f * lines + 0.3f * (streak - 0.5f) + 0.2f * (fine - 0.5f), 0.0f, 1.0f);
    vec3 c = light * (1 - k) + dark * k;
    c = c * tone;
    c = c * (1.0f + 0.08f * (hue - 0.5f)) + vec3(0.012f, 0.0f, -0.01f) * (hue - 0.5f);
    c = c * (0.88f + 0.20f * blotch);
    c = c * (1.0f - 0.16f * pore) * (1.0f + 0.08f * ray);

    // lamella seams: dark hairline + finger-joint zigzag lines across the strip
    float seam = (t < 0.010f || t > 0.990f) ? 1.0f : 0.0f;
    float tri = std::fabs(std::fmod(t * 3.0f, 1.0f) - 0.5f) * 0.006f;   // gentle finger-joint zigzag
    float ju = h01(sw, 4, 14);
    float joint = std::fabs(u - ju - tri) < 0.0010f ? 1.0f : 0.0f;
    float ju2 = h01(sw, 5, 15);
    float joint2 = std::fabs(u - ju2 - tri) < 0.0010f ? 1.0f : 0.0f;
    float line = std::max(seam * 0.8f, std::max(joint * 0.8f, joint2 * 0.4f));
    c = c * (1.0f - 0.40f * line);

    // worn lacquer: paler, rougher patches (forearm zone) and a few dark grime spots
    float patch = clampf((wear - 0.52f) * 3.5f, 0.0f, 1.0f);
    c = c * (1.0f - 0.08f * patch) + vec3(0.02f, 0.014f, 0.006f) * patch;
    float grime = clampf((tn(u, v, 9, 9, 33) - 0.66f) * 4.0f, 0.0f, 1.0f);
    c = c * (1.0f - 0.18f * grime);
    // fine scratches (pencil / compass), 16 short random segments per tile
    float scratch = 0.0f;
    for (int i = 0; i < 16; ++i) {
        float ax = h01(i, 41, 34), ay = h01(i, 42, 34);
        float ang = h01(i, 43, 34) * 6.2832f, len = 0.02f + 0.06f * h01(i, 44, 34);
        float d = segDist(u, v, ax, ay, ax + std::cos(ang) * len, ay + std::sin(ang) * len);
        if (d < 0.0006f) scratch = std::max(scratch, 1.0f - d / 0.0006f);
    }
    c = c + vec3(0.05f, 0.032f, 0.015f) * scratch;
    // ink dots and a ballpoint scribble
    float ink = 0.0f;
    for (int i = 0; i < 6; ++i) {
        float dx = u - h01(i, 51, 35), dy = v - h01(i, 52, 35);
        float r = 0.0012f + 0.0016f * h01(i, 53, 35);
        if (dx * dx + dy * dy < r * r) ink = 1.0f;
    }
    float sc = segDist(u, v, 0.31f, 0.52f, 0.335f, 0.535f);
    sc = std::min(sc, segDist(u, v, 0.335f, 0.535f, 0.32f, 0.55f));
    if (sc < 0.0005f) ink = std::max(ink, 0.8f);
    c = c * (1.0f - ink) + vec3(0.012f, 0.014f, 0.04f) * ink;

    float rough = 0.34f + 0.05f * pore + 0.14f * patch + 0.08f * line + 0.10f * scratch + 0.05f * (fine - 0.5f);
    float h = 0.55f - 0.45f * line - 0.14f * pore + 0.10f * (fine - 0.5f) + 0.1f * lines - 0.2f * scratch;
    return {c, clampf(rough, 0.2f, 0.75f), clampf(h, 0.0f, 1.0f)};
}
vec4 beechAlbedo(float u, float v) {
    BeechSample b = beech(u, v);
    return vec4(b.c.x, b.c.y, b.c.z, b.rough);
}
float beechHeight(float u, float v) { return beech(u, v).h; }

// Powder-coated steel: orange-peel relief (~1.5 mm cells on a 0.25 m tile), faint mottling,
// rubbed glossier spots and a few chips. Tile 0.25 m -> 0.24 mm per texel.
vec4 powderAlbedo(float u, float v) {
    float op = noise2(u * 160, v * 160, 71, 160) * 0.6f + noise2(u * 320, v * 320, 72, 320) * 0.4f;
    float mott = fbm2(u * 6, v * 6, 73, 3, 6);
    float rub = clampf((noise2(u * 10, v * 10, 74, 10) - 0.62f) * 4.0f, 0.0f, 1.0f);
    float chip = noise2(u * 24, v * 24, 75, 24) > 0.955f ? 1.0f : 0.0f;
    vec3 c = srgb(70, 150, 38) * (0.92f + 0.14f * mott + 0.04f * (op - 0.5f));
    c = c * (1.0f - 0.10f * rub);
    c = c * (1 - chip) + srgb(40, 42, 44) * chip;
    float r = 0.40f + 0.10f * (op - 0.5f) - 0.10f * rub + 0.2f * chip;
    return vec4(c.x, c.y, c.z, r);
}
float powderHeight(float u, float v) {
    return noise2(u * 160, v * 160, 71, 160) * 0.6f + noise2(u * 320, v * 320, 72, 320) * 0.4f;
}

// ---- geometry helpers -------------------------------------------------------------------
// Re-projects the UVs of everything in b from index `from` with the grain along axis g
// (0 = x, 1 = y, 2 = z), so wood grain always runs along the board.
void regrain(MeshBuilder& b, size_t from, int g, float uo, float vo) {
    for (size_t i = from; i < b.vertices.size(); ++i) {
        auto& vx = b.vertices[i];
        float p[3] = {vx.px, vx.py, vx.pz};
        float n[3] = {std::fabs(vx.nx), std::fabs(vx.ny), std::fabs(vx.nz)};
        int na = n[0] > n[1] ? (n[0] > n[2] ? 0 : 2) : (n[1] > n[2] ? 1 : 2);
        float u, v;
        if (na == g) {
            int a = (g + 1) % 3, c = (g + 2) % 3;
            u = p[a]; v = p[c];
        } else {
            u = p[g]; v = p[3 - g - na];
        }
        vx.u = u + uo;
        vx.v = v + vo;
    }
}

int gPart = 0;  // varies the grain offset from part to part
void wbox(MeshBuilder& dst, vec3 mn, vec3 mx, float r, int grain = 0, const mat4* xf = nullptr, int seg = 2) {
    MeshBuilder t;
    t.roundedBox(mn, mx, r, seg);
    ++gPart;
    regrain(t, 0, grain, h01(gPart, 7, 31), h01(gPart, 8, 32));
    if (xf) t.transform(*xf);
    dst.append(t);
}

// Round wooden screw-cover plug (dowel end) on a face; axis 0 = x, 1 = y, 2 = z, sign = outward direction.
void plug(MeshBuilder& dst, vec3 p, int axis, float sign, float r = 0.0065f) {
    MeshBuilder t;
    t.cylinder({0, 0, 0}, r, 0.0012f, 14);
    mat4 M = axis == 1 ? translate(p) * (sign > 0 ? mat4::identity() : rotX(180)) :
             axis == 0 ? translate(p) * rotZ(sign > 0 ? -90.0f : 90.0f) : translate(p) * rotX(sign > 0 ? 90.0f : -90.0f);
    t.transform(M);
    ++gPart;
    regrain(t, 0, 1, h01(gPart, 17, 33), h01(gPart, 18, 34));
    dst.append(t);
}

// Rounded rectangle outline (x, z) with a different radius per corner.
std::vector<vec2> roundRect(float x0, float x1, float z0, float z1, float rbl, float rbr, float rfr, float rfl) {
    std::vector<vec2> p;
    auto arc = [&](float cx, float cz, float r, float a0, float a1) {
        int n = 10;
        for (int i = 0; i <= n; ++i) {
            float a = (a0 + (a1 - a0) * i / n) * kDegToRad;
            p.push_back({cx + r * std::cos(a), cz + r * std::sin(a)});
        }
    };
    arc(x1 - rbr, z0 + rbr, rbr, -90, 0);
    arc(x1 - rfr, z1 - rfr, rfr, 0, 90);
    arc(x0 + rfl, z1 - rfl, rfl, 90, 180);
    arc(x0 + rbl, z0 + rbl, rbl, 180, 270);
    return p;
}

// Solid slab from an outline with rounded top and bottom edges (radius r).
void slab(MeshBuilder& b, const std::vector<vec2>& poly, float y0, float y1, float r, int seg, float uo, float vo) {
    size_t n = poly.size();
    vec2 cen{0, 0};
    for (auto& q : poly) { cen.x += q.x / n; cen.y += q.y / n; }
    std::vector<vec2> nrm(n);
    for (size_t i = 0; i < n; ++i) {
        vec2 a = poly[(i + n - 1) % n], c = poly[(i + 1) % n];
        vec2 d{c.x - a.x, c.y - a.y};
        vec2 q{d.y, -d.x};
        float l = std::sqrt(q.x * q.x + q.y * q.y);
        q = {q.x / l, q.y / l};
        if (q.x * (poly[i].x - cen.x) + q.y * (poly[i].y - cen.y) < 0) q = {-q.x, -q.y};
        nrm[i] = q;
    }
    struct Ring { float d, y, no, ny; };
    std::vector<Ring> rings;
    for (int k = 0; k <= seg; ++k) {
        float a = (kPi * 0.5f) * k / seg;
        rings.push_back({-r + r * std::sin(a), y1 - r + r * std::cos(a), std::sin(a), std::cos(a)});
    }
    for (int k = seg; k >= 0; --k) {
        float a = (kPi * 0.5f) * k / seg;
        rings.push_back({-r + r * std::sin(a), y0 + r - r * std::cos(a), std::sin(a), -std::cos(a)});
    }
    uint32_t base = uint32_t(b.vertices.size());
    for (auto& rg : rings)
        for (size_t i = 0; i < n; ++i) {
            float px = poly[i].x + nrm[i].x * rg.d, pz = poly[i].y + nrm[i].y * rg.d;
            b.vertices.push_back({px, rg.y, pz, nrm[i].x * rg.no, rg.ny, nrm[i].y * rg.no, px + uo, pz + vo});
        }
    auto tri = [&](uint32_t a, uint32_t c, uint32_t d) {
        auto& A = b.vertices[a]; auto& C = b.vertices[c]; auto& D = b.vertices[d];
        vec3 pa(A.px, A.py, A.pz), pc(C.px, C.py, C.pz), pd(D.px, D.py, D.pz);
        vec3 gn = cross(pc - pa, pd - pa);
        vec3 vn(A.nx + C.nx + D.nx, A.ny + C.ny + D.ny, A.nz + C.nz + D.nz);
        if (dot(gn, vn) < 0) std::swap(c, d);
        b.indices.insert(b.indices.end(), {a, c, d});
    };
    for (size_t j = 0; j + 1 < rings.size(); ++j)
        for (size_t i = 0; i < n; ++i) {
            uint32_t i2 = uint32_t((i + 1) % n);
            uint32_t a = base + uint32_t(j * n + i), c = base + uint32_t(j * n) + i2;
            uint32_t d = base + uint32_t((j + 1) * n + i), e = base + uint32_t((j + 1) * n) + i2;
            tri(a, c, e);
            tri(a, e, d);
        }
    // caps: fans around the centroid
    for (int top = 0; top < 2; ++top) {
        uint32_t cv = uint32_t(b.vertices.size());
        float y = top ? y1 : y0;
        b.vertices.push_back({cen.x, y, cen.y, 0, top ? 1.0f : -1.0f, 0, cen.x + uo, cen.y + vo});
        uint32_t rb = base + (top ? 0u : uint32_t((rings.size() - 1) * n));
        for (size_t i = 0; i < n; ++i) tri(cv, rb + uint32_t(i), rb + uint32_t((i + 1) % n));
    }
}

// Polyline with corners rounded by quadratic Beziers (bent tube).
std::vector<vec3> bendPath(const std::vector<vec3>& p, float R, int n = 7) {
    std::vector<vec3> out;
    out.push_back(p.front());
    for (size_t i = 1; i + 1 < p.size(); ++i) {
        vec3 a = p[i - 1], b = p[i], c = p[i + 1];
        vec3 din = normalize(b - a), dout = normalize(c - b);
        float lim = std::fmin(R, 0.5f * std::fmin(length(b - a), length(c - b)));
        vec3 s = b - din * lim, e = b + dout * lim;
        for (int k = 0; k <= n; ++k) {
            float t = float(k) / n;
            out.push_back(s * ((1 - t) * (1 - t)) + b * (2 * (1 - t) * t) + e * (t * t));
        }
    }
    out.push_back(p.back());
    return out;
}
}  // namespace

D3_MODEL(kids_desk, "Ergonomic beech children's desk with tilting split top, pedestal and lime-green C legs",
         1.20f, 0.91f, 0.70f) {
    using namespace showcase;
    gPart = 0;

    // ---- materials ----------------------------------------------------------------------
    Material wm;
    wm.name = "kids_desk/beech";
    wm.albedo = vec3(1.0f);
    wm.roughness = 0.36f;
    wm.albedoTexture = m.texture("kids_desk/beech", beechAlbedo, beechHeight, 0.095f);
    wm.normalTexture = wm.albedoTexture;
    wm.uvScaleU = wm.uvScaleV = 1.0f / 1.2f;
    uint32_t wood = m.material(wm);

    Material gm;
    gm.name = "kids_desk/lime";
    gm.albedo = srgb(82, 172, 40);   // injection-moulded lime plastic, satin
    gm.roughness = 0.48f;
    uint32_t lime = m.material(gm);

    Material gl;  // painted tube: slightly glossier
    gl.name = "kids_desk/limetube";
    gl.albedo = vec3(1.0f);
    gl.roughness = 0.40f;
    gl.albedoTexture = m.texture("kids_desk/powder", powderAlbedo, powderHeight, 0.012f);
    gl.normalTexture = gl.albedoTexture;
    gl.uvScaleU = gl.uvScaleV = 4.0f;
    uint32_t limeTube = m.material(gl);

    Material bm;
    bm.name = "kids_desk/black";
    bm.albedo = srgb(34, 34, 36);
    bm.roughness = 0.45f;
    bm.metallic = 0.0f;
    uint32_t black = m.material(bm);

    Material sm;
    sm.name = "kids_desk/steel";
    sm.albedo = vec3(0.50f);
    sm.roughness = 0.38f;
    sm.metallic = 1.0f;
    uint32_t steel = m.material(sm);

    MeshBuilder W, L, LT, BK, ST;  // wood, lime plastic, lime tube, black, steel

    const mat4 tilt = translate({0, kT, kPivotZ}) * rotX(kTiltDeg) * translate({0, -kT, -kPivotZ});

    // ---- writing tops (tilted) -----------------------------------------------------------
    const float zb = -0.15f, zf = 0.35f, th = 0.03f;
    {
        MeshBuilder t;
        slab(t, roundRect(-0.60f, 0.13f, zb, zf, 0.025f, 0.025f, 0.10f, 0.05f), kT - th, kT, 0.009f, 3, 0.31f, 0.0f);
        t.transform(tilt);
        W.append(t);
        MeshBuilder t2;
        auto outline = roundRect(0.15f, 0.60f, zb, zf, 0.025f, 0.03f, 0.085f, 0.06f);
        for (auto& q : outline) {     // the right top flares forwards into a rounded lobe
            float k = clampf((q.x - 0.30f) / 0.25f, 0.0f, 1.0f);
            q.y += 0.040f * k * k * (3 - 2 * k) * clampf((q.y - 0.05f) / (zf - 0.05f), 0.0f, 1.0f);
        }
        slab(t2, outline, kT - th, kT, 0.009f, 3, 0.77f, 0.41f);
        t2.transform(tilt);
        W.append(t2);
    }
    // lime pencil rails on the low front edges + black hooks
    {
        MeshBuilder t;
        t.roundedBox({-0.50f, kT, zf - 0.040f}, {0.02f, kT + 0.007f, zf - 0.010f}, 0.0025f, 2);
        t.transform(tilt);
        L.append(t);
        MeshBuilder rr;   // right rail follows the flared front edge
        rr.roundedBox({-0.135f, kT, -0.015f}, {0.135f, kT + 0.007f, 0.015f}, 0.0025f, 2);
        rr.transform(tilt * translate({0.385f, 0.0f, zf - 0.002f}) * rotateY(-0.2f));
        L.append(rr);
        MeshBuilder h;
        for (float hx : {-0.38f, -0.10f}) {
            h.tube({{hx - 0.012f, kT + 0.0075f, zf - 0.025f}, {hx, kT + 0.0085f, zf - 0.025f}, {hx + 0.012f, kT + 0.0075f, zf - 0.025f}}, 0.0018f, 6);
        }
        h.transform(tilt);
        BK.append(h);
        MeshBuilder h2;
        for (float k : {-0.05f, 0.07f})
            h2.tube({{k - 0.012f, kT + 0.0075f, 0.0f}, {k, kT + 0.0085f, 0.0f}, {k + 0.012f, kT + 0.0075f, 0.0f}}, 0.0018f, 6);
        h2.transform(tilt * translate({0.385f, 0.0f, zf - 0.002f}) * rotateY(-0.2f));
        BK.append(h2);
    }
    // tilt mechanism: hinge pins at the back, support rails, black angle brackets
    {
        MeshBuilder t;
        t.tube({{-0.56f, kT - 0.016f, zb + 0.012f}, {0.09f, kT - 0.016f, zb + 0.012f}}, 0.005f, 8);
        t.tube({{0.19f, kT - 0.016f, zb + 0.012f}, {0.56f, kT - 0.016f, zb + 0.012f}}, 0.005f, 8);
        t.transform(tilt);
        ST.append(t);
        MeshBuilder r;
        wbox(r, {-0.55f, kT - 0.075f, -0.10f}, {0.08f, kT - 0.032f, -0.065f}, 0.004f, 0);
        wbox(r, {-0.55f, kT - 0.075f, 0.27f}, {0.10f, kT - 0.032f, 0.305f}, 0.004f, 0);
        wbox(r, {0.19f, kT - 0.075f, -0.10f}, {0.55f, kT - 0.032f, -0.065f}, 0.004f, 0);
        r.transform(tilt);
        W.append(r);
        MeshBuilder bk;
        bk.roundedBox({-0.30f, kT - 0.085f, -0.088f}, {-0.26f, kT - 0.075f, 0.02f}, 0.002f, 2);
        bk.roundedBox({-0.30f, kT - 0.095f, 0.0f}, {-0.26f, kT - 0.075f, 0.02f}, 0.002f, 2);
        bk.transform(tilt);
        BK.append(bk);
    }

    // ---- back shelf --------------------------------------------------------------------
    const float shTop = 0.905f;
    wbox(W, {-0.60f, shTop - 0.032f, -0.35f}, {0.60f, shTop, -0.14f}, 0.008f, 0);
    wbox(W, {-0.60f, 0.70f, -0.35f}, {-0.582f, shTop - 0.032f, -0.15f}, 0.004f, 1);   // left end panel
    wbox(W, {0.582f, 0.70f, -0.35f}, {0.60f, shTop - 0.032f, -0.15f}, 0.004f, 1);     // right end panel
    wbox(W, {-0.01f, 0.76f, -0.35f}, {0.008f, shTop - 0.032f, -0.16f}, 0.004f, 1);    // middle upright
    wbox(W, {-0.58f, 0.79f, -0.35f}, {0.58f, shTop - 0.032f, -0.332f}, 0.004f, 0);    // back rail
    wbox(W, {-0.58f, 0.60f, -0.14f}, {0.58f, 0.66f, -0.11f}, 0.004f, 0);              // rear apron under tops (hidden mostly)

    // ---- pedestal with two drawers --------------------------------------------------------
    {
        const float x0 = -0.04f, x1 = 0.38f, zB = -0.10f, zF = 0.29f, top = 0.545f;
        wbox(W, {x0, 0.0f, zB}, {x0 + 0.018f, top, zF}, 0.004f, 1);        // left side
        wbox(W, {x1 - 0.018f, 0.0f, zB}, {x1, top, zF}, 0.004f, 1);        // right side
        wbox(W, {x0, 0.0f, zB}, {x1, top, zB + 0.016f}, 0.004f, 0);        // back
        wbox(W, {x0 - 0.004f, top - 0.02f, zB - 0.004f}, {x1 + 0.004f, top, zF + 0.004f}, 0.005f, 0);  // top board
        wbox(W, {x0, 0.045f, zB}, {x1, 0.065f, zF}, 0.004f, 0);            // bottom board
        wbox(W, {x0, 0.0f, zF - 0.03f}, {x1, 0.04f, zF}, 0.004f, 0);       // plinth front
        const float f0 = zF, f1 = zF + 0.022f;
        wbox(W, {x0 + 0.003f, 0.044f, f0}, {x1 - 0.003f, 0.285f, f1}, 0.005f, 0);
        wbox(W, {x0 + 0.003f, 0.288f, f0}, {x1 - 0.003f, top - 0.022f, f1}, 0.005f, 0);
        // drawer boxes behind the fronts (visible through the 3 mm gaps)
        wbox(W, {x0 + 0.03f, 0.06f, zB + 0.03f}, {x1 - 0.03f, 0.27f, zF}, 0.003f, 0);
        wbox(W, {x0 + 0.03f, 0.30f, zB + 0.03f}, {x1 - 0.03f, top - 0.04f, zF}, 0.003f, 0);
        // dark shadow backers behind the 3 mm reveals between fronts and carcass
        BK.roundedBox({x0 + 0.001f, 0.040f, f0 - 0.006f}, {x1 - 0.001f, top - 0.019f, f0 - 0.002f}, 0.001f, 1);
        // lime scoop pulls: a gently arched lip standing off the front, fixed by two feet
        for (float yt : {0.285f, top - 0.022f}) {
            float cx = 0.5f * (x0 + x1) + 0.001f * (yt > 0.3f ? 1.0f : -1.0f);
            std::vector<vec3> lip;
            for (int i = 0; i <= 12; ++i) {
                float t = i / 12.0f * 2 - 1;
                lip.push_back({cx + 0.055f * t, yt - 0.030f + 0.004f * (1 - t * t), f1 + 0.016f - 0.006f * t * t});
            }
            L.tube(lip, 0.0068f, 12);
            L.roundedBox({cx - 0.066f, yt - 0.042f, f1 - 0.002f}, {cx + 0.066f, yt - 0.018f, f1 + 0.004f}, 0.003f, 2);
            for (float sx : {-1.0f, 1.0f})
                L.roundedBox({cx + sx * 0.058f - 0.008f, yt - 0.040f, f1 - 0.001f}, {cx + sx * 0.058f + 0.008f, yt - 0.022f, f1 + 0.012f}, 0.004f, 2);
            for (float sx : {-1.0f, 1.0f}) ST.cylinder({cx + sx * 0.058f, yt - 0.031f, f1 + 0.011f}, 0.0022f, 0.0012f, 8);
        }
    }

    // ---- shallow pencil drawer (right, pulled out 6 cm) hanging under the right top ------------
    {
        const float x0 = 0.40f, x1 = 0.555f, zFront = 0.30f + 0.06f;
        wbox(W, {x0, 0.600f, zFront - 0.022f}, {x1, 0.685f, zFront}, 0.005f, 0);
        wbox(W, {x0 + 0.012f, 0.610f, -0.02f}, {x1 - 0.012f, 0.672f, zFront - 0.02f}, 0.002f, 0);
        wbox(W, {x0 + 0.02f, 0.625f, zFront - 0.021f}, {x1 - 0.02f, 0.64f, zFront - 0.019f}, 0.001f, 0);
        L.roundedBox({x0 + 0.010f, 0.652f, zFront}, {x1 - 0.010f, 0.680f, zFront + 0.009f}, 0.003f, 2);   // lime pull strip
    }

    // ---- right side panel and plinth ------------------------------------------------------
    wbox(W, {0.56f, 0.0f, -0.12f}, {0.58f, 0.705f, 0.30f}, 0.005f, 1);
    wbox(W, {0.36f, 0.0f, -0.12f}, {0.56f, 0.04f, -0.10f}, 0.003f, 0);   // low back stretcher

    // ---- green C-shaped tubular side leg (left) ---------------------------------------------
    {
        const float lx = -0.572f;
        auto path = bendPath({{lx, 0.705f, 0.22f}, {lx, 0.705f, -0.20f}, {lx, 0.03f, -0.20f}, {lx, 0.03f, 0.30f}}, 0.07f);
        MeshBuilder t;
        t.tube(path, 0.016f, 14);
        LT.append(t);
        // black end caps / glides and the plate bolted to the top
        MeshBuilder c;
        {   // moulded end cap on the front foot (domed plug pointing +Z) and the rear glide
            MeshBuilder cap;
            cap.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0172f, 0.0f}, {0.0172f, 0.012f}, {0.015f, 0.018f}, {0.009f, 0.022f}, {0.0f, 0.023f}}, 18);
            cap.transform(translate({lx, 0.03f, 0.298f}) * rotX(90.0f));
            c.append(cap);
            c.lathe({lx, 0.0f, -0.20f}, {{0.0f, 0.0f}, {0.017f, 0.0f}, {0.018f, 0.004f}, {0.0165f, 0.013f}, {0.0f, 0.014f}}, 16);
        }
        c.roundedBox({lx - 0.030f, 0.676f, -0.215f}, {lx + 0.030f, 0.690f, 0.24f}, 0.004f, 2);
        BK.append(c);
        // weld beads where the tube meets the top plate (short ripple of overlapping rings)
        for (float bz : {-0.205f, 0.215f})
            for (int i = 0; i < 7; ++i) {
                float a = i / 6.0f * kPi;
                vec3 q{lx + 0.0175f * std::cos(a), 0.677f - 0.002f * std::sin(a), bz};
                LT.sphere(q, 0.0032f + 0.0006f * h01(i, int(bz * 100), 77), 6, 4);
            }
        // bolt heads
        for (float bz : {-0.16f, 0.18f}) ST.cylinder({lx, 0.690f, bz}, 0.007f, 0.006f, 10);
    }

    // ---- small details -------------------------------------------------------------------------
    // screw-cover plugs on the visible sides
    for (float py : {0.12f, 0.33f, 0.52f}) plug(W, {0.580f, py, 0.26f}, 0, 1.0f);
    for (float py : {0.12f, 0.33f, 0.52f}) plug(W, {0.580f, py, -0.08f}, 0, 1.0f);
    for (float pz : {-0.06f, 0.24f}) {
        plug(W, {-0.04f, 0.50f, pz}, 0, -1.0f);
        plug(W, {-0.04f, 0.10f, pz}, 0, -1.0f);
    }
    plug(W, {-0.600f, 0.80f, -0.25f}, 0, -1.0f);
    plug(W, {0.600f, 0.80f, -0.25f}, 0, 1.0f);
    // tilt-lock knob and ratchet plate under the left top
    {
        MeshBuilder k;
        k.cylinder({0, 0, 0}, 0.013f, 0.012f, 16);
        k.transform(translate({-0.46f, kT - 0.070f, 0.20f}) * rotX(90.0f));
        BK.append(k);
        MeshBuilder pl;
        pl.roundedBox({-0.475f, kT - 0.092f, 0.05f}, {-0.468f, kT - 0.030f, 0.24f}, 0.002f, 2);
        pl.transform(tilt);
        BK.append(pl);
        for (float bz : {0.07f, 0.22f}) {
            MeshBuilder bt;
            bt.cylinder({0, 0, 0}, 0.004f, 0.002f, 8);
            bt.transform(tilt * translate({-0.4682f, kT - 0.05f, bz}) * rotZ(90.0f));
            ST.append(bt);
        }
    }
    // hinge knuckles at the back of both tops
    for (float hx : {-0.50f, -0.20f, 0.22f, 0.50f}) {
        MeshBuilder k;
        k.roundedBox({hx - 0.025f, kT - 0.026f, zb - 0.002f}, {hx + 0.025f, kT - 0.006f, zb + 0.020f}, 0.003f, 2);
        k.transform(tilt);
        BK.append(k);
    }

    // ---- emit ------------------------------------------------------------------------------
    m.b = W;  m.emit(wood);
    m.b = L;  m.emit(lime);
    m.b = LT; m.emit(limeTube);
    m.b = BK; m.emit(black);
    m.b = ST; m.emit(steel);
}
