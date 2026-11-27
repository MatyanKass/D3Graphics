// Bedding for bed_frame (same frame: length along X, head at +X, room side +Z, origin
// on the floor at the centre of the bed): washed-linen fitted sheet with corner tension
// creases, two linen pillows with Oxford flanges (one leaning on the headboard, one in
// front of it, turned and dented), an oatmeal linen duvet laid over the bed, turned back
// at a slant near the head and hanging over the room side in gravity folds, and a
// terracotta waffle-knit throw folded in four across the foot.
// The draped layers share one cross-section model (support plane + bend radius at the
// mattress edge), so every layer sits on the one below it without intersecting.
#include <algorithm>
#include <functional>
#include <vector>

#include "model.h"

namespace {
using namespace showcase;

float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float fractf(float x) { return x - std::floor(x); }

// Tileable value noise with separate periods per axis.
float h01(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(y) * 0xd8163841u ^ (s + 1u) * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x85ebca6bu;
    h ^= h >> 16;
    h *= 0xc2b2ae35u;
    h ^= h >> 15;
    return float(h & 0xffffffu) / 16777215.0f;
}
float vn(float x, float y, int px, int py, uint32_t s) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - float(xi), fy = y - float(yi);
    auto wx = [&](int a) { return px > 0 ? ((a % px) + px) % px : a; };
    auto wy = [&](int a) { return py > 0 ? ((a % py) + py) % py : a; };
    float a = h01(wx(xi), wy(yi), s), b = h01(wx(xi + 1), wy(yi), s);
    float c = h01(wx(xi), wy(yi + 1), s), d = h01(wx(xi + 1), wy(yi + 1), s);
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
}
float fbmT(float x, float y, int px, int py, uint32_t s, int oct) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        sum += amp * vn(x, y, px, py, s + uint32_t(i) * 31u);
        norm += amp;
        x *= 2; y *= 2; px *= 2; py *= 2; amp *= 0.5f;
    }
    return sum / norm;
}
// 1D layered noise in [0,1] (not tiled), for folds
float n1(float x, uint32_t s) { return noise2(x, 0.37f, s, 0); }

// ---------------------------------------------------------------------------------
// Textures
// Washed linen, tile 0.25 m: slubby warp and weft threads (thickness varies along the
// thread), a faint 1 mm weave, cloudy tone and the fine crumple linen keeps after
// washing (in the normal map). Neutral: the material colour tints it.
float linenSlubs(float u, float v) {
    float wa = vn(u * 200.0f, v * 6.0f, 200, 6, 31);
    float wb = vn(u * 6.0f, v * 200.0f, 6, 200, 32);
    return 0.5f * (sstep(0.62f, 0.92f, wa) + sstep(0.62f, 0.92f, wb));
}
float linenCrumple(float u, float v) {
    float a = fbmT(u * 5.0f, v * 5.0f, 5, 5, 35, 4);
    float r = 1.0f - std::fabs(2.0f * a - 1.0f);
    float b = fbmT(u * 11.0f, v * 11.0f, 11, 11, 36, 3);
    float r2 = 1.0f - std::fabs(2.0f * b - 1.0f);
    return 0.65f * r * r * r + 0.35f * r2 * r2;
}
vec4 linenTex(float u, float v) {
    float sl = linenSlubs(u, v);
    float weave = vn(u * 256.0f, v * 256.0f, 256, 256, 33);
    float mott = fbmT(u * 3.0f, v * 3.0f, 3, 3, 34, 3);
    float cr = linenCrumple(u, v);
    float c = 0.90f + 0.05f * sl + 0.03f * (weave - 0.5f) + 0.05f * (mott - 0.5f) - 0.03f * cr;
    float rough = 0.90f + 0.04f * (weave - 0.5f) - 0.03f * sl;
    return vec4(c, c * 0.995f, c * 0.985f, rough);
}
float linenHeight(float u, float v) {
    return 0.45f * linenCrumple(u, v) + 0.25f * linenSlubs(u, v) + 0.12f * vn(u * 256.0f, v * 256.0f, 256, 256, 33);
}

// Waffle knit, tile 0.20 m: 1 cm cells with sunk pockets, cell walls wander a little
// (hand made), soft yarn fuzz.
float waffleH(float u, float v) {
    float ju = 0.10f * (fbmT(u * 4.0f, v * 4.0f, 4, 4, 51, 2) - 0.5f);
    float jv = 0.10f * (fbmT(u * 4.0f, v * 4.0f, 4, 4, 52, 2) - 0.5f);
    float cu = u * 20.0f + ju * 3.0f, cv = v * 20.0f + jv * 3.0f;
    float fx = fractf(cu), fy = fractf(cv);
    float px = sstep(0.08f, 0.42f, fx) * sstep(0.08f, 0.42f, 1.0f - fx);
    float py = sstep(0.08f, 0.42f, fy) * sstep(0.08f, 0.42f, 1.0f - fy);
    float pocket = px * py;
    float yarn = vn(u * 160.0f, v * 160.0f, 160, 160, 53);
    return 0.9f - 0.65f * pocket + 0.12f * (yarn - 0.5f);
}
vec4 waffleTex(float u, float v) {
    float h = waffleH(u, v);
    float fuzz = vn(u * 220.0f, v * 220.0f, 220, 220, 54);
    float tone = fbmT(u * 2.0f, v * 2.0f, 2, 2, 55, 3);
    float c = (0.70f + 0.30f * h) * (0.95f + 0.08f * (tone - 0.5f)) + 0.04f * (fuzz - 0.5f);
    return vec4(c, c * 0.99f, c * 0.98f, 0.95f);
}

