// Upholstered task chair. Seat top 0.46 m, overall ~1.06 m high, 0.66 m base.
// Seat and back: moulded foam on plastic shells, covered in a heathered moss-green
// basket-weave wool blend with self piping along the top seams; waterfall front edge,
// shallow sit-bone dish, lumbar curve and a gentle horizontal wrap on the back.
// Black satin-painted steel tilt mechanism with a height paddle and a tension knob,
// a one-piece steel back spine, L-shaped arm supports with soft PU pads.
// Gas lift: chrome piston in a three-stage telescopic shroud; five-star glass-filled
// nylon base on twin-wheel castors, each swivelled where it was last pushed.
// Front +Z (the way the sitter faces), origin at the floor centre of the base.
#include "model.h"

#include <algorithm>
#include <functional>

namespace {
using namespace showcase;

// ---------------------------------------------------------------------------
// Tileable noise (independent periods along x and y).
inline uint32_t chash(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 3266489917u ^ (uint32_t(y) * 668265263u + s * 374761393u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    h *= 3266489917u;
    return h ^ (h >> 16);
}
inline float ch01(int x, int y, uint32_t s) { return float(chash(x, y, s) & 0xFFFFFF) / 16777215.0f; }
inline int cwrap(int a, int p) { return p > 0 ? ((a % p) + p) % p : a; }
float cvn(float x, float y, uint32_t s, int px = 0, int py = 0) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - float(xi), fy = y - float(yi);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    int x0 = cwrap(xi, px), x1 = cwrap(xi + 1, px), y0 = cwrap(yi, py), y1 = cwrap(yi + 1, py);
    float a = ch01(x0, y0, s), b = ch01(x1, y0, s), c = ch01(x0, y1, s), d = ch01(x1, y1, s);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
float cfbm(float x, float y, uint32_t s, int oct, int px = 0, int py = 0) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        sum += amp * cvn(x, y, s + uint32_t(i) * 6151u, px, py);
        norm += amp;
        x *= 2; y *= 2; px *= 2; py *= 2;
        amp *= 0.5f;
    }
    return sum / norm;
}
inline float sm01(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline vec3 mixv(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }

// ---------------------------------------------------------------------------
// Upholstery: 2/2 basket weave of heathered yarns, 128 x 128 threads on a 12 cm tile
// (0.94 mm pitch, 8 texels per thread). Each yarn is spun from dark olive and light
// sage fibres, so its colour drifts along its length; occasional ecru slubs.
constexpr float kFabricTile = 0.12f;
constexpr int kThreads = 128;
struct Weave { float h; vec3 c; };
Weave weaveAt(float u, float v) {
    const int N = kThreads;
    float fu = u * float(N), fv = v * float(N);
    int i = int(std::floor(fu)), j = int(std::floor(fv));
    float lu = fu - float(i), lv = fv - float(j);
    i = cwrap(i, N);
    j = cwrap(j, N);
    bool warpUp = (((i >> 1) + (j >> 1)) & 1) == 0;
    // yarn cross profiles (slightly varying thickness along the yarn)
    float tw = 0.80f + 0.22f * cvn(float(i) * 0.5f, v * 24.0f, 811, N, 24);
    float tf = 0.80f + 0.22f * cvn(u * 24.0f, float(j) * 0.5f, 812, 24, N);
    auto prof = [](float f, float w) {
        float d = (f - 0.5f) / (0.5f * std::fmin(w, 1.0f));
        return d * d < 1.0f ? std::sqrt(1.0f - d * d) : 0.0f;
    };
    // floats over two threads arch up in the middle
    float alongW = (float(j & 1) + lv) * 0.5f, alongF = (float(i & 1) + lu) * 0.5f;
    float archW = 0.55f + 0.45f * std::sin(kPi * alongW), archF = 0.55f + 0.45f * std::sin(kPi * alongF);
    float hw = prof(lu, tw) * (warpUp ? archW : 0.45f);
    float hf = prof(lv, tf) * (warpUp ? 0.45f : archF);
    bool showW = hw >= hf;
    float h = std::fmax(hw, hf);
    // two-tone weave: dark olive warp, lighter sage weft; each yarn is a heather of
    // fibres, so its tone drifts along it, with fine fibre streaks and rare ecru slubs
    vec3 c;
    float tone, streak, slub;
    if (showW) {
        c = srgb(76, 84, 58);
        tone = 0.06f * (ch01(i, 3, 813) - 0.5f) + 0.08f * (cvn(float(i) + 0.5f, v * 20.0f, 813, N, 20) - 0.5f);
        streak = cvn(lu * 3.0f + float(i) * 3.0f, v * float(N) * 0.6f, 815, 3 * N, int(float(N) * 0.6f));
        slub = cvn(float(i) + 0.5f, v * 16.0f, 817, N, 16);
    } else {
        c = srgb(112, 116, 90);
        tone = 0.06f * (ch01(3, j, 814) - 0.5f) + 0.08f * (cvn(u * 20.0f, float(j) + 0.5f, 814, 20, N) - 0.5f);
        streak = cvn(u * float(N) * 0.6f, lv * 3.0f + float(j) * 3.0f, 816, int(float(N) * 0.6f), 3 * N);
        slub = cvn(u * 16.0f, float(j) + 0.5f, 818, 16, N);
    }
    c = c * (1.0f + tone + 0.26f * (streak - 0.5f));
    c = mixv(c, srgb(170, 164, 140), 0.45f * sm01(0.90f, 0.97f, slub));
    // shading between the yarns (deep interstices)
    c = c * (0.50f + 0.50f * sm01(0.0f, 0.6f, h));
    return {h, c};
}
vec4 fabricAlbedo(float u, float v) {
    Weave w = weaveAt(u, v);
    float big = cfbm(u * 3.0f, v * 3.0f, 817, 2, 3, 3);
    float mid = cfbm(u * 18.0f, v * 18.0f, 819, 3, 18, 18);       // heather clouds ~5 mm
    vec3 c = w.c * (0.90f + 0.14f * big + 0.16f * (mid - 0.5f));
    // pills: small fuzz balls (~1.2 mm, 5 texels) of lighter tangled fibre
    float pg = cvn(u * 90.0f, v * 90.0f, 823, 90, 90);
    float pill = sm01(0.80f, 0.90f, pg) * sm01(0.45f, 0.75f, cfbm(u * 6.0f, v * 6.0f, 824, 2, 6, 6));
    c = mixv(c, srgb(128, 130, 108), 0.55f * pill);
    // stray lint fibres, very sparse
    float lint = sm01(0.965f, 0.99f, cvn(u * 30.0f, v * 400.0f, 825, 30, 400));
    c = mixv(c, srgb(160, 156, 140), 0.35f * lint);
    return vec4(c.x, c.y, c.z, clampf(0.84f + 0.12f * (1.0f - w.h) + 0.04f * pill, 0.0f, 1.0f));
}
float fabricHeight(float u, float v) {
    float pill = sm01(0.80f, 0.90f, cvn(u * 90.0f, v * 90.0f, 823, 90, 90)) * sm01(0.45f, 0.75f, cfbm(u * 6.0f, v * 6.0f, 824, 2, 6, 6));
    return std::fmax(weaveAt(u, v).h, 0.9f * pill);
}

// Moulded plastic (glass-filled nylon, PP): fine stipple grain, neutral (the material
// colour sets the tint), sheen varying slightly.
constexpr float kPlasticTile = 0.08f;
vec4 plasticAlbedo(float u, float v) {
    float st = cfbm(u * 260.0f, v * 260.0f, 821, 2, 260, 260);
    float mot = cfbm(u * 5.0f, v * 5.0f, 822, 3, 5, 5);
    float wear = sm01(0.70f, 0.86f, cfbm(u * 14.0f, v * 3.0f, 826, 3, 14, 3));   // rubbed glossy patches
    float dust = sm01(0.55f, 0.80f, cfbm(u * 40.0f, v * 40.0f, 827, 2, 40, 40));
    float c = 0.95f + 0.07f * mot + 0.10f * dust;
    return vec4(c, c, c, clampf(0.42f + 0.12f * st + 0.05f * (mot - 0.5f) - 0.14f * wear + 0.12f * dust, 0.0f, 1.0f));
}
float plasticHeight(float u, float v) { return cfbm(u * 260.0f, v * 260.0f, 821, 2, 260, 260); }

// ---------------------------------------------------------------------------
// Geometry helpers.
using XF = std::function<vec3(vec3)>;

void flipWinding(MeshBuilder& b, size_t vFrom, size_t iFrom) {
    for (size_t k = iFrom; k + 2 < b.indices.size(); k += 3) std::swap(b.indices[k + 1], b.indices[k + 2]);
    for (size_t i = vFrom; i < b.vertices.size(); ++i) {
        b.vertices[i].nx = -b.vertices[i].nx;
        b.vertices[i].ny = -b.vertices[i].ny;
        b.vertices[i].nz = -b.vertices[i].nz;
    }
}

// Superellipse outline of a cushion footprint: (x, z) at angle a, with an optional
// taper (narrower on the -z or +z side).
struct Pillow {
    float hx = 0.24f, hz = 0.23f, n = 4.0f;
    float taper = 0.0f;       // relative narrowing of x at the tapered end
    float taperSide = -1.0f;  // -1: the -z end is narrower
    float seam = 0.05f;       // seam height above the base (y = 0)
    float crown = 0.02f;      // top centre above the seam
    float frontDrop = 0.0f;   // seam lower at +z (waterfall front)
    float dish = 0.0f, dishZ = 0.0f, dishX = 0.0f;
    float lean = 0.0f;        // the top sinks more on one side (worn, sat on asymmetrically)
    float slump = 0.0f;       // low-frequency irregular settling of the filling (m)
    float roll = 0.2f;        // relative width of the rolled edge
    float bulge = 0.005f;     // side band bulging outwards
    float tuck = 0.008f;      // band tucked inwards at the base
    float wrinkle = 0.0f;     // fabric wrinkles on the top (m)
    uint32_t seed = 1;
};
vec2 outline(const Pillow& P, float qx, float qz) {   // qx, qz on the unit squircle (or inside)
    float x = P.hx * qx, z = P.hz * qz;
    float side = z * P.taperSide;
    if (side > 0) x *= 1.0f - P.taper * side / P.hz;
    return {x, z};
}
// squircle point for angle a (radius 1)
vec2 squircle(float a, float n) {
    float c = std::cos(a), s = std::sin(a);
    float e = 2.0f / n;
    return {(c < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(c), e), (s < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(s), e)};
}
float seamY(const Pillow& P, float qz) { return P.seam - P.frontDrop * sm01(0.15f, 0.95f, qz); }

// Top panel of a pillow (crowned, rolled edges, dish, wrinkles), the side band down to
// the base with bulge and tuck, and optionally the piping along the seam and a flat
// bottom. Everything goes through `xf` (local -> model, may bend); `mirror` flips the
// result when xf mirrors.
void pillow(MeshBuilder& out, MeshBuilder* piping, const Pillow& P, const XF& xf, bool mirror = false, bool bottom = false,
            int nTop = 36, int nAround = 96, int nBand = 14) {
    size_t v0 = out.vertices.size(), i0 = out.indices.size();
    auto topLocal = [&](float s, float t) {   // s -> z, t -> x
        float ax = std::sin(0.5f * kPi * (2 * t - 1)), az = std::sin(0.5f * kPi * (2 * s - 1));
        float inf = std::fmax(std::fabs(ax), std::fabs(az));
        float nn = std::pow(std::pow(std::fabs(ax), P.n) + std::pow(std::fabs(az), P.n), 1.0f / P.n);
        float k = nn > 1e-6f ? inf / nn : 0.0f;
        float qx = ax * k, qz = az * k;
        vec2 xz = outline(P, qx, qz);
        float rho = inf;
        float e = clampf((rho - (1.0f - P.roll)) / P.roll, 0.0f, 1.0f);
        float rollF = std::sqrt(std::fmax(0.0f, 1.0f - e * e));
        float sy = seamY(P, qz);
        float top = P.seam + P.crown * (1.0f - 0.25f * qx * qx);
        if (P.dish > 0) top -= P.dish * std::exp(-((xz.x - P.dishX) * (xz.x - P.dishX)) / (0.11f * 0.11f) - (xz.y - P.dishZ) * (xz.y - P.dishZ) / (0.12f * 0.12f));
        top -= P.lean * qx;
        if (P.slump > 0) top -= P.slump * (cfbm(xz.x * 4.0f + 3.0f, xz.y * 4.0f, P.seed + 41, 2) - 0.5f) * 2.0f;
        // wrinkles: soft creases, strongest on the roll and near the corners
        float w = 0.0f;
        if (P.wrinkle > 0) {
            float corner = sm01(0.55f, 0.95f, std::fabs(qx)) * sm01(0.55f, 0.95f, std::fabs(qz));
            float n1 = cfbm(xz.x * 22.0f, xz.y * 7.0f, P.seed + 31, 3) - 0.5f;
            float ang = std::atan2(qz, qx);
            float n2 = cvn(ang * 26.0f, rho * 3.0f, P.seed + 32) - 0.5f;
            w = P.wrinkle * (n1 * (0.5f + e) + 1.6f * n2 * corner * e);
            if (P.dish > 0) {   // shallow radial creases where the filling was pushed out of the dish
                float dx = xz.x - P.dishX, dz = xz.y - P.dishZ, rr = std::sqrt(dx * dx + dz * dz);
                float ra = std::atan2(dz, dx);
                float cr = cvn(ra * 5.0f, rr * 3.0f, P.seed + 33) - 0.5f;
                w += P.wrinkle * 0.45f * cr * sm01(0.06f, 0.14f, rr) * (1.0f - sm01(0.20f, 0.28f, rr));
            }
        }
        float y = sy + (top - sy) * rollF + w * rollF;
        return vec3(xz.x, y, xz.y);
    };
    out.sheet(nTop, nTop, [&](float s, float t) { return xf(topLocal(s, t)); });
    // UVs from the middle row/column (no pinching on the rolled edge)
    {
        int w = nTop + 1, mid = nTop / 2;
        auto P3 = [&](int i, int j) { const auto& q = out.vertices[v0 + size_t(j) * w + i]; return vec3(q.px, q.py, q.pz); };
        for (int j = 0; j <= nTop; ++j) {
            float acc = 0;
            for (int i = mid + 1; i <= nTop; ++i) { acc += length(P3(i, j) - P3(i - 1, j)); out.vertices[v0 + size_t(j) * w + i].v = acc; }
            acc = 0;
            out.vertices[v0 + size_t(j) * w + mid].v = 0;
            for (int i = mid - 1; i >= 0; --i) { acc += length(P3(i, j) - P3(i + 1, j)); out.vertices[v0 + size_t(j) * w + i].v = -acc; }
        }
        for (int i = 0; i <= nTop; ++i) {
            float acc = 0;
            for (int j = mid + 1; j <= nTop; ++j) { acc += length(P3(i, j) - P3(i, j - 1)); out.vertices[v0 + size_t(j) * w + i].u = acc; }
            acc = 0;
            out.vertices[v0 + size_t(mid) * w + i].u = 0;
            for (int j = mid - 1; j >= 0; --j) { acc += length(P3(i, j) - P3(i, j + 1)); out.vertices[v0 + size_t(j) * w + i].u = -acc; }
        }
    }
    // side band: starts at the back centre (where the real band is sewn together)
    auto bandLocal = [&](float s, float t) {
        float a = -0.5f * kPi + 2.0f * kPi * s;
        vec2 q = squircle(a, P.n);
        vec2 b = outline(P, q.x, q.y);
        // outward normal of the outline (numerically)
        vec2 q2 = squircle(a + 1e-3f, P.n), q1 = squircle(a - 1e-3f, P.n);
        vec2 b2 = outline(P, q2.x, q2.y), b1 = outline(P, q1.x, q1.y);
        vec2 tg = {b2.x - b1.x, b2.y - b1.y};
        float tl = std::sqrt(tg.x * tg.x + tg.y * tg.y);
        vec2 nrm = {tg.y / tl, -tg.x / tl};
        float sy = seamY(P, q.y);
        float off = P.bulge * (1.0f + 0.35f * (cvn(s * 23.0f, 0.5f, P.seed + 51, 23) - 0.5f) + 0.6f * sm01(0.3f, 0.9f, q.y) * (P.frontDrop > 0 ? 1.0f : 0.0f)) * std::sin(kPi * std::fmin(t / 0.85f, 1.0f)) - P.tuck * sm01(0.6f, 1.0f, t);
        float y = sy * (1.0f - t);
        return vec3(b.x + nrm.x * off, y, b.y + nrm.y * off);
    };
    out.sheet(nAround, nBand, [&](float s, float t) { return xf(bandLocal(s, t)); });
    if (bottom) {
        // flat bottom inside the tucked outline (faces down)
        size_t bv = out.vertices.size(), bi = out.indices.size();
        float sc = 1.0f - (P.tuck + 0.001f) / std::fmin(P.hx, P.hz);
        out.sheet(nTop / 2, nTop / 2, [&](float s, float t) {
            vec3 p = topLocal(s, t);
            return xf(vec3(p.x * sc, 0.0f, p.z * sc));
        });
        flipWinding(out, bv, bi);
    }
    if (mirror) flipWinding(out, v0, i0);
    if (piping) {
        std::vector<vec3> path;
        for (int k = 0; k <= nAround; ++k) {
            float a = -0.5f * kPi + 2.0f * kPi * float(k) / float(nAround);
            vec2 q = squircle(a, P.n);
            vec2 b = outline(P, q.x, q.y);
            float r = 1.0f + 0.0022f / std::fmin(P.hx, P.hz);
            path.push_back(xf(vec3(b.x * r, seamY(P, q.y) - 0.0004f, b.y * r)));
        }
        piping->tube(path, 0.0032f, 6, false);
    }
}

// Topstitching: a row of short thread dashes on the side band, `drop` below the seam.
void stitchRow(MeshBuilder& out, const Pillow& P, const XF& xf, float drop, float pitch = 0.0048f) {
    auto at = [&](float a) {
        vec2 q = squircle(a, P.n);
        vec2 b = outline(P, q.x, q.y);
        vec2 q2 = squircle(a + 1e-3f, P.n), q1 = squircle(a - 1e-3f, P.n);
        vec2 b2 = outline(P, q2.x, q2.y), b1 = outline(P, q1.x, q1.y);
        vec2 tg = {b2.x - b1.x, b2.y - b1.y};
        float tl = std::sqrt(tg.x * tg.x + tg.y * tg.y);
        vec2 nrm = {tg.y / tl, -tg.x / tl};
        float sy = seamY(P, q.y);
        float t = clampf(drop / std::fmax(sy, 0.01f), 0.0f, 1.0f);
        float off = P.bulge * std::sin(kPi * std::fmin(t / 0.85f, 1.0f)) + 0.0004f;
        return xf(vec3(b.x + nrm.x * off, sy - drop, b.y + nrm.y * off));
    };
    const int N = 2000;
    float perim = 0.0f;
    vec3 prev = at(-0.5f * kPi);
    for (int k = 1; k <= N; ++k) {
        vec3 p = at(-0.5f * kPi + 2.0f * kPi * float(k) / float(N));
        perim += length(p - prev);
        prev = p;
    }
    int n = int(perim / pitch);
    float da = 2.0f * kPi / float(n);
    for (int k = 0; k < n; ++k) {
        float a = -0.5f * kPi + da * (float(k) + 0.2f);
        out.tube({at(a), at(a + 0.6f * da)}, 0.00055f, 3, false);
    }
}

// Swept closed section (superellipse, w across `side`, h across the other normal),
// along a path p(s); widths may vary; ends rounded over `rl` metres or capped flat.
void sweep(MeshBuilder& b, const std::function<vec3(float)>& path, const std::function<vec3(float)>& side,
           const std::function<float(float)>& wf, const std::function<float(float)>& hf, float nExp, int nu, int nv,
           float rlStart, float rlEnd) {
    // arc length
    const int M = 200;
    std::vector<float> L(M + 1, 0.0f);
    for (int i = 1; i <= M; ++i) L[i] = L[i - 1] + length(path(float(i) / M) - path(float(i - 1) / M));
    float total = L[M];
    auto frame = [&](float s, vec3& p, vec3& lat, vec3& nor, float& sc) {
        float e = 1e-3f;
        p = path(s);
        vec3 t = normalize(path(std::fmin(s + e, 1.0f)) - path(std::fmax(s - e, 0.0f)));
        vec3 sd = side(s);
        lat = normalize(sd - t * dot(sd, t));
        nor = cross(lat, t);
        float d = L[std::min(M, int(s * M + 0.5f))];
        sc = 1.0f;
        if (rlStart > 0 && d < rlStart) { float x = 1.0f - d / rlStart; sc = std::sqrt(std::fmax(0.0025f, 1.0f - x * x)); }
        if (rlEnd > 0 && total - d < rlEnd) { float x = 1.0f - (total - d) / rlEnd; sc = std::sqrt(std::fmax(0.0025f, 1.0f - x * x)); }
    };
    auto sAt = [&](float s) {   // cluster samples near rounded ends
        if (rlStart > 0 && rlEnd > 0) return 0.5f - 0.5f * std::cos(kPi * s);
        if (rlEnd > 0) return std::sin(0.5f * kPi * s);
        if (rlStart > 0) return 1.0f - std::cos(0.5f * kPi * s);
        return s;
    };
    b.sheet(nu, nv, [&](float s, float t) {
        float ss = sAt(s);
        vec3 p, lat, nor;
        float sc;
        frame(ss, p, lat, nor, sc);
        float a = 2.0f * kPi * t;
        float c = std::cos(a), sn = std::sin(a);
        float e = 2.0f / nExp;
        float lx = (c < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(c), e) * 0.5f * wf(ss) * sc;
        float ly = (sn < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(sn), e) * 0.5f * hf(ss) * sc;
        return p + lat * lx + nor * ly;
    });
    // flat caps where the ends are not rounded
    for (int end = 0; end < 2; ++end) {
        if ((end == 0 && rlStart > 0) || (end == 1 && rlEnd > 0)) continue;
        float s = end ? 1.0f : 0.0f;
        vec3 p, lat, nor;
        float sc;
        frame(s, p, lat, nor, sc);
        vec3 tn = normalize(cross(nor, lat));
        if (!end) tn = -tn;
        uint32_t c0 = uint32_t(b.vertices.size());
        b.vertices.push_back({p.x, p.y, p.z, tn.x, tn.y, tn.z, 0, 0});
        for (int k = 0; k <= nv; ++k) {
            float a = 2.0f * kPi * float(k) / float(nv);
            float c = std::cos(a), sn = std::sin(a), e = 2.0f / nExp;
            float lx = (c < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(c), e) * 0.5f * wf(s);
            float ly = (sn < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(sn), e) * 0.5f * hf(s);
            vec3 q = p + lat * lx + nor * ly;
            b.vertices.push_back({q.x, q.y, q.z, tn.x, tn.y, tn.z, lx, ly});
        }
        for (uint32_t k = 0; k < uint32_t(nv); ++k) {
            // winding so that the cap faces along tn
            vec3 A(b.vertices[c0].px, b.vertices[c0].py, b.vertices[c0].pz);
            vec3 B(b.vertices[c0 + 1 + k].px, b.vertices[c0 + 1 + k].py, b.vertices[c0 + 1 + k].pz);
            vec3 C(b.vertices[c0 + 2 + k].px, b.vertices[c0 + 2 + k].py, b.vertices[c0 + 2 + k].pz);
            if (dot(cross(B - A, C - A), tn) >= 0) b.indices.insert(b.indices.end(), {c0, c0 + 1 + k, c0 + 2 + k});
            else b.indices.insert(b.indices.end(), {c0, c0 + 2 + k, c0 + 1 + k});
        }
    }
}

std::vector<vec3> catmull(const std::vector<vec3>& c, int per) {
    std::vector<vec3> out;
    size_t n = c.size();
    for (size_t i = 0; i + 1 < n; ++i) {
        vec3 p0 = c[i > 0 ? i - 1 : i], p1 = c[i], p2 = c[i + 1], p3 = c[i + 2 < n ? i + 2 : i + 1];
        for (int k = 0; k < per; ++k) {
            float t = float(k) / float(per), t2 = t * t, t3 = t2 * t;
            out.push_back(0.5f * ((2.0f * p1) + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
        }
    }
    out.push_back(c.back());
    return out;
}
// Polyline -> path function over [0, 1] by arc length.
std::function<vec3(float)> polyPath(std::vector<vec3> pts) {
    std::vector<float> L(pts.size(), 0.0f);
    for (size_t i = 1; i < pts.size(); ++i) L[i] = L[i - 1] + length(pts[i] - pts[i - 1]);
    return [pts, L](float s) {
        float d = clampf(s, 0.0f, 1.0f) * L.back();
        size_t i = 1;
        while (i + 1 < L.size() && L[i] < d) ++i;
        float t = (d - L[i - 1]) / std::fmax(L[i] - L[i - 1], 1e-6f);
        return pts[i - 1] * (1 - t) + pts[i] * t;
    };
}

mat4 basis(vec3 cx, vec3 cy, vec3 cz, vec3 t) {
    mat4 m = mat4::identity();
    m.c[0] = vec4(cx, 0);
    m.c[1] = vec4(cy, 0);
    m.c[2] = vec4(cz, 0);
    m.c[3] = vec4(t, 1);
    return m;
}

}  // namespace

D3_MODEL(desk_chair, "Upholstered task chair: moss wool seat and back, five-star base on castors", 0.66f, 1.08f, 0.68f) {
    using namespace showcase;
    // ---- textures and materials ----
    int fabTex = m.texture("desk_chair/weave", fabricAlbedo, fabricHeight, 0.55f);
    int plaTex = m.texture("desk_chair/stipple", plasticAlbedo, plasticHeight, 0.022f);
    auto texMat = [&](const char* name, int tex, vec3 tint, float tile) {
        Material o;
        o.name = name;
        o.albedo = tint;
        o.albedoTexture = tex;
        o.normalTexture = tex;
        o.uvScaleU = o.uvScaleV = 1.0f / tile;
        return m.material(o);
    };
    auto plain = [&](const char* name, vec3 albedo, float rough, float metal = 0.0f) {
        Material o;
        o.name = name;
        o.albedo = albedo;
        o.roughness = rough;
        o.metallic = metal;
        return m.material(o);
    };
    uint32_t fabSeat = texMat("desk_chair/fabric-seat", fabTex, vec3(0.95f, 0.95f, 0.94f), kFabricTile);
    uint32_t fabBack = texMat("desk_chair/fabric-back", fabTex, vec3(1.0f), kFabricTile);
    uint32_t nylon = texMat("desk_chair/nylon", plaTex, srgb(54, 54, 55), kPlasticTile);
    uint32_t wheelM = texMat("desk_chair/wheel", plaTex, srgb(60, 60, 61), kPlasticTile);
    uint32_t paint = plain("desk_chair/steel", srgb(44, 44, 46), 0.52f);
    uint32_t chrome = plain("desk_chair/chrome", vec3(0.62f, 0.62f, 0.63f), 0.10f, 1.0f);
    uint32_t pu = plain("desk_chair/pu", srgb(42, 42, 42), 0.66f);

    // ---- seat ----
    const float seatY = 0.392f, seatZ = 0.02f;
    Pillow seat;
    seat.hx = 0.243f; seat.hz = 0.232f; seat.n = 4.2f;
    seat.taper = 0.09f; seat.taperSide = -1.0f;
    seat.seam = 0.050f; seat.crown = 0.020f; seat.frontDrop = 0.020f;
    seat.dish = 0.011f; seat.dishZ = -0.05f; seat.dishX = 0.012f;
    seat.lean = 0.0015f; seat.slump = 0.0025f;
    seat.roll = 0.20f; seat.bulge = 0.006f; seat.tuck = 0.010f;
    seat.wrinkle = 0.0034f; seat.seed = 100;
    XF seatXF = [&](vec3 p) { return vec3(p.x, p.y + seatY, p.z + seatZ); };
    MeshBuilder pipe;
    pillow(m.b, &pipe, seat, seatXF, false, false, 36, 104, 11);
    m.b.append(pipe);
    stitchRow(m.b, seat, seatXF, 0.0075f);
    // vertical seam where the band is sewn together at the back
    m.b.tube({seatXF(vec3(0.0f, seat.seam - 0.004f, -seat.hz - seat.bulge * 0.8f)), seatXF(vec3(0.0f, 0.012f, -seat.hz - seat.bulge * 0.6f))}, 0.0012f, 6, true);
    m.emit(fabSeat);
    pipe = MeshBuilder();

    // ---- back ----
    const float Rb = 0.62f, tilt = 11.0f * kDegToRad;
    const vec3 backBase(0.0f, 0.835f, -0.315f);
    // local: x across, y depth towards the sitter, z = -height (keeps it right-handed)
    XF backXF = [=](vec3 p) {
        float h = -p.z;
        float phi = p.x / Rb;
        float X = (Rb - p.y) * std::sin(phi);
        float depth = Rb - (Rb - p.y) * std::cos(phi);
        depth += 0.018f * std::exp(-((h + 0.09f) / 0.11f) * ((h + 0.09f) / 0.11f));
        float hu = std::fmax(0.0f, h / 0.24f);
        depth -= 0.020f * hu * hu;
        return backBase + vec3(X, h * std::cos(tilt) + depth * std::sin(tilt), -h * std::sin(tilt) + depth * std::cos(tilt));
    };
    Pillow back;
    back.hx = 0.226f; back.hz = 0.240f; back.n = 4.6f;
    back.taper = 0.08f; back.taperSide = 1.0f;   // +z = bottom of the back: narrower at the lumbar end
    back.seam = 0.044f; back.crown = 0.018f;
    back.roll = 0.20f; back.bulge = 0.005f; back.tuck = 0.008f;
    back.wrinkle = 0.0022f; back.slump = 0.0018f;
    back.dish = 0.004f; back.dishZ = 0.06f; back.dishX = -0.01f;   // shoulder blades pressed the lumbar zone in a little
    back.seed = 200;
    pillow(m.b, &pipe, back, backXF, false, false, 34, 104, 10);
    m.b.append(pipe);
    stitchRow(m.b, back, backXF, 0.0070f);
    m.emit(fabBack);

    // ---- plastic shells (seat pan, back cover), base, castor hoods, arm supports ----
    {
        // seat pan under the cushion
        Pillow pan;
        pan.hx = seat.hx + 0.002f; pan.hz = seat.hz + 0.002f; pan.n = seat.n;
        pan.taper = seat.taper; pan.taperSide = seat.taperSide;
        pan.seam = 0.010f; pan.crown = 0.003f; pan.roll = 0.035f; pan.bulge = 0.0f; pan.tuck = 0.004f;
        XF panXF = [&](vec3 p) { return vec3(p.x, seatY + 0.006f - p.y, p.z + seatZ); };
        pillow(m.b, nullptr, pan, panXF, true, true, 20, 72, 6);
        // back cover
        Pillow cov;
        cov.hx = back.hx + 0.003f; cov.hz = back.hz + 0.003f; cov.n = back.n;
        cov.taper = back.taper; cov.taperSide = back.taperSide;
        cov.seam = 0.016f; cov.crown = 0.010f; cov.roll = 0.10f; cov.bulge = 0.0f; cov.tuck = 0.004f;
        XF covXF = [=](vec3 p) { return backXF(vec3(p.x, 0.007f - p.y, p.z)); };
        pillow(m.b, nullptr, cov, covXF, true, false, 22, 80, 6);
        // spine housing on the back of the cover (the spine ends inside it)
        Pillow hs;
        hs.hx = 0.046f; hs.hz = 0.080f; hs.n = 3.0f;
        hs.seam = 0.012f; hs.crown = 0.005f; hs.roll = 0.35f; hs.bulge = 0.0f; hs.tuck = 0.002f;
        XF hsXF = [=](vec3 p) { return backXF(vec3(p.x, -0.012f - p.y, p.z + 0.085f)); };
        pillow(m.b, nullptr, hs, hsXF, true, false, 12, 40, 4);
    }
    // five-star base
    const float tipR = 0.290f;
    float swivel[5];
    for (int k = 0; k < 5; ++k) swivel[k] = m.rng.range(0.0f, 360.0f);
    for (int k = 0; k < 5; ++k) {
        float a = (-90.0f + 72.0f * float(k)) * kDegToRad;
        vec3 dir(std::cos(a), 0.0f, std::sin(a));
        auto yTop = [](float r) { return 0.142f - 0.024f * std::pow(clampf((r - 0.04f) / 0.27f, 0.0f, 1.0f), 1.2f); };
        auto yBot = [](float r) { return 0.098f - 0.010f * clampf((r - 0.04f) / 0.27f, 0.0f, 1.0f); };
        sweep(m.b,
              [=](float s) { float r = 0.03f + s * (tipR + 0.024f - 0.03f); return dir * r + vec3(0, 0.5f * (yTop(r) + yBot(r)), 0); },
              [=](float) { return vec3(-dir.z, 0.0f, dir.x); },
              [=](float s) { return 0.058f - 0.018f * s; },
              [=](float s) { float r = 0.03f + s * (tipR + 0.024f - 0.03f); return yTop(r) - yBot(r); },
              4.5f, 22, 16, 0.0f, 0.020f);
        // castor socket boss under the tip
        m.b.lathe(dir * tipR + vec3(0, 0.071f, 0), {{0.0f, 0.0f}, {0.0115f, 0.0f}, {0.0130f, 0.002f}, {0.0130f, 0.019f}, {0.0f, 0.019f}}, 20);
    }
    // hub
    m.b.lathe({0, 0, 0}, {{0.0f, 0.085f}, {0.036f, 0.085f}, {0.044f, 0.091f}, {0.048f, 0.101f}, {0.048f, 0.134f}, {0.044f, 0.146f}, {0.034f, 0.151f}, {0.0f, 0.151f}}, 40);
    // telescopic shroud: three stages with lips
    {
        const float y0 = 0.148f;
        const float st[3][3] = {{0.0310f, y0, y0 + 0.045f}, {0.0285f, y0 + 0.043f, y0 + 0.083f}, {0.0262f, y0 + 0.081f, y0 + 0.115f}};
        for (const auto& s : st)
            m.b.lathe({0, 0, 0}, {{s[0] - 0.003f, s[1]}, {s[0], s[1] + 0.002f}, {s[0], s[2] - 0.004f}, {s[0] + 0.0012f, s[2] - 0.0025f}, {s[0] + 0.0012f, s[2] - 0.0008f}, {s[0] - 0.0015f, s[2]}, {0.0f, s[2]}}, 28, true, true);
    }
    // castors: hood (swept arc over both wheels) and the central body
    for (int k = 0; k < 5; ++k) {
        float a = (-90.0f + 72.0f * float(k)) * kDegToRad;
        vec3 at = vec3(std::cos(a), 0.0f, std::sin(a)) * tipR;
        float sw = swivel[k] * kDegToRad;
        vec3 fwd(std::cos(sw), 0, std::sin(sw)), ax(-std::sin(sw), 0, std::cos(sw));
        vec3 axle = at - fwd * 0.024f + vec3(0, 0.0255f, 0);
        sweep(m.b,
              [=](float s) { float t = (0.02f + 0.96f * s) * kPi; return axle + fwd * (0.0292f * std::cos(t)) + vec3(0, 0.0292f * std::sin(t), 0); },
              [=](float) { return ax; },
              [](float) { return 0.047f; }, [](float) { return 0.0045f; }, 6.0f, 14, 8, 0.0f, 0.0f);
        // body: from the stem down to the axle, between the wheels
        MeshBuilder body;
        body.roundedBox({-0.006f, -0.004f, -0.016f}, {0.006f, 0.040f, 0.012f}, 0.004f, 1);
        body.transform(basis(ax, vec3(0, 1, 0), fwd * -1.0f + vec3(0, 0, 0), axle + fwd * 0.010f + vec3(0, 0.012f, 0)));
        m.b.append(body);
        // stem collar
        m.b.lathe(at + vec3(0, 0.050f, 0), {{0.0f, 0.0f}, {0.0105f, 0.0f}, {0.0108f, 0.020f}, {0.0f, 0.022f}}, 20);
    }
    // arm supports (one-piece L: under the seat, then up) and pad plates
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        float sx = float(sgn);
        std::vector<vec3> ctrl = {{sx * 0.07f, 0.360f, seatZ}, {sx * 0.20f, 0.360f, seatZ}, {sx * 0.245f, 0.364f, seatZ},
                                  {sx * 0.268f, 0.392f, seatZ}, {sx * 0.272f, 0.45f, seatZ}, {sx * 0.272f, 0.628f, seatZ}};
        auto path = polyPath(catmull(ctrl, 8));
        sweep(m.b, path, [](float) { return vec3(0, 0, 1); },
              [](float s) { return 0.050f - 0.010f * s; }, [](float) { return 0.016f; }, 3.5f, 36, 12, 0.0f, 0.0f);
        m.b.roundedBox({sx * 0.272f - 0.030f, 0.626f, seatZ - 0.105f}, {sx * 0.272f + 0.030f, 0.636f, seatZ + 0.105f}, 0.004f, 2);
    }
    m.emit(nylon);

    // ---- castor wheels ----
    for (int k = 0; k < 5; ++k) {
        float a = (-90.0f + 72.0f * float(k)) * kDegToRad;
        vec3 at = vec3(std::cos(a), 0.0f, std::sin(a)) * tipR;
        float sw = swivel[k] * kDegToRad;
        vec3 fwd(std::cos(sw), 0, std::sin(sw)), ax(-std::sin(sw), 0, std::cos(sw));
        vec3 axle = at - fwd * 0.024f + vec3(0, 0.0255f, 0);
        for (int w = -1; w <= 1; w += 2) {
            MeshBuilder wh;
            wh.lathe({0, 0, 0}, {{0.0060f, 0.0f}, {0.0170f, 0.0f}, {0.0215f, 0.0012f}, {0.0243f, 0.0040f}, {0.0255f, 0.0080f},
                                 {0.0243f, 0.0120f}, {0.0215f, 0.0148f}, {0.0170f, 0.0160f}, {0.0060f, 0.0160f}}, 24);
            // lathe axis (y) -> axle direction; wheel from 6.5 mm to 22.5 mm off the centre plane
            wh.transform(basis(fwd, ax * float(w), cross(fwd, ax * float(w)), axle + ax * (float(w) * 0.0065f)));
            m.b.append(wh);
        }
    }
    m.emit(wheelM);

    // ---- steel: mechanism, spine, height lever ----
    {
        // top plate and body (sloping front)
        m.b.roundedBox({-0.125f, 0.378f, seatZ - 0.115f}, {0.125f, 0.385f, seatZ + 0.150f}, 0.003f, 2);
        MeshBuilder body;
        body.roundedBox({-0.095f, 0.330f, seatZ - 0.090f}, {0.095f, 0.379f, seatZ + 0.125f}, 0.008f, 3);
        m.b.append(body);
        // gas spring socket under the mechanism
        m.b.lathe({0, 0, 0}, {{0.0f, 0.292f}, {0.019f, 0.292f}, {0.0225f, 0.296f}, {0.0235f, 0.331f}, {0.0f, 0.331f}}, 28);
        // back spine: from the mechanism down-back, then up behind the back cover
        std::vector<vec3> ctrl;
        ctrl.push_back({0.0f, 0.352f, seatZ - 0.05f});
        ctrl.push_back({0.0f, 0.345f, seatZ - 0.16f});
        ctrl.push_back({0.0f, 0.352f, seatZ - 0.27f});
        for (int i = 0; i <= 4; ++i) {
            float h = -0.25f + 0.05f * float(i);   // up the back, behind the cover
            vec3 p = backXF(vec3(0.0f, -0.025f, -h));
            if (i == 0) p = p + vec3(0, -0.02f, -0.008f);
            ctrl.push_back(p);
        }
        auto path = polyPath(catmull(ctrl, 8));
        sweep(m.b, path, [](float) { return vec3(1, 0, 0); },
              [](float s) { return 0.066f - 0.012f * s; }, [](float) { return 0.012f; }, 4.0f, 48, 12, 0.0f, 0.0f);
        // height lever on the sitter's right (-X) with a flat paddle
        m.b.tube({{-0.090f, 0.352f, seatZ + 0.07f}, {-0.15f, 0.352f, seatZ + 0.08f}, {-0.19f, 0.358f, seatZ + 0.09f}}, 0.0035f, 10, true);
        m.emit(paint);
        // paddle (plastic) and the tension knob under the front
        m.b.roundedBox({-0.235f, 0.350f, seatZ + 0.070f}, {-0.180f, 0.364f, seatZ + 0.112f}, 0.006f, 3);
        {
            std::vector<vec2> kp;
            const int R = 24;
            for (int i = 0; i <= 8; ++i) {
                float t = float(i) / 8.0f;
                kp.push_back({0.026f - 0.004f * t * t, 0.002f + 0.024f * t});
            }
            kp.insert(kp.begin(), {0.0f, 0.0f});
            kp.insert(kp.begin() + 1, {0.022f, 0.0f});
            kp.push_back({0.018f, 0.0285f});
            kp.push_back({0.0f, 0.029f});
            MeshBuilder knob;
            knob.lathe({0, 0, 0}, kp, R);
            // grip flutes: displace the rim radially (12 soft lobes)
            for (auto& v : knob.vertices) {
                float r = std::sqrt(v.px * v.px + v.pz * v.pz);
                if (r > 0.015f && v.py > 0.003f && v.py < 0.026f) {
                    float a = std::atan2(v.pz, v.px);
                    float k = 1.0f - 0.07f * (0.5f + 0.5f * std::cos(12.0f * a));
                    v.px *= k;
                    v.pz *= k;
                }
            }
            knob.transform(translate({0.0f, 0.332f, seatZ + 0.080f}) * rotX(180.0f));
            m.b.append(knob);
        }
        m.emit(nylon);
        // chrome piston between the shroud and the socket
        m.b.lathe({0, 0, 0}, {{0.0140f, 0.250f}, {0.0140f, 0.294f}}, 28, false, false);
        m.emit(chrome);
    }

    // ---- arm pads (soft PU) ----
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        float sx = float(sgn);
        Pillow pad;
        pad.hx = 0.040f; pad.hz = 0.125f; pad.n = 3.2f;
        pad.taper = 0.10f; pad.taperSide = -1.0f;
        pad.seam = 0.016f; pad.crown = 0.007f; pad.roll = 0.45f; pad.bulge = 0.001f; pad.tuck = 0.004f;
        XF padXF = [=](vec3 p) { return vec3(p.x + sx * 0.272f, p.y + 0.634f, p.z + seatZ + 0.01f); };
        pillow(m.b, nullptr, pad, padXF, false, true, 16, 48, 6);
    }
    m.emit(pu);

    // ---- small hardware and signs of use ----
    {
        // frame on the back cover: origin, x across, y down the back, n outwards
        auto backFrame = [&](float lx, float ly, float h) {
            vec3 o = backXF(vec3(lx, ly, -h));
            vec3 ex = normalize(backXF(vec3(lx + 0.01f, ly, -h)) - o);
            vec3 ey = normalize(backXF(vec3(lx, ly, -h + 0.01f)) - o);
            vec3 nz = normalize(cross(ex, ey));
            if (dot(nz, backXF(vec3(lx, ly - 0.01f, -h)) - o) < 0) nz = nz * -1.0f;
            return basis(ex, ey, nz, o);
        };
        // seat pan screws (seen from below) and the screws holding the cover to the spine housing
        for (int k = 0; k < 6; ++k) {
            float x = (k & 1 ? 1.0f : -1.0f) * 0.19f, z = seatZ + (k / 2 == 0 ? -0.16f : k / 2 == 1 ? 0.0f : 0.16f);
            m.b.lathe({x, 0.3832f, z}, {{0.0f, 0.0f}, {0.0042f, 0.0005f}, {0.0042f, 0.0016f}, {0.0f, 0.0016f}}, 12, true, false);
        }
        for (int k = 0; k < 2; ++k) {
            MeshBuilder sc;
            sc.lathe({0, 0, 0}, {{0.0f, 0.0018f}, {0.0040f, 0.0012f}, {0.0042f, 0.0f}, {0.0f, 0.0f}}, 12, true, false);
            sc.transform(backFrame(0.0f, -0.020f, -0.04f - 0.11f * float(k)) * translate({0, 0, -0.0008f}) * rotX(90.0f));
            m.b.append(sc);
        }
        // tilt-lock lever on the left of the mechanism
        m.b.tube({{0.095f, 0.345f, seatZ + 0.02f}, {0.14f, 0.346f, seatZ + 0.03f}, {0.175f, 0.352f, seatZ + 0.045f}}, 0.0032f, 10, true);
        m.emit(paint);
        // lever knob, arm-height buttons
        m.b.sphere({0.178f, 0.353f, seatZ + 0.047f}, 0.0085f, 14, 10);
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            float sx = float(sgn);
            m.b.roundedBox({sx * 0.272f - 0.0055f, 0.545f, seatZ + 0.0185f}, {sx * 0.272f + 0.0055f, 0.578f, seatZ + 0.0245f}, 0.0025f, 2);
        }
        m.emit(pu);
        // axle caps on the castor wheels and a blank moulded badge on the back cover
        for (int k = 0; k < 5; ++k) {
            float a = (-90.0f + 72.0f * float(k)) * kDegToRad;
            vec3 at = vec3(std::cos(a), 0.0f, std::sin(a)) * tipR;
            float sw = swivel[k] * kDegToRad;
            vec3 fwd(std::cos(sw), 0, std::sin(sw)), ax(-std::sin(sw), 0, std::cos(sw));
            vec3 axle = at - fwd * 0.024f + vec3(0, 0.0255f, 0);
            for (int w = -1; w <= 1; w += 2) {
                MeshBuilder cap;
                cap.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0075f, 0.0f}, {0.0080f, 0.0006f}, {0.0070f, 0.0012f}, {0.0f, 0.0014f}}, 18, false, true);
                cap.transform(basis(fwd, ax * float(w), cross(fwd, ax * float(w)), axle + ax * (float(w) * 0.0221f)));
                m.b.append(cap);
            }
        }
        m.emit(chrome);
        Material bd;
        bd.name = "desk_chair/badge";
        bd.albedo = srgb(92, 92, 90);
        bd.roughness = 0.32f;
        bd.metallic = 0.0f;
        uint32_t badge = m.material(bd);
        {
            MeshBuilder b;
            b.roundedBox({-0.026f, -0.008f, -0.0005f}, {0.026f, 0.008f, 0.0010f}, 0.0009f, 2);
            b.transform(backFrame(0.0f, -0.0195f, 0.17f));
            m.b.append(b);
        }
        // grey grip band on the gas-lift's top shroud stage
        m.b.lathe({0, 0, 0}, {{0.0276f, 0.235f}, {0.0276f, 0.251f}}, 28, false, false);
        m.emit(badge);

        // a dark red hair tie slipped over the right arm upright, hanging askew
        Material el;
        el.name = "desk_chair/elastic";
        el.albedo = srgb(96, 30, 38);
        el.roughness = 0.75f;
        uint32_t elastic = m.material(el);
        {
            std::vector<vec3> loop;
            const float cxh = -0.272f, cyh = 0.505f;
            for (int k = 0; k <= 40; ++k) {
                float a = 2.0f * kPi * float(k) / 40.0f;
                float x = cxh + 0.0108f * std::cos(a), z = seatZ + 0.0225f * std::sin(a);
                float y = cyh + 0.006f * std::cos(a) - 0.010f * std::fmax(0.0f, -std::sin(a)) * 0.3f;
                loop.push_back({x, y, z});
            }
            m.b.tube(loop, 0.0027f, 8, false);
        }
        m.emit(elastic);
        // care tag sewn into the seat's back seam, hanging down
        Material tg;
        tg.name = "desk_chair/tag";
        tg.albedo = srgb(214, 210, 198);
        tg.roughness = 0.55f;
        tg.transmission = 0.35f;
        uint32_t tag = m.material(tg);
        m.b.sheet(4, 8, [&](float s, float t) {
            float x = 0.035f + 0.028f * s;
            float y = seatY + 0.010f - 0.050f * t;
            float z = seatZ - seat.hz - 0.012f - 0.006f * t * t + 0.002f * std::sin(3.0f * s);
            return vec3(x + 0.004f * t, y, z);
        });
        m.emit(tag, true);
    }
}