// ---------------------------------------------------------------------------------
// Mesh helpers
using SurfFn = std::function<vec3(float, float)>;
// Grid over (u, v) samples; UV from `uv` (or the samples), normal from central
// differences, flipped with `flip`.
void grid(MeshBuilder& b, const std::vector<float>& us, const std::vector<float>& vs, const SurfFn& f, bool flip,
          const std::function<vec2(float, float)>& uv = nullptr) {
    uint32_t base = uint32_t(b.vertices.size());
    const float e = 4e-4f;
    for (float v : vs)
        for (float u : us) {
            vec3 p = f(u, v);
            vec3 du = f(u + e, v) - f(u - e, v);
            vec3 dv = f(u, v + e) - f(u, v - e);
            vec3 n = normalize(cross(du, dv));
            if (flip) n = -n;
            vec2 t = uv ? uv(u, v) : vec2{u, v};
            b.vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, t.x, t.y});
        }
    uint32_t nu = uint32_t(us.size());
    for (uint32_t j = 0; j + 1 < vs.size(); ++j)
        for (uint32_t i = 0; i + 1 < nu; ++i) {
            uint32_t a = base + j * nu + i, bb = a + 1, c = a + nu, d = c + 1;
            if (!flip) b.indices.insert(b.indices.end(), {a, bb, d, a, d, c});
            else b.indices.insert(b.indices.end(), {a, d, bb, a, c, d});
        }
}
void recomputeNormals(MeshBuilder& b, size_t v0, size_t i0) {
    for (size_t i = v0; i < b.vertices.size(); ++i) b.vertices[i].nx = b.vertices[i].ny = b.vertices[i].nz = 0;
    for (size_t i = i0; i + 2 < b.indices.size(); i += 3) {
        d3::gfx::Vertex &A = b.vertices[b.indices[i]], &B = b.vertices[b.indices[i + 1]], &C = b.vertices[b.indices[i + 2]];
        vec3 n = cross(vec3(B.px - A.px, B.py - A.py, B.pz - A.pz), vec3(C.px - A.px, C.py - A.py, C.pz - A.pz));
        for (d3::gfx::Vertex* V : {&A, &B, &C}) { V->nx += n.x; V->ny += n.y; V->nz += n.z; }
    }
    for (size_t i = v0; i < b.vertices.size(); ++i) {
        vec3 n = normalize(vec3(b.vertices[i].nx, b.vertices[i].ny, b.vertices[i].nz));
        b.vertices[i].nx = n.x; b.vertices[i].ny = n.y; b.vertices[i].nz = n.z;
    }
}
std::vector<float> uni(float a, float b, float step) {
    int n = std::max(1, int(std::ceil((b - a) / step)));
    std::vector<float> r;
    for (int i = 0; i <= n; ++i) r.push_back(a + (b - a) * float(i) / float(n));
    return r;
}
std::vector<float> cat(std::initializer_list<std::vector<float>> parts) {
    std::vector<float> r;
    for (const auto& p : parts)
        for (float x : p)
            if (r.empty() || x > r.back() + 1e-5f) r.push_back(x);
    return r;
}

// ---------------------------------------------------------------------------------
// Bed layout (matches bed_frame)
constexpr float kMatTop = 0.500f;    // mattress top at the edges (3 mm crown in the middle)
constexpr float kSup = 0.512f;       // support plane under the duvet and the throw
constexpr float kEdgeZ = 0.456f;     // long edges of the made mattress
constexpr float kR = 0.034f;         // radius the duvet bends round at the edge
constexpr float kHead = 1.008f;      // front of the headboard (pillows press on it)
constexpr float kPillowFloor = 0.509f;

struct Drape { float z, y, t; };
// Cross-section of a draped layer. Z = flat cross coordinate, e = height of the point
// above the support along the normal, em = mid-layer height that sets the bend.
Drape drape(float Z, float e, float em) {
    float zc, sg, beta;
    if (Z > kEdgeZ) { zc = kEdgeZ; sg = 1.0f; beta = 84.0f * kDegToRad; }
    else if (Z < -kEdgeZ) { zc = -kEdgeZ; sg = -1.0f; beta = 80.0f * kDegToRad; }
    else return {Z, kSup + e, 0.0f};
    float u = (Z - zc) * sg, Rm = kR + em, th = u / Rm, cy = kSup - kR;
    if (th <= beta) return {zc + sg * std::sin(th) * (kR + e), cy + std::cos(th) * (kR + e), 0.0f};
    float t = u - Rm * beta, s = std::sin(beta), c = std::cos(beta);
    return {zc + sg * (s * (kR + e) + c * t), cy + c * (kR + e) - s * t, t};
}
// Gravity folds of the hanging part: deeper further down, layered periods. Signed
// (outward positive); only outward while the cloth passes the side rail.
float hangFold(float x, float t) {
    float A = 0.050f * sstep(0.0f, 0.30f, t) * (0.25f + 0.95f * n1(x * 2.1f + 11.0f, 64));
    // domain-warped phase: fold spacing wanders between ~12 and ~28 cm
    float ph = x * 3.4f + 2.4f * fbm2(x * 1.3f, 0.3f, 61, 3, 0) + 0.30f * t;
    float g = 0.8f * std::sin(2.0f * kPi * ph) + 0.2f * std::sin(2.0f * kPi * (ph * 1.9f + 0.8f * n1(x * 2.6f, 62)));
    g = g > 0 ? std::pow(g, 0.8f) : -std::pow(-g, 1.25f);  // full rounded ridges, narrower valleys
    return std::fmax(A * g + 0.012f * sstep(0.0f, 0.3f, t), -0.055f * sstep(0.27f, 0.36f, t));
}
// folds take up length, so the hem rides up where the cloth swings out or in
float hangLift(float disp) { return 0.35f * std::fabs(disp); }

// ---- duvet: 1.40 x 2.00 m, laid from the foot, turned back along a slanted line ----
constexpr float dL = 2.00f, dW = 1.40f, dX0 = -0.972f, dZ0 = -0.512f;
constexpr float h0 = 0.032f;                 // nominal thickness (loft)
constexpr float rf = h0 * 0.5f + 0.0025f;    // radius of the turn-back
constexpr float aF0 = 1.192f, kF = 0.105f;   // fold line: a = aF0 + kF * b
const float kFn = std::sqrt(1.0f + kF * kF);
const vec2 kN = {1.0f / kFn, -kF / kFn};     // fold normal in (a, b), towards the head
float foldS(float a, float b) { return (a - kF * b - aF0) / kFn; }

// throw band along X (needed to compress the duvet under it)
constexpr float tXa = -0.968f, tD = 0.415f;
float underThrow(float x) { return sstep(tXa - 0.03f, tXa + 0.03f, x) * (1.0f - sstep(tXa + tD - 0.02f, tXa + tD + 0.05f, x)); }

float duvetLoft(float a, float b) {
    float de = std::fmin(std::fmin(a, dL - a), std::fmin(b, dW - b));
    float x = dX0 + a;
    float th = underThrow(x);
    float lump = fbm2(a * 2.2f + 3.0f, b * 2.2f, 71, 3, 0);
    float h = h0 * (0.72f + 0.6f * lump);
    float cr = fbm2(a * 5.5f, b * 5.5f, 72, 3, 0);
    float ridge = 1.0f - std::fabs(2.0f * cr - 1.0f);
    float cr2 = fbm2(a * 11.0f + 5.0f, b * 9.0f, 73, 2, 0);
    float ridge2 = 1.0f - std::fabs(2.0f * cr2 - 1.0f);
    h += (0.0032f * std::pow(ridge, 5.0f) + 0.0012f * std::pow(ridge2, 4.0f)) * (1.0f - 0.8f * th);
    // a few long soft ridges where the duvet was pulled straight
    auto ridgeLine = [&](float a0, float b0, float a1, float b1, float hgt, float wid) {
        float vx = a1 - a0, vy = b1 - b0, l2 = vx * vx + vy * vy;
        float k = clampf(((a - a0) * vx + (b - b0) * vy) / l2, 0.0f, 1.0f);
        float dx = a - a0 - vx * k, dy = b - b0 - vy * k;
        float taper = std::sin(kPi * k);
        return hgt * taper * std::exp(-(dx * dx + dy * dy) / (wid * wid));
    };
    h += ridgeLine(0.30f, 0.20f, 0.95f, 0.78f, 0.009f, 0.035f) + ridgeLine(0.62f, 0.45f, 1.10f, 0.92f, 0.006f, 0.028f) +
         ridgeLine(0.12f, 0.62f, 0.55f, 0.95f, 0.007f, 0.03f);
    h = lerpf(h, 0.78f * h0, th);
    // the lower layer is pressed flat where the turned-back part lies on it
    float s = foldS(a, b);
    if (s < 0.0f) {
        vec2 po = vec2{a + kN.x * (kPi * rf - 2.0f * s), b + kN.y * (kPi * rf - 2.0f * s)};
        float cov = sstep(-0.01f, 0.04f, dL - po.x) * sstep(-0.01f, 0.03f, po.y) * sstep(-0.01f, 0.03f, dW - po.y);
        h = lerpf(h, std::fmin(h, h0 - 0.001f), cov);
    }
    const float hE = 0.0105f;
    return hE + (h - hE) * sstep(0.0f, 0.065f, de);
}
// Duvet surface point: side = +1 / -1 (the two faces), e = extra outward offset.
vec3 duvetPoint(float a, float b, float side) {
    float s = foldS(a, b);
    vec2 p{a, b}, plan;
    float lift, w, nsP, nsU;  // Nside = plan component along kN, up component
    if (s <= 0.0f) { plan = p; lift = 0; w = 0; nsP = 0; nsU = 1; }
    else {
        vec2 q{p.x - kN.x * s, p.y - kN.y * s};
        if (s < kPi * rf) {
            float th = s / rf;
            plan = {q.x + kN.x * rf * std::sin(th), q.y + kN.y * rf * std::sin(th)};
            lift = rf * (1.0f - std::cos(th));
            w = sstep(0.0f, kPi, th);
            nsP = -std::sin(th); nsU = std::cos(th);
        } else {
            float d = s - kPi * rf;
            plan = {q.x - kN.x * d, q.y - kN.y * d};
            lift = 2.0f * rf; w = 1; nsP = 0; nsU = -1;
        }
    }
    float h = duvetLoft(a, b);
    float offPlus = lerpf(h - h0 * 0.5f, h0 * 0.5f, w), offMinus = lerpf(h0 * 0.5f, h - h0 * 0.5f, w);
    float off = side > 0 ? offPlus : -offMinus;
    plan.x += kN.x * nsP * off;
    plan.y += kN.y * nsP * off;
    float e = h0 * 0.5f + lift + nsU * off;
    float x = dX0 + plan.x, Z = dZ0 + plan.y;
    Drape d0 = drape(Z, 0.0f, h0 * 0.5f);
    float disp = Z > kEdgeZ ? hangFold(x, d0.t) : 0.0f;
    Drape d = drape(Z, e + disp, h0 * 0.5f);
    return {x, d.y + hangLift(disp), d.z};
}
// Height of the duvet's upper face above the support at plan (x, Z) (lower layer or
// turned-back part, whichever is on top).
float duvetTopE(float x, float Z) {
    float a = x - dX0, b = Z - dZ0;
    if (a < 0 || a > dL || b < 0 || b > dW) return 0.0f;
    float s = foldS(a, b);
    float top = s <= 0 ? duvetLoft(a, b) : 0.0f;
    if (s < 0) {
        vec2 po{a + kN.x * (kPi * rf - 2.0f * s), b + kN.y * (kPi * rf - 2.0f * s)};
        if (po.x <= dL && po.y >= 0 && po.y <= dW) top = std::fmax(top, 2.0f * rf + duvetLoft(po.x, po.y));
    }
    return top;
}

// ---- throw: 1.30 x 1.70 m waffle knit folded in four across the foot ----
constexpr float tW = 1.30f, tLen = 1.70f, tTh = 0.0085f, tZ0 = -0.516f;
struct ThrowPt { float x, e; };
ThrowPt throwPath(float p, float Z) {
    const float r = tTh * 0.5f;
    // fold edges wander a little along the band and per layer
    float xb1 = tXa + tD + 0.010f + 0.010f * (n1(Z * 3.0f, 81) - 0.5f);
    float xa2 = tXa - 0.004f + 0.008f * (n1(Z * 2.6f, 82) - 0.5f);
    float xb3 = tXa + tD - 0.014f + 0.012f * (n1(Z * 3.4f, 83) - 0.5f);
    float xa0 = tXa + 0.006f * (n1(Z * 2.0f, 84) - 0.5f);
    const float U = kPi * r;
    float segs[7] = {xb1 - xa0, U, xb1 - xa2, U, xb3 - xa2, U, 10.0f};
    float e0 = r + 0.0025f;
    int k = 0;
    while (k < 6 && p > segs[k]) { p -= segs[k]; ++k; }
    switch (k) {
        case 0: return {xa0 + p, e0};
        case 1: { float th = p / r; return {xb1 + r * std::sin(th), e0 + r * (1 - std::cos(th))}; }
        case 2: return {xb1 - p, e0 + 2 * r};
        case 3: { float th = p / r; return {xa2 - r * std::sin(th), e0 + 2 * r + r * (1 - std::cos(th))}; }
        case 4: return {xa2 + p, e0 + 4 * r};
        case 5: { float th = p / r; return {xb3 + r * std::sin(th), e0 + 4 * r + r * (1 - std::cos(th))}; }
        default: return {xb3 - p, e0 + 6 * r};
    }
}
float throwBase(float x, float Z) {
    float m = 0;
    for (float dx : {-0.035f, -0.012f, 0.0f, 0.012f, 0.035f}) m = std::fmax(m, duvetTopE(x + dx, Z));
    return m;
}
vec3 throwPoint(float Z, float p) {
    ThrowPt tp = throwPath(p, Z);
    float e = throwBase(tp.x, Z) + tp.e + 0.0015f * fbm2(tp.x * 6.0f, Z * 6.0f, 85, 2, 0);
    Drape d0 = drape(Z, 0.0f, h0 * 0.5f);
    float disp = Z > kEdgeZ ? hangFold(tp.x, d0.t) : 0.0f;
    Drape d = drape(Z, e + disp, h0 * 0.5f);
    return {tp.x, d.y + hangLift(disp), d.z};
}

// ---- fitted sheet: mattress shape + 3 mm, tension creases ----
struct Slab {
    float hx, hz, rp, re, rb, yTop, yBot, bulge;
    float L1() const { return rp - re; }
    float L2() const { return re * kPi * 0.5f; }
    float L3() const { return (yTop - yBot) - re - rb; }
    float L4() const { return rb * kPi * 0.5f; }
    // plan distance, y, profile normal (plan, up)
    void profile(float d, float& pd, float& y, float& np, float& ny) const {
        if (d <= L1()) { pd = d; y = yTop; np = 0; ny = 1; return; }
        d -= L1();
        if (d <= L2()) {
            float th = d / re;
            pd = L1() + re * std::sin(th); y = yTop - re + re * std::cos(th); np = std::sin(th); ny = std::cos(th);
            return;
        }
        d -= L2();
        if (d <= L3()) { float s = d / L3(); pd = rp + bulge * std::sin(kPi * s); y = yTop - re - d; np = 1; ny = 0; return; }
        d -= L3();
        float th = std::fmin(d / rb, kPi * 0.5f);
        pd = rp - rb + rb * std::cos(th); y = yBot + rb - rb * std::sin(th); np = std::cos(th); ny = -std::sin(th);
    }
};
const Slab kSheet{1.007f, 0.457f, 0.042f, 0.020f, 0.019f, 0.5045f, 0.293f, 0.006f};

float sheetCrease(float X, float Z, float d) {
    float c = 0;
    // tension ridges fanning from the head corners (the foot is under the bedding)
    for (int sz = -1; sz <= 1; sz += 2) {
        float cx = 0.985f, cz = sz * 0.435f;
        float dx = cx - X, dz = (cz - Z) * -float(sz);  // inward positive
        dz = -dz;
        float r = std::sqrt(dx * dx + dz * dz);
        if (r < 1e-4f) continue;
        float ang = std::atan2(dz, dx);  // 0 = along -X
        const float angs[4] = {0.38f, 0.62f, 0.90f, 1.15f};
        const float lens[4] = {0.20f, 0.30f, 0.16f, 0.26f};
        for (int k = 0; k < 4; ++k) {
            float a = angs[k] + (sz > 0 ? 0.05f : -0.07f) * float(k);
            float perp = r * std::sin(ang - a);
            float along = r * std::cos(ang - a);
            if (along <= 0) continue;
            c += 0.0055f * std::exp(-(perp * perp) / (0.017f * 0.017f)) * std::exp(-along / lens[k]) * sstep(0.0f, 0.04f, along);
        }
    }
    // soft wrinkles where someone slept
    float w = fbm2(X * 3.0f, Z * 3.0f, 91, 3, 0);
    float rr = 1.0f - std::fabs(2 * w - 1);
    c += 0.0016f * rr * rr * rr * sstep(0.0f, 0.03f, 0.03f - d);
    // elastic gathers on the skirt near the corners
    float side = kSheet.L1() + kSheet.L2();
    if (d > side) {
        float g = sstep(side + 0.06f, side + 0.17f, d);
        float nearC = std::fmax(sstep(0.70f, 0.98f, std::fabs(X)), sstep(0.25f, 0.45f, std::fabs(Z)) * sstep(0.85f, 1.0f, std::fabs(X)));
        float along = std::fabs(X) > 0.98f ? Z : X;
        float gn = n1(along * 13.0f, 92);
        c += 0.0055f * g * (0.25f + nearC) * gn * gn;
    }
    return c;
}
vec3 sheetPoint(float X, float Z) {
    const Slab& S = kSheet;
    float ix = S.hx - S.rp, iz = S.hz - S.rp;
    float cx = clampf(X, -ix, ix), cz = clampf(Z, -iz, iz);
    float dx = X - cx, dz = Z - cz;
    float d = std::fmax(std::fabs(dx), std::fabs(dz));
    float pd = 0, y = S.yTop, np = 0, ny = 1;
    float l = std::sqrt(dx * dx + dz * dz);
    if (d > 1e-6f) S.profile(d, pd, y, np, ny);
    float ux = l > 1e-6f ? dx / l : 0.0f, uz = l > 1e-6f ? dz / l : 0.0f;
    float crown = 0.003f * clampf(1.0f - (X / 1.0f) * (X / 1.0f), 0, 1) * clampf(1.0f - (Z / 0.45f) * (Z / 0.45f), 0, 1);
    float c = sheetCrease(X, Z, d);
    return {cx + ux * (pd + np * c), y + crown + ny * c, cz + uz * (pd + np * c)};
}

// ---- pillows ----
struct Pillow {
    float W = 0.70f, D = 0.50f, H = 0.165f;
    uint32_t seed = 1;
    float dent = 0.0f;
    float droop = 0.0f;  // front corners hang down
};
vec3 pillowLocal(const Pillow& P, float s, float t, float side) {
    float xe = P.D * 0.5f * (1.0f - 0.07f * (1.0f - t * t));
    float ze = P.W * 0.5f * (1.0f - 0.05f * (1.0f - s * s));
    float g = std::pow(std::fmax(1.0f - s * s, 0.0f), 0.62f) * std::pow(std::fmax(1.0f - t * t, 0.0f), 0.55f);
    float lump = fbm2(s * 1.6f + 2.0f, t * 1.6f, P.seed, 3, 0);
    float y = P.H * 0.5f * g * (0.86f + 0.24f * lump);
    // case fabric puckers towards the seams
    float edge = std::pow(1.0f - g, 1.3f);
    float rn = fbm2(s * 4.0f + 7.0f, t * 5.5f, P.seed + 7, 3, 0);
    float rr = 1.0f - std::fabs(2.0f * rn - 1.0f);
    y += 0.010f * edge * rr * rr * g * 2.0f;
    // crumple on the faces
    float cn = fbm2(s * 3.0f, t * 4.0f + side * 3.0f, P.seed + 13, 3, 0);
    float cr = 1.0f - std::fabs(2.0f * cn - 1.0f);
    y += 0.003f * cr * cr * cr * g;
    if (side > 0 && P.dent > 0) {
        float ds = (s + 0.05f) / 0.55f, dt = (t - 0.10f) / 0.42f;
        float q = ds * ds + dt * dt;
        y -= P.dent * std::exp(-q * 1.6f) - 0.25f * P.dent * std::exp(-q * 0.5f) * sstep(0.6f, 1.6f, q);
    }
    float fs = std::fmax(0.0f, -s);
    float yd = -P.droop * fs * fs * t * t;
    return {s * xe, side * y + yd, t * ze};
}
// local pillow mesh: both faces, the Oxford flange and its rolled edge
void buildPillow(MeshBuilder& face, MeshBuilder& flange, const Pillow& P) {
    std::vector<float> ss, ts;
    for (int i = 0; i <= 20; ++i) ss.push_back(std::sin(kPi * 0.5f * (-1.0f + 2.0f * float(i) / 20.0f)));
    for (int i = 0; i <= 26; ++i) ts.push_back(std::sin(kPi * 0.5f * (-1.0f + 2.0f * float(i) / 26.0f)));
    auto uv = [&](float t, float s) { return vec2{t * P.W * 0.5f, s * P.D * 0.5f}; };
    grid(face, ts, ss, [&](float t, float s) { return pillowLocal(P, s, t, 1.0f); }, false, uv);
    grid(face, ts, ss, [&](float t, float s) { return pillowLocal(P, s, t, -1.0f); }, true, uv);
    // flange: 2.5 cm flat border round the seam, gently waved
    std::vector<vec3> rim, out;
    const int nE = 18;
    auto addEdge = [&](int k) {
        for (int i = 0; i < nE; ++i) {
            float q = -1.0f + 2.0f * float(i) / float(nE);
            float s = 0, t = 0;
            if (k == 0) { s = 1; t = q; } else if (k == 1) { s = -q; t = 1; } else if (k == 2) { s = -1; t = -q; } else { s = q; t = -1; }
            rim.push_back(pillowLocal(P, s, t, 1.0f));
        }
    };
    for (int k = 0; k < 4; ++k) addEdge(k);
    size_t n = rim.size();
    for (size_t i = 0; i < n; ++i) {
        vec3 a = rim[(i + n - 1) % n], c = rim[(i + 1) % n];
        vec3 tg = normalize(c - a);
        vec3 o = normalize(vec3(tg.z, 0, -tg.x));  // outward for the walk direction
        // corners: push out diagonally
        out.push_back(o);
    }
    std::vector<float> rs = {0.0f, 0.009f, 0.018f, 0.026f};
    uint32_t base = uint32_t(flange.vertices.size());
    for (size_t i = 0; i <= n; ++i) {
        size_t ii = i % n;
        for (float r : rs) {
            float wv = 0.004f * (n1(float(ii) * 0.35f, P.seed + 21) - 0.5f) * (r / 0.026f);
            vec3 p = rim[ii] + out[ii] * r + vec3(0, wv, 0);
            flange.vertices.push_back({p.x, p.y, p.z, 0, 1, 0, float(i) * 0.027f, r});
        }
    }
    uint32_t nr = uint32_t(rs.size());
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = 0; j + 1 < nr; ++j) {
            uint32_t a = base + i * nr + j, b = a + 1, c = a + nr, d = c + 1;
            flange.indices.insert(flange.indices.end(), {a, b, d, a, d, c});
        }
    // rolled outer edge (real thickness of the doubled hem)
    std::vector<vec3> path;
    for (size_t i = 0; i <= n; ++i) {
        size_t ii = i % n;
        float wv = 0.004f * (n1(float(ii) * 0.35f, P.seed + 21) - 0.5f);
        path.push_back(rim[ii] + out[ii] * 0.026f + vec3(0, wv, 0));
    }
    flange.tube(path, 0.0018f, 5, false);
    // seam piping where the flange meets the faces
    std::vector<vec3> seam(rim);
    seam.push_back(rim[0]);
    face.tube(seam, 0.0032f, 6, false);
}
// bend (lower part lies flatter), tilt about Z, turn about Y
void placePillow(MeshBuilder& b, float bend, float tiltDeg, float turnDeg) {
    mat4 R = rotateY(turnDeg * kDegToRad) * rotZ(tiltDeg);
    for (auto& v : b.vertices) {
        vec3 p(v.px, v.py + bend * v.px * v.px, v.pz);
        p = transformPoint(R, p);
        v.px = p.x; v.py = p.y; v.pz = p.z;
    }
}
void shiftAll(MeshBuilder& b, vec3 d) {
    for (auto& v : b.vertices) { v.px += d.x; v.py += d.y; v.pz += d.z; }
}

}  // namespace

D3_MODEL(bed_linen, "Linen bedding: fitted sheet, two pillows, turned-back duvet, waffle throw", 2.0f, 0.95f, 1.0f) {
    using namespace showcase;
    // ---- materials ---------------------------------------------------------------
    int linT = m.texture("bed_linen/linen", linenTex, linenHeight, 0.9f);
    int wafT = m.texture("bed_linen/waffle", waffleTex, waffleH, 0.9f);
    auto linen = [&](const char* name, vec3 col, float trans = 0.0f) {
        Material t;
        t.name = name;
        t.albedo = col;
        t.albedoTexture = linT;
        t.normalTexture = linT;
        t.uvScaleU = t.uvScaleV = 1.0f / 0.25f;
        t.transmission = trans;
        return m.material(t);
    };
    uint32_t sheetM = linen("bed_linen/sheet", srgb(226, 221, 210));
    uint32_t duvetM = linen("bed_linen/duvet", srgb(206, 188, 158));
    uint32_t pilAM = linen("bed_linen/pillow_white", srgb(221, 215, 202));
    uint32_t pilAF = linen("bed_linen/pillow_white_flange", srgb(221, 215, 202), 0.35f);
    uint32_t pilBM = linen("bed_linen/pillow_sage", srgb(150, 160, 138));
    uint32_t pilBF = linen("bed_linen/pillow_sage_flange", srgb(150, 160, 138), 0.35f);
    Material thr;
    thr.name = "bed_linen/throw";
    thr.albedo = srgb(176, 98, 70);
    thr.albedoTexture = wafT;
    thr.normalTexture = wafT;
    thr.uvScaleU = thr.uvScaleV = 1.0f / 0.20f;
    uint32_t throwM = m.material(thr);

    // ---- fitted sheet --------------------------------------------------------------
    {
        const Slab& S = kSheet;
        float wrapEnd = S.L1() + S.L2() + S.L3() + S.L4() * 0.7f;
        std::vector<float> dl = {S.L1() - 0.012f, S.L1(), S.L1() + S.L2() * 0.33f, S.L1() + S.L2() * 0.66f, S.L1() + S.L2(), S.L1() + S.L2() + 0.04f,
                                 S.L1() + S.L2() + 0.09f, S.L1() + S.L2() + 0.14f, S.L1() + S.L2() + S.L3(), wrapEnd};
        float ix = S.hx - S.rp, iz = S.hz - S.rp;
        std::vector<float> xs, zs;
        for (int i = int(dl.size()) - 1; i >= 0; --i) xs.push_back(-ix - dl[size_t(i)]);
        for (float x : cat({uni(-ix, 0.1f, 0.07f), uni(0.1f, ix, 0.032f)})) xs.push_back(x);
        for (float d : dl) xs.push_back(ix + d);
        for (int i = int(dl.size()) - 1; i >= 0; --i) zs.push_back(-iz - dl[size_t(i)]);
        for (float z : cat({uni(-iz, 0.20f, 0.042f), uni(0.20f, iz, 0.014f)})) zs.push_back(z);
        for (float d : dl) zs.push_back(iz + d);
        grid(m.b, zs, xs, [&](float Z, float X) { return sheetPoint(X, Z); }, false);
        m.emit(sheetM);
    }

    // ---- duvet ------------------------------------------------------------------------
    {
        // rows in a are laid out in three bands per column so the turn-back is sampled densely
        auto aOf = [&](float q, float b) {
            float aF = aF0 + kF * b;
            float u0 = aF - 0.012f, u1 = aF + kPi * rf * kFn + 0.012f;
            if (q <= 1.0f) return q * u0;
            if (q <= 2.0f) return u0 + (q - 1.0f) * (u1 - u0);
            return u1 + (q - 2.0f) * (dL - u1);
        };
        std::vector<float> qs = cat({uni(0.0f, 1.0f, 1.0f / 44.0f), uni(1.0f, 2.0f, 1.0f / 9.0f), uni(2.0f, 3.0f, 1.0f / 26.0f)});
        // the underside of the lower layer is hidden: coarser rows there
        std::vector<float> qsLow = cat({uni(0.0f, 1.0f, 1.0f / 20.0f), uni(1.0f, 2.0f, 1.0f / 9.0f), uni(2.0f, 3.0f, 1.0f / 26.0f)});
        float bRoom = kEdgeZ - dZ0;
        std::vector<float> bs = cat({uni(0.0f, 0.09f, 0.015f), uni(0.09f, bRoom - 0.03f, 0.04f), uni(bRoom - 0.03f, bRoom + 0.09f, 0.013f),
                                     uni(bRoom + 0.09f, dW, 0.021f)});
        auto uv = [&](float b, float q) { return vec2{b, aOf(q, b)}; };
        for (int side = 1; side >= -1; side -= 2)
            grid(m.b, bs, side > 0 ? qs : qsLow, [&](float b, float q) { return duvetPoint(aOf(q, b), b, float(side)); }, side < 0, uv);
        // piped hem all round
        auto mid = [&](float a, float b) { return (duvetPoint(a, b, 1.0f) + duvetPoint(a, b, -1.0f)) * 0.5f; };
        std::vector<vec3> path;
        for (float q : qs) path.push_back(mid(aOf(q, 0.0f), 0.0f));
        for (float b : bs) path.push_back(mid(dL, b));
        for (int i = int(qs.size()) - 1; i >= 0; --i) path.push_back(mid(aOf(qs[size_t(i)], dW), dW));
        for (int i = int(bs.size()) - 1; i >= 0; --i) path.push_back(mid(0.0f, bs[size_t(i)]));
        m.b.tube(path, 0.0052f, 5, false);
        m.emit(duvetM);
    }

    // ---- throw --------------------------------------------------------------------------
    {
        float zr = kEdgeZ;
        std::vector<float> zs = cat({uni(tZ0, -kEdgeZ, 0.015f), uni(-kEdgeZ, zr - 0.02f, 0.05f), uni(zr - 0.02f, zr + 0.10f, 0.012f),
                                     uni(zr + 0.10f, tZ0 + tW, 0.02f)});
        // path samples: dense on the visible top and bottom layers and in the folds
        std::vector<float> ps;
        {
            const float U = kPi * tTh * 0.5f;
            float acc = 0;
            auto addSeg = [&](float len, float step) {
                for (float p : uni(acc, acc + len, step)) if (ps.empty() || p > ps.back() + 1e-5f) ps.push_back(p);
                acc += len;
            };
            addSeg(tD + 0.01f, 0.03f); addSeg(U, U / 5); addSeg(tD + 0.014f, 0.08f); addSeg(U, U / 5);
            addSeg(tD - 0.01f, 0.08f); addSeg(U, U / 5);
            addSeg(tLen - acc, 0.028f);
        }
        auto uv = [&](float Z, float p) { return vec2{Z - tZ0, p}; };
        grid(m.b, zs, ps, [&](float Z, float p) { return throwPoint(Z, p); }, false, uv);
        // rolled hems on all four edges
        std::vector<vec3> e0, e1, e2, e3;
        for (float p : ps) { e0.push_back(throwPoint(tZ0, p)); e1.push_back(throwPoint(tZ0 + tW, p)); }
        for (float z : zs) { e2.push_back(throwPoint(z, 0.0f)); e3.push_back(throwPoint(z, tLen)); }
        m.b.tube(e0, 0.003f, 5, true);
        m.b.tube(e1, 0.003f, 5, true);
        m.b.tube(e2, 0.003f, 5, true);
        m.b.tube(e3, 0.003f, 5, true);
        m.emit(throwM, true);
    }

    // ---- pillows --------------------------------------------------------------------------
    MeshBuilder aFace, aFl;
    float oA = 0;
    vec3 nA;
    {
        Pillow P;
        P.seed = 201;
        P.H = 0.20f;
        buildPillow(aFace, aFl, P);
        const float tilt = 64.0f;
        placePillow(aFace, 0.55f, tilt, 1.5f);
        placePillow(aFl, 0.55f, tilt, 1.5f);
        float maxX = -1e9f, minY = 1e9f;
        for (auto& v : aFace.vertices) { maxX = std::fmax(maxX, v.px); minY = std::fmin(minY, v.py); }
        vec3 d(kHead + 0.014f - maxX, kPillowFloor - 0.014f - minY, -0.03f);
        shiftAll(aFace, d);
        shiftAll(aFl, d);
        for (MeshBuilder* b : {&aFace, &aFl})
            for (auto& v : b->vertices) { v.px = std::fmin(v.px, kHead); v.py = std::fmax(v.py, kPillowFloor); }
        recomputeNormals(aFace, 0, 0);
        nA = vec3(-std::sin(tilt * kDegToRad), std::cos(tilt * kDegToRad), 0.0f);
        oA = -1e9f;
        for (auto& v : aFace.vertices) oA = std::fmax(oA, dot(nA, vec3(v.px, v.py, v.pz)));
        for (auto& v : aFl.vertices) oA = std::fmax(oA, dot(nA, vec3(v.px, v.py, v.pz)));
    }
    MeshBuilder bFace, bFl;
    {
        Pillow P;
        P.seed = 307;
        P.H = 0.185f;
        P.dent = 0.030f;
        P.droop = 0.035f;
        buildPillow(bFace, bFl, P);
        placePillow(bFace, 0.0f, 22.0f, -10.0f);
        placePillow(bFl, 0.0f, 22.0f, -10.0f);
        float minY = 1e9f;
        for (auto& v : bFace.vertices) minY = std::fmin(minY, v.py);
        vec3 d(0.55f, kPillowFloor - 0.024f - minY, 0.07f);
        shiftAll(bFace, d);
        shiftAll(bFl, d);
        float gap = 1e9f;
        for (auto& v : bFace.vertices) gap = std::fmin(gap, dot(nA, vec3(v.px, v.py, v.pz)) - oA);
        float dx = (gap + 0.018f) / -nA.x;  // slide towards the head until it presses into pillow A
        shiftAll(bFace, {dx, 0, 0});
        shiftAll(bFl, {dx, 0, 0});
        for (MeshBuilder* b : {&bFace, &bFl})
            for (auto& v : b->vertices) {
                vec3 p(v.px, v.py, v.pz);
                float g = dot(nA, p) - oA;
                if (g < 0) p = p - nA * g;
                v.px = std::fmin(p.x, kHead);
                v.py = std::fmax(p.y, kPillowFloor);
                v.pz = p.z;
            }
        recomputeNormals(bFace, 0, 0);
    }
    // flange normals: recompute after the deformation (thin, two-sided)
    recomputeNormals(aFl, 0, 0);
    recomputeNormals(bFl, 0, 0);
    m.b = aFace; m.emit(pilAM);
    m.b = aFl; m.emit(pilAF, true);
    m.b = bFace; m.emit(pilBM);
    m.b = bFl; m.emit(pilBF, true);
}
