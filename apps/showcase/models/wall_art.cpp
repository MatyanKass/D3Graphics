// Wall art above the bed: a gallery of three framed prints, 1.22 m wide in all.
// Centre: 50 x 70 cm white-oak frame, abstract "dunes" print (risograph look).
// Sides: 30 x 40 cm black-stained ash frames, a botanical ink drawing with a loose
// watercolour wash (left) and an abstract arch composition (right). All artwork is
// generated here. Every frame: mitred bars swept from a rounded profile with a rebate,
// a bevel-cut passe-partout (white core in the bevel) and the print under glass.
// Hung slightly unevenly: tilts of 0.1-0.3 deg, tops leaning 4-5 mm off the wall.
// Origin: centre of the group on the wall plane (z = 0), frames stand out towards +Z.
//
// Glass: the renderer's DrawKind::Glass decides "inside/outside" by the view direction's
// world Z and samples the window's planar reflection, which is wrong for a pane on a side
// wall (tested: it mirrors the outdoor sky and blooms green). A stochastic alpha-masked
// pane left streaky noise over the prints. So the glazing is carried by the surfaces
// under it: print, mat and bevel are glossy (roughness ~0.12, F0 0.04 = one glass face),
// which gives the reflections and sun glints of a glazed frame without any noise.
#include <algorithm>
#include <functional>

#include "model.h"

namespace {
using namespace showcase;
using d3::gfx::Vertex;

// ---- noise (independent periods per axis) -----------------------------------------
uint32_t hsh(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(y) * 0xd8163841u ^ (s + 0x9e3779b9u) * 0xcb1ab31fu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    return h ^ (h >> 15);
}
float h01(int x, int y, uint32_t s) { return float(hsh(x, y, s) & 0xFFFFFF) / 16777215.0f; }
int wrapi(int a, int p) { return p > 0 ? ((a % p) + p) % p : a; }
float vn(float x, float y, uint32_t s, int px = 0, int py = 0) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - float(xi), fy = y - float(yi);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = h01(wrapi(xi, px), wrapi(yi, py), s), b = h01(wrapi(xi + 1, px), wrapi(yi, py), s);
    float c = h01(wrapi(xi, px), wrapi(yi + 1, py), s), d = h01(wrapi(xi + 1, px), wrapi(yi + 1, py), s);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
float fbm(float x, float y, uint32_t s, int oct, int px = 0, int py = 0) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        sum += amp * vn(x, y, s + uint32_t(i) * 131u, px, py);
        norm += amp;
        x *= 2;
        y *= 2;
        px *= 2;
        py *= 2;
        amp *= 0.5f;
    }
    return sum / norm;
}
float sstep(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
vec3 mix3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }

// ---- oak texture (tile 0.30 m, grain along u, tileable in u) ------------------------
constexpr float kOakTile = 0.30f;
void oak(float u, float v, vec3& c, float& rough, float& h) {
    // growth rings: domain-warped, ~14 texels apart; warp noise periodic in u
    float warp = 2.2f * fbm(u * 3.0f, v * 5.0f, 11, 3, 3, 0) + 0.6f * fbm(u * 12.0f, v * 24.0f, 12, 2, 12, 0);
    float g = v * 72.0f + warp * 3.0f;
    float f = g - std::floor(g);
    float early = sstep(0.0f, 0.10f, f) * (1.0f - sstep(0.30f, 0.45f, f));  // porous earlywood band
    float late = sstep(0.55f, 0.95f, f);
    // pores: short dark dashes in the earlywood (13 x 3 texels)
    float pore = sstep(0.62f, 0.80f, vn(u * 80.0f, v * 340.0f, 13, 80, 0)) * (0.35f + 0.65f * early);
    float tone = fbm(u * 2.0f, v * 3.0f, 14, 3, 2, 0);
    vec3 base = mix3(srgb(204, 170, 128), srgb(186, 148, 104), tone);
    c = mix3(base, srgb(166, 124, 82), 0.45f * early + 0.15f * late);
    c = mix3(c, srgb(118, 86, 56), 0.55f * pore);
    // medullary ray flecks (quartersawn oak): short lighter satin ribbons across the grain
    float ray = sstep(0.78f, 0.90f, vn(u * 24.0f, v * 160.0f + warp * 4.0f, 15, 24, 0));
    c = mix3(c, srgb(214, 186, 146), 0.35f * ray);
    // mineral streak / board-to-board colour drift along the bar
    float drift = fbm(u * 1.0f, v * 0.7f, 16, 2, 1, 0);
    c = c * (0.93f + 0.14f * drift);
    // faint lacquer wear: low-frequency gloss variation (handling)
    float wear = fbm(u * 5.0f, v * 4.0f, 17, 2, 5, 0);
    rough = 0.40f + 0.12f * pore - 0.06f * ray + 0.08f * (wear - 0.5f) + 0.04f * (tone - 0.5f);
    h = 0.5f - 0.35f * pore - 0.08f * early + 0.04f * ray + 0.04f * (tone - 0.5f);
}

// ---- print atlas --------------------------------------------------------------------
// Regions (u0, v0, u1, v1) of the 1024 tile; prints include an 8 mm paper margin
// around the image (hidden under the mat).
struct Rect {
    float u0, v0, u1, v1;
};
const Rect kCentreR{0.0f, 0.0f, 0.54f, 0.788f};
const Rect kLeftR{0.56f, 0.0f, 0.89f, 0.472f};
const Rect kRightR{0.56f, 0.50f, 0.89f, 0.972f};
const Rect kMatR{0.0f, 0.80f, 0.54f, 1.0f};
constexpr float kPaperMargin = 0.008f;
// image (art window) sizes in metres
constexpr float kCentreW = 0.31f, kCentreH = 0.46f, kSideW = 0.17f, kSideH = 0.25f;

bool inRect(const Rect& r, float u, float v) { return u >= r.u0 && u < r.u1 && v >= r.v0 && v < r.v1; }

struct Ink {
    vec3 paper;
    vec3 c;
    float rough = 0.85f;
    float h = 0.5f;
};
// Lays an ink over the current colour with coverage a; semi-transparent inks pick up a
// little of what is printed below (overprint).
void lay(Ink& k, vec3 ink, float a) {
    float mx = std::max(0.2f, std::max(k.c.x, std::max(k.c.y, k.c.z)));
    vec3 under = k.c * (1.0f / mx);
    k.c = mix3(k.c, ink * mix3(vec3(1.0f), under, 0.25f), a);
}
float aaMask(float d, float aa) { return 1.0f - sstep(-aa, aa, d); }  // 1 inside (d < 0)

// Paper: warm white with fibres; mott = mottling for ink density (riso grain)
float grain(float x, float y, uint32_t s) { return 0.82f + 0.18f * fbm(x, y, s, 3); }

// Centre print: dunes under a low sun. X 0..1 across, Y 0..H/W up. tex = texel size in X units.
Ink artDunes(float X, float Y, float tex) {
    Ink k;
    k.paper = srgb(234, 225, 207);
    float pf = fbm(X * 300.0f, Y * 300.0f, 101, 2);
    k.c = k.paper * (0.97f + 0.05f * pf);
    k.c = mix3(k.c, srgb(238, 214, 182), 0.35f * sstep(1.4f, 0.6f, Y));  // warm glow low in the sky
    float aa = tex * 0.9f;
    auto edgeN = [&](float s) { return 0.0025f * (fbm(X * 90.0f, Y * 90.0f, s, 2) - 0.5f); };
    // sun
    float ds = std::hypot(X - 0.64f, Y - 1.07f) - 0.185f + edgeN(102);
    lay(k, srgb(200, 104, 70), aaMask(ds, aa) * grain(X * 160.0f, Y * 160.0f, 103));
    // thin orbit line around the sun (graphite)
    float ring = std::fabs(std::hypot(X - 0.64f, Y - 1.07f) - 0.235f) - tex * 0.9f;
    lay(k, srgb(70, 64, 58), 0.8f * aaMask(ring, aa) * sstep(0.30f, 0.6f, vn(X * 40.0f, Y * 40.0f, 104)));
    // back hill: sage
    float yb = 0.80f + 0.09f * std::sin(2.1f * X + 0.6f) + 0.04f * std::sin(4.7f * X + 2.0f);
    lay(k, srgb(150, 158, 128), aaMask(Y - yb + edgeN(105), aa) * grain(X * 150.0f + 7.0f, Y * 150.0f, 106));
    // middle hill: ochre with a halftone stipple near its crest
    float ym = 0.56f + 0.15f * std::sin(2.8f * X - 0.9f) + 0.03f * std::sin(7.0f * X);
    float inM = aaMask(Y - ym + edgeN(107), aa);
    lay(k, srgb(212, 158, 84), inM * grain(X * 140.0f, Y * 140.0f + 3.0f, 108));
    {
        const float sp = 0.022f;  // ~10 texels
        float gx = X / sp, gy = Y / sp;
        float cx = (std::floor(gx) + 0.5f) * sp, cy = (std::floor(gy) + 0.5f) * sp;
        float depth = clampf((ym - cy) / 0.16f, 0.0f, 1.0f);
        float r = sp * 0.36f * (1.0f - depth) * (1.0f - depth);
        float dd = std::hypot(X - cx, Y - cy) - r;
        lay(k, srgb(168, 104, 52), 0.85f * inM * aaMask(dd, aa) * (r > tex ? 1.0f : 0.0f));
    }
    // front hill: deep blue-grey with lighter contour lines following its edge
    float yf = 0.27f + 0.11f * std::cos(2.4f * X + 0.5f) + 0.025f * std::sin(6.3f * X + 1.0f);
    float inF = aaMask(Y - yf + edgeN(109), aa);
    lay(k, srgb(52, 66, 84), inF * grain(X * 170.0f, Y * 170.0f, 110));
    {
        float d = yf - Y;  // depth below the crest
        const float sp = 0.030f;
        float q = d / sp - std::floor(d / sp);
        float line = std::fabs(q - 0.5f) * sp - tex * 0.8f;
        float fade = sstep(0.0f, 0.03f, d) * (1.0f - sstep(0.12f, 0.24f, d));
        lay(k, srgb(104, 118, 132), 0.85f * inF * fade * aaMask(line, aa));
    }
    // a small crescent moon (outline only) in the upper left
    float mo = std::hypot(X - 0.22f, Y - 1.30f) - 0.045f;
    float mi = std::hypot(X - 0.24f, Y - 1.31f) - 0.040f;
    float cres = std::max(mo, -mi);
    lay(k, srgb(70, 64, 58), 0.85f * aaMask(std::fabs(cres) - tex * 0.8f, aa));
    k.rough = 0.86f;
    k.h = 0.5f + 0.25f * (pf - 0.5f);
    return k;
}

// Left print: botanical ink drawing of an olive-like branch with a loose wash.
vec3 bez2(vec3 a, vec3 b, vec3 c, float t) { return a * ((1 - t) * (1 - t)) + b * (2 * (1 - t) * t) + c * (t * t); }
Ink artBranch(float X, float Y, float tex) {
    Ink k;
    k.paper = srgb(236, 231, 220);
    float pf = fbm(X * 260.0f, Y * 260.0f, 201, 2);
    k.c = k.paper * (0.97f + 0.05f * pf);
    float aa = tex * 0.9f;
    const vec3 S0(0.36f, 0.08f, 0), S1(0.66f, 0.70f, 0), S2(0.50f, 1.38f, 0);
    // stem: distance to the curve by sampling
    float dStem = 1e9f, tBest = 0;
    for (int i = 0; i <= 64; ++i) {
        float t = float(i) / 64.0f;
        vec3 p = bez2(S0, S1, S2, t);
        float d = std::hypot(X - p.x, Y - p.y);
        if (d < dStem) {
            dStem = d;
            tBest = t;
        }
    }
    // refine
    for (int it = 0; it < 6; ++it) {
        float st = 1.0f / (64.0f * float(1 << it));
        for (float dt : {-st, st}) {
            float t = clampf(tBest + dt, 0.0f, 1.0f);
            vec3 p = bez2(S0, S1, S2, t);
            float d = std::hypot(X - p.x, Y - p.y);
            if (d < dStem) {
                dStem = d;
                tBest = t;
            }
        }
    }
    float stemW = tex * lerpf(2.2f, 1.1f, tBest);
    float wash = 0, lines = aaMask(dStem - stemW, aa);
    // leaves: opposite-ish pairs along the stem
    for (int i = 0; i < 9; ++i) {
        float t = 0.10f + 0.095f * float(i);
        vec3 p = bez2(S0, S1, S2, t);
        vec3 tg = normalize(bez2(S0, S1, S2, std::min(t + 0.01f, 1.0f)) - bez2(S0, S1, S2, std::max(t - 0.01f, 0.0f)));
        for (int sd = -1; sd <= 1; sd += 2) {
            if (i == 8 && sd > 0) continue;
            float hs = h01(i, sd, 202);
            float ang = (40.0f + 14.0f * hs) * kDegToRad * float(sd);
            float len = (0.24f + 0.08f * h01(i, sd, 203)) * (1.0f - 0.3f * t);
            float wid = len * (0.19f + 0.05f * h01(i, sd, 204));
            float ca = std::cos(ang), sa = std::sin(ang);
            vec3 dir(tg.x * ca - tg.y * sa, tg.x * sa + tg.y * ca, 0);
            vec3 nrm(-dir.y, dir.x, 0);
            float bend = 0.08f * (h01(i, sd, 205) - 0.5f);
            float lx = (X - p.x) * dir.x + (Y - p.y) * dir.y;
            float ly = (X - p.x) * nrm.x + (Y - p.y) * nrm.y;
            float l = lx / len;
            ly -= bend * len * l * l * 4.0f;  // gently curved leaf
            float hw = l > 0 && l < 1 ? wid * 0.5f * std::pow(std::sin(kPi * std::pow(l, 0.8f)), 0.75f) : 0.0f;
            float dOut = std::fabs(ly) - hw;
            if (l < 0) dOut = std::hypot(lx, ly);
            if (l > 1) dOut = std::hypot(lx - len, ly);
            float edgeLine = aaMask(std::fabs(dOut) - tex * 1.15f * (0.7f + 0.5f * vn(l * 5.0f, float(i * 2 + sd), 211)), aa) *
                             (0.8f + 0.2f * vn(l * 6.0f, float(i * 2 + sd), 206));
            float rib = (l > 0.04f && l < 0.85f) ? aaMask(std::fabs(ly) - tex * 0.7f, aa) * 0.75f : 0.0f;
            lines = std::max(lines, std::max(edgeLine, rib));
            // wash: offset blob, soft and uneven, not always present
            if (h01(i, sd, 207) < 0.75f) {
                float wx = lx - len * 0.04f, wy = ly + wid * 0.12f;
                float wl = wx / len;
                float whw = wl > 0 && wl < 1 ? wid * 0.55f * std::pow(std::sin(kPi * std::pow(wl, 0.8f)), 0.7f) : 0.0f;
                float dw = (wl < 0 || wl > 1) ? 1.0f : std::fabs(wy) - whw;
                float bleed = 0.006f * (fbm(X * 50.0f, Y * 50.0f, 208, 3) - 0.5f);
                float a = aaMask(dw + bleed, tex * 2.5f) * (0.65f + 0.35f * fbm(X * 30.0f, Y * 30.0f, 209, 3));
                // pigment pools at the edge of a wash
                float pool = aaMask(std::fabs(dw + bleed) - tex * 1.2f, tex * 1.5f) * 0.35f;
                wash = std::max(wash, clampf(a + pool * a, 0.0f, 1.0f));
            }
        }
    }
    // three small fruits
    for (int i = 0; i < 3; ++i) {
        float t = 0.30f + 0.18f * float(i);
        vec3 p = bez2(S0, S1, S2, t);
        float side = i == 1 ? -1.0f : 1.0f;
        float fx = p.x + side * 0.07f, fy = p.y - 0.035f;
        float d = std::hypot((X - fx) / 0.75f, Y - fy) - 0.028f;
        float a = aaMask(d, aa);
        k.c = mix3(k.c, srgb(96, 98, 70), 0.55f * a * grain(X * 120.0f, Y * 120.0f, 210));
        lines = std::max(lines, aaMask(std::fabs(d) - tex * 0.9f, aa));
    }
    k.c = mix3(k.c, srgb(122, 142, 100), 0.75f * wash);
    k.c = mix3(k.c, srgb(38, 36, 34), 0.92f * lines);
    k.rough = 0.88f;
    k.h = 0.5f + 0.25f * (pf - 0.5f) + 0.15f * wash;
    return k;
}

// Right print: arches.
Ink artArches(float X, float Y, float tex) {
    Ink k;
    k.paper = srgb(233, 225, 210);
    float pf = fbm(X * 260.0f, Y * 260.0f, 301, 2);
    k.c = k.paper * (0.97f + 0.05f * pf);
    float aa = tex * 0.9f;
    const float cx = 0.5f, base = 0.16f, spring = 0.62f;
    // arch distance: radial above the springing line, straight legs below
    auto arch = [&](float r) {
        float dy = std::max(Y - spring, 0.0f);
        float d = std::hypot(X - cx, dy) - r;
        return std::max(d, base - Y);
    };
    auto edgeN = [&](float s) { return 0.002f * (fbm(X * 90.0f, Y * 90.0f, s, 2) - 0.5f); };
    // nested bands, misregistered by ~1 texel per ink
    float d1 = arch(0.36f) + edgeN(302), d2 = arch(0.25f) + edgeN(303), d3 = arch(0.14f) + edgeN(304);
    lay(k, srgb(210, 152, 82), aaMask(d1, aa) * (1.0f - aaMask(d2 + tex, aa)) * grain(X * 150.0f, Y * 150.0f, 305));
    lay(k, srgb(188, 96, 66), aaMask(d2, aa) * (1.0f - aaMask(d3 - tex, aa)) * grain(X * 150.0f + 5.0f, Y * 150.0f, 306));
    lay(k, srgb(146, 156, 128), aaMask(d3, aa) * grain(X * 150.0f, Y * 150.0f + 9.0f, 307));
    // small blue-grey disc and a ground line
    float dd = std::hypot(X - 0.76f, Y - 1.22f) - 0.075f + edgeN(308);
    lay(k, srgb(60, 74, 92), aaMask(dd, aa) * grain(X * 170.0f, Y * 170.0f, 309));
    float gl = std::max(std::fabs(Y - base + tex * 0.5f) - tex * 0.9f, std::fabs(X - 0.5f) - 0.40f);
    lay(k, srgb(48, 44, 40), 0.9f * aaMask(gl, aa));
    k.rough = 0.86f;
    k.h = 0.5f + 0.25f * (pf - 0.5f);
    return k;
}

// Evaluates the atlas: albedo/roughness, height, opacity.
struct Sample {
    vec3 c;
    float rough, h;
};
Sample printAtlas(float u, float v) {
    Sample s{vec3(0.8f), 0.85f, 0.5f};
    auto paperXY = [](const Rect& r, float u, float v, float w, float hgt, float& X, float& Y, float& tex) {
        float pw = w + 2 * kPaperMargin, ph = hgt + 2 * kPaperMargin;
        float mx = (u - r.u0) / (r.u1 - r.u0) * pw - kPaperMargin;  // metres within the image
        float my = (v - r.v0) / (r.v1 - r.v0) * ph - kPaperMargin;
        X = mx / w;
        Y = my / w;
        tex = (pw / ((r.u1 - r.u0) * 1024.0f)) / w;
    };
    float X, Y, tex;
    Ink k;
    if (inRect(kCentreR, u, v)) {
        paperXY(kCentreR, u, v, kCentreW, kCentreH, X, Y, tex);
        k = artDunes(X, Y, tex);
    } else if (inRect(kLeftR, u, v)) {
        paperXY(kLeftR, u, v, kSideW, kSideH, X, Y, tex);
        k = artBranch(X, Y, tex);
    } else if (inRect(kRightR, u, v)) {
        paperXY(kRightR, u, v, kSideW, kSideH, X, Y, tex);
        k = artArches(X, Y, tex);
    } else {
        // mat board (and filler): cotton rag, very fine fibres, faint cloudiness
        float f1 = fbm(u * 180.0f, v * 180.0f, 401, 3), f2 = fbm(u * 14.0f, v * 14.0f, 402, 3);
        k.c = srgb(234, 230, 220) * (0.975f + 0.035f * f1 + 0.02f * (f2 - 0.5f));
        k.rough = 0.92f;
        k.h = 0.5f + 0.3f * (f1 - 0.5f);
    }
    s.c = k.c;
    // under glass: the reflection is the glass face's (smooth), not the paper's
    s.rough = 0.10f + 0.03f * (k.rough - 0.85f) / 0.07f;
    s.h = k.h;
    return s;
}

// ---- frame geometry -------------------------------------------------------------------
// Closed profile (w inward from the outer edge, d out from the back), traversed clockwise
// in the (w, d) plane; normals point out of the material.
std::vector<vec2> frameProfile(float F, float D, float rO, float rI, float lip, float reb) {
    std::vector<vec2> p;
    auto arc = [&](vec2 c, float r, float a0, float a1, int n) {
        for (int i = 0; i <= n; ++i) {
            float a = (a0 + (a1 - a0) * float(i) / float(n)) * kDegToRad;
            p.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
        }
    };
    arc({0.0012f, 0.0012f}, 0.0012f, 270.0f, 180.0f, 2);  // back outer arris
    arc({rO, D - rO}, rO, 180.0f, 90.0f, 5);                 // front outer
    arc({F - rI, D - rI}, rI, 90.0f, 0.0f, 4);               // sight edge
    arc({F - 0.0006f, D - lip + 0.0006f}, 0.0006f, 0.0f, -90.0f, 1);
    p.push_back({F - reb, D - lip});
    p.push_back({F - reb, 0.0f});
    p.push_back({0.0012f, 0.0f});
    return p;
}

void addBar(MeshBuilder& b, const std::vector<vec2>& prof, vec3 t, vec3 nOut, float halfAlong, float halfPerp, float uOff, float vOff) {
    const vec3 Z(0, 0, 1);
    const float gap = 0.00018f;
    size_t n = prof.size();
    std::vector<vec2> nr(n);
    for (size_t i = 0; i < n; ++i) {
        vec2 a = prof[(i + n - 1) % n], c = prof[(i + 1) % n], p = prof[i];
        vec2 t0{p.x - a.x, p.y - a.y}, t1{c.x - p.x, c.y - p.y};
        float l0 = std::hypot(t0.x, t0.y), l1 = std::hypot(t1.x, t1.y);
        vec2 n0{-t0.y / l0, t0.x / l0}, n1{-t1.y / l1, t1.x / l1};
        // a sharp corner (> 50 deg) keeps the normal of the following face
        float cd = n0.x * n1.x + n0.y * n1.y;
        vec2 nn = cd > 0.64f ? vec2{n0.x + n1.x, n0.y + n1.y} : n1;
        float ln = std::hypot(nn.x, nn.y);
        nr[i] = {nn.x / ln, nn.y / ln};
    }
    float arc = 0;
    for (size_t i = 0; i < n; ++i) {
        size_t j = (i + 1) % n;
        vec2 pa = prof[i], pb = prof[j];
        float seg = std::hypot(pb.x - pa.x, pb.y - pa.y);
        // per face normal at sharp corners: use the segment normal on both ends
        vec2 sn{-(pb.y - pa.y) / seg, (pb.x - pa.x) / seg};
        auto nrm = [&](size_t k, bool start) {
            vec2 q = nr[k];
            float cd = q.x * sn.x + q.y * sn.y;
            if (cd < 0.8f) q = sn;
            (void)start;
            return nOut * (-q.x) + Z * q.y;
        };
        auto pos = [&](vec2 p, float sgn) {
            float s = sgn * (halfAlong - p.x - gap);
            return t * s + nOut * (halfPerp - p.x) + Z * p.y;
        };
        uint32_t b0 = uint32_t(b.vertices.size());
        vec3 na = nrm(i, true), nb = nrm(j, false);
        vec3 P[4] = {pos(pa, -1), pos(pa, 1), pos(pb, 1), pos(pb, -1)};
        vec3 N[4] = {na, na, nb, nb};
        float U[4] = {-(halfAlong - pa.x), halfAlong - pa.x, halfAlong - pb.x, -(halfAlong - pb.x)};
        float V[4] = {arc, arc, arc + seg, arc + seg};
        for (int k = 0; k < 4; ++k) b.vertices.push_back({P[k].x, P[k].y, P[k].z, N[k].x, N[k].y, N[k].z, U[k] + uOff, V[k] + vOff});
        vec3 fn = cross(P[1] - P[0], P[3] - P[0]);
        if (dot(fn, na + nb) >= 0) b.indices.insert(b.indices.end(), {b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3});
        else b.indices.insert(b.indices.end(), {b0, b0 + 2, b0 + 1, b0, b0 + 3, b0 + 2});
        arc += seg;
    }
}

// Axis-aligned quad in the frame plane (z const), facing +Z, with UV function.
void flatQuad(MeshBuilder& b, float x0, float y0, float x1, float y1, float z, const std::function<vec2(float, float)>& uv) {
    uint32_t b0 = uint32_t(b.vertices.size());
    float xs[4] = {x0, x1, x1, x0}, ys[4] = {y0, y0, y1, y1};
    for (int k = 0; k < 4; ++k) {
        vec2 t = uv(xs[k], ys[k]);
        b.vertices.push_back({xs[k], ys[k], z, 0, 0, 1, t.x, t.y});
    }
    b.indices.insert(b.indices.end(), {b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3});
}
// Quad from four points (counter-clockwise seen from the front), normal given.
void quad4(MeshBuilder& b, vec3 a, vec3 c, vec3 d, vec3 e, vec3 n, vec2 uv) {
    uint32_t b0 = uint32_t(b.vertices.size());
    for (vec3 p : {a, c, d, e}) b.vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y});
    vec3 fn = cross(c - a, e - a);
    if (dot(fn, n) >= 0) b.indices.insert(b.indices.end(), {b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3});
    else b.indices.insert(b.indices.end(), {b0, b0 + 2, b0 + 1, b0, b0 + 3, b0 + 2});
}

struct FrameDef {
    float cx, cy, W, H;   // centre on the wall, outer size
    float F, D;           // face width, depth
    float tiltDeg;        // rotation in the wall plane
    float lean;           // top edge further from the wall than the bottom (m)
    float artW, artH;     // mat window
    float shiftY;         // mat window raised (weighted bottom)
    int art;              // 0 dunes, 1 branch, 2 arches
    bool black;
};

}  // namespace

D3_MODEL(wall_art, "Gallery of three framed prints above the bed (oak and black frames, mats, glass)", 1.22f, 0.71f, 0.035f) {
    using namespace showcase;
    int oakTex = m.texture(
        "wall_art/oak",
        [](float u, float v) {
            vec3 c;
            float r, h;
            oak(u, v, c, r, h);
            return vec4(c.x, c.y, c.z, r);
        },
        [](float u, float v) {
            vec3 c;
            float r, h;
            oak(u, v, c, r, h);
            return h;
        },
        0.10f);
    int artTex = m.texture(
        "wall_art/prints", [](float u, float v) { Sample s = printAtlas(u, v); return vec4(s.c.x, s.c.y, s.c.z, s.rough); },
        [](float u, float v) { return printAtlas(u, v).h; }, 0.03f);

    Material mo;
    mo.name = "wall_art/oak";
    mo.albedo = vec3(1.0f);
    mo.albedoTexture = oakTex;
    mo.normalTexture = oakTex;
    mo.uvScaleU = mo.uvScaleV = 1.0f / kOakTile;
    uint32_t oakM = m.material(mo);
    Material mbk = mo;
    mbk.name = "wall_art/black_ash";
    mbk.albedo = vec3(0.085f, 0.084f, 0.086f);  // ebonised ash: the grain still reads through the stain
    uint32_t blackM = m.material(mbk);
    Material mp;
    mp.name = "wall_art/print";
    mp.albedo = vec3(1.0f);
    mp.albedoTexture = artTex;
    mp.normalTexture = artTex;
    uint32_t printM = m.material(mp);
    Material mc = mp;
    mc.name = "wall_art/mat_core";
    mc.albedo = vec3(1.04f, 1.04f, 1.05f);
    uint32_t coreM = m.material(mc);

    const FrameDef frames[3] = {
        {0.0f, 0.0f, 0.50f, 0.70f, 0.022f, 0.028f, 0.12f, 0.005f, kCentreW, kCentreH, 0.008f, 0, false},
        {-0.46f, 0.003f, 0.30f, 0.40f, 0.018f, 0.024f, -0.28f, 0.0045f, kSideW, kSideH, 0.006f, 1, true},
        {0.46f, -0.002f, 0.30f, 0.40f, 0.018f, 0.024f, 0.20f, 0.004f, kSideW, kSideH, 0.006f, 2, true},
    };
    const Rect artR[3] = {kCentreR, kLeftR, kRightR};
    Material mmet;
    mmet.name = "wall_art/brass";
    mmet.albedo = vec3(0.86f, 0.68f, 0.34f);
    mmet.metallic = 1.0f;
    mmet.roughness = 0.35f;
    uint32_t metalM = m.material(mmet);
    Material mgr;
    mgr.name = "wall_art/graphite";
    mgr.albedo = vec3(0.07f, 0.07f, 0.075f);
    mgr.roughness = 0.45f;
    uint32_t graphM = m.material(mgr);
    Material mfl;
    mfl.name = "wall_art/filler";
    mfl.albedo = vec3(0.80f, 0.79f, 0.76f);
    mfl.roughness = 0.97f;
    uint32_t fillM = m.material(mfl);
    Material mtp;
    mtp.name = "wall_art/tape";
    mtp.albedo = srgb(214, 204, 178);  // washi-like masking tape, muted
    mtp.roughness = 0.75f;
    mtp.transmission = 0.2f;
    uint32_t tapeM = m.material(mtp);
    MeshBuilder oakB, blackB, matB, coreB, printB, metalB, graphB, fillB, tapeB, glassB;
    Material mgl;
    mgl.name = "wall_art/glass";
    mgl.albedo = vec3(0.97f, 0.985f, 0.975f);
    mgl.roughness = 0.03f;
    uint32_t glassM = m.material(mgl);
    for (const FrameDef& fd : frames) {
        const float lip = 0.006f, reb = 0.0065f;
        float rO = fd.black ? 0.0022f : 0.0028f, rI = fd.black ? 0.0012f : 0.0015f;
        std::vector<vec2> prof = frameProfile(fd.F, fd.D, rO, rI, lip, reb);
        MeshBuilder fb;
        const vec3 X(1, 0, 0), Y(0, 1, 0);
        // top, bottom, left, right bars; per-bar grain offsets
        struct BarDef { vec3 t, nOut; float ha, hp; };
        BarDef bars[4] = {{X, Y, fd.W / 2, fd.H / 2}, {X * -1.0f, Y * -1.0f, fd.W / 2, fd.H / 2}, {Y * -1.0f, X * -1.0f, fd.H / 2, fd.W / 2}, {Y, X, fd.H / 2, fd.W / 2}};
        for (const BarDef& bd : bars) {
            // each bar sits a hair proud or shy of its neighbours at the mitres (real joinery)
            MeshBuilder one;
            addBar(one, prof, bd.t, bd.nOut, bd.ha, bd.hp, m.rng.uniform() * kOakTile, 0.02f + m.rng.uniform() * 0.18f);
            one.transform(translate({0, 0, (m.rng.uniform() - 0.5f) * 0.0005f}));
            fb.append(one);
        }
        // clear felt bumpers on the back at the bottom corners (what keeps it off the wall)
        for (float sx : {-1.0f, 1.0f}) {
            MeshBuilder bmp;
            bmp.cylinder({0, 0, 0}, 0.0055f, 0.0023f, 10);
            bmp.transform(translate({sx * (fd.W / 2 - 0.025f), -fd.H / 2 + 0.02f, -0.0021f}) * rotX(90.0f));
            fb.append(bmp);
        }

        // stack inside the rebate: glass, mat, print
        float sightW = fd.W - 2 * fd.F, sightH = fd.H - 2 * fd.F;
        float inset = reb - 0.0012f;  // how far the sheets reach under the lip
        float gW = sightW + 2 * inset, gH = sightH + 2 * inset;
        float zG = fd.D - lip - 0.0003f;       // glass front
        float zM = zG - 0.0022f;               // mat top surface
        const float matT = 0.0016f;
        float zP = zM - matT - 0.0002f;        // print
        float wx0 = -fd.artW / 2, wx1 = fd.artW / 2, wy0 = -fd.artH / 2 + fd.shiftY, wy1 = fd.artH / 2 + fd.shiftY;
        float mx0 = -gW / 2, mx1 = gW / 2, my0 = -gH / 2, my1 = gH / 2;
        const float S = 0.8f;  // uv per metre on the mat region (isotropic)
        float muc = 0.5f * (kMatR.u0 + kMatR.u1), mvc = 0.5f * (kMatR.v0 + kMatR.v1);
        float jitter = (m.rng.uniform() - 0.5f) * 0.1f;
        MeshBuilder mat, core, pr;
        // mat top surface: four strips around the bevelled window
        float bx0 = wx0 - matT, bx1 = wx1 + matT, by0 = wy0 - matT, by1 = wy1 + matT;
        flatQuad(mat, mx0, by1, mx1, my1, zM, [&](float x, float y) { return vec2(muc + jitter + x * S, mvc + (y - 0.5f * (by1 + my1)) * S); });
        flatQuad(mat, mx0, my0, mx1, by0, zM, [&](float x, float y) { return vec2(muc - jitter + x * S, mvc + (y - 0.5f * (my0 + by0)) * S); });
        flatQuad(mat, mx0, by0, bx0, by1, zM, [&](float x, float y) { return vec2(muc + jitter * 0.5f + y * S, mvc + (x - 0.5f * (mx0 + bx0)) * S); });
        flatQuad(mat, bx1, by0, mx1, by1, zM, [&](float x, float y) { return vec2(muc - jitter * 0.5f + y * S, mvc + (x - 0.5f * (bx1 + mx1)) * S); });
        // 45-degree bevel (white core), facing into the window
        const float s2 = 0.70710678f;
        vec2 cuv(muc, mvc);
        quad4(core, {bx0, by1, zM}, {bx1, by1, zM}, {wx1, wy1, zM - matT}, {wx0, wy1, zM - matT}, vec3(0, -s2, s2), cuv);
        quad4(core, {bx0, by0, zM}, {wx0, wy0, zM - matT}, {wx1, wy0, zM - matT}, {bx1, by0, zM}, vec3(0, s2, s2), cuv);
        quad4(core, {bx0, by0, zM}, {bx0, by1, zM}, {wx0, wy1, zM - matT}, {wx0, wy0, zM - matT}, vec3(s2, 0, s2), cuv);
        quad4(core, {bx1, by0, zM}, {wx1, wy0, zM - matT}, {wx1, wy1, zM - matT}, {bx1, by1, zM}, vec3(-s2, 0, s2), cuv);
        // print: image + paper margin, mapped onto its atlas region
        const Rect& r = artR[fd.art];
        float px0 = wx0 - kPaperMargin, px1 = wx1 + kPaperMargin, py0 = wy0 - kPaperMargin, py1 = wy1 + kPaperMargin;
        // the paper is not dead flat: a slight cockle behind the glass (only ever sinks back)
        {
            uint32_t cs = 500u + uint32_t(fd.art) * 13u;
            MeshBuilder sh;
            sh.sheet(14, 18, [&](float s, float t) {
                float x = lerpf(px0, px1, s), y = lerpf(py0, py1, t);
                float w = fbm(s * 2.5f, t * 3.0f, cs, 2);
                return vec3(x, y, zP - 0.0007f * w);
            });
            for (Vertex& v : sh.vertices) {
                v.u = r.u0 + (v.px - px0) / (px1 - px0) * (r.u1 - r.u0);
                v.v = r.v0 + (v.py - py0) / (py1 - py0) * (r.v1 - r.v0);
            }
            pr.append(sh);
        }
        // backing board behind everything (seen only through the rebate gap)
        flatQuad(pr, mx0, my0, mx1, my1, 0.0015f, [&](float, float) { return vec2(muc, mvc); });

        // hang: lean about the bottom back edge, tilt in the wall plane, position
        float leanDeg = std::atan2(fd.lean, fd.H) / kDegToRad;
        mat4 xf = translate({fd.cx, fd.cy, 0.002f}) * rotZ(fd.tiltDeg) * translate({0, -fd.H / 2, 0}) * rotX(leanDeg) * translate({0, fd.H / 2, 0});
        // the real pane: glossy dielectric sheet resting under the lip
        MeshBuilder gl;
        flatQuad(gl, mx0, my0, mx1, my1, zG, [&](float x, float y) { return vec2(x, y); });
        for (MeshBuilder* mb : {&fb, &mat, &core, &pr, &gl}) mb->transform(xf);
        glassB.append(gl);
        // a small postcard tucked under the lip of the right frame (bottom right corner)
        if (fd.art == 2) {
            const float cw = 0.062f, ch = 0.088f, bdr = 0.0035f;
            float zc = zG + 0.0003f;
            const Rect& rc = kLeftR;  // a different crop: the botanical sprig
            MeshBuilder cb, cp;
            flatQuad(cb, -cw / 2, -ch / 2, cw / 2, ch / 2, zc, [&](float, float) { return vec2(muc, mvc); });
            flatQuad(cp, -cw / 2 + bdr, -ch / 2 + bdr * 3.5f, cw / 2 - bdr, ch / 2 - bdr, zc + 0.00006f, [&](float x, float y) {
                float s = (x + cw / 2) / cw, t = (y + ch / 2) / ch;
                return vec2(lerpf(rc.u0, rc.u1, 0.22f + 0.56f * s), lerpf(rc.v0, rc.v1, 0.12f + 0.76f * t));
            });
            mat4 cx = xf * translate({sightW / 2 - cw / 2 + 0.010f, -sightH / 2 + ch / 2 - 0.014f, 0}) * rotZ(-7.0f);
            cb.transform(cx);
            cp.transform(cx);
            coreB.append(cb);
            printB.append(cp);
        }
        // pencil signature scribble on the mat under the centre print's window (no text)
        if (fd.art == 0) {
            std::vector<vec3> sg;
            for (int i = 0; i <= 40; ++i) {
                float t = float(i) / 40.0f;
                float x = wx1 - 0.055f + 0.045f * t + 0.0025f * std::sin(t * 31.0f);
                float y = wy0 - 0.013f + 0.0035f * std::sin(t * 23.0f + 0.5f) * (1.0f - 0.6f * t) + 0.002f * t;
                sg.push_back({x, y, zM + 0.00012f});
            }
            MeshBuilder s1;
            s1.tube(sg, 0.00022f, 4, false);
            // short underline flick
            s1.tube({{wx1 - 0.050f, wy0 - 0.0185f, zM + 0.00012f}, {wx1 - 0.030f, wy0 - 0.0190f, zM + 0.00012f}, {wx1 - 0.012f, wy0 - 0.0178f, zM + 0.00012f}},
                    0.00018f, 4, false);
            s1.transform(xf);
            graphB.append(s1);
        }
        // picture hook in the wall and the hanging wire behind the frame
        {
            float hy = fd.cy + fd.H / 2 - 0.045f;
            MeshBuilder hk;
            hk.roundedBox({-0.006f, -0.011f, 0.0f}, {0.006f, 0.011f, 0.0012f}, 0.0005f);   // plate
            hk.transform(translate({fd.cx, hy, 0.0f}));
            metalB.append(hk);
            MeshBuilder nh;
            nh.cylinder({0, 0, 0}, 0.0019f, 0.0009f, 10);
            nh.transform(translate({fd.cx, hy + 0.007f, 0.0012f}) * rotX(90.0f));
            metalB.append(nh);
            vec3 hookTip(fd.cx, hy - 0.006f, 0.004f);
            for (float sx : {-1.0f, 1.0f}) {
                vec3 eye = (xf * vec4(sx * (fd.W / 2 - fd.F - 0.01f), fd.H / 2 - 0.12f, 0.0005f, 1.0f)).xyz();
                metalB.tube({eye, (eye + hookTip) * 0.5f + vec3(0, 0, 0.0004f), hookTip}, 0.0006f, 5, true);
            }
        }
        (fd.black ? blackB : oakB).append(fb);
        matB.append(mat);
        coreB.append(core);
        printB.append(pr);
    }
    // ---- traces of hanging on the wall itself ----
    {
        const float zw = 0.0002f;
        // pencil level line and centre tick above the centre frame's top left corner
        graphB.tube({{-0.262f, 0.3545f, zw}, {-0.240f, 0.3552f, zw}, {-0.228f, 0.3549f, zw}}, 0.00028f, 4, false);
        graphB.tube({{0.0004f, 0.357f, zw}, {0.0f, 0.366f, zw}}, 0.00026f, 4, false);
        // small pencil cross beside a filled old nail hole above the left frame
        graphB.tube({{-0.356f, 0.236f, zw}, {-0.350f, 0.242f, zw}}, 0.00024f, 4, false);
        graphB.tube({{-0.356f, 0.242f, zw}, {-0.350f, 0.236f, zw}}, 0.00024f, 4, false);
        MeshBuilder fl;
        fl.sphere({0, 0, 0}, 1.0f, 10, 5);
        for (d3::gfx::Vertex& v : fl.vertices) {
            v.px *= 0.0032f;
            v.py *= 0.0026f;
            v.pz = std::max(0.0f, v.pz) * 0.00035f;
        }
        fl.transform(translate({-0.372f, 0.231f, 0.0f}));
        fillB.append(fl);
        // a forgotten scrap of painter's tape near the right frame, one corner lifting
        tapeB.sheet(4, 4, [](float s, float t) {
            float lift = std::max(0.0f, s + t - 1.3f);
            return vec3(-0.011f + 0.022f * s, -0.008f + 0.016f * t, 0.00025f + 0.004f * lift * lift);
        });
        tapeB.transform(translate({0.645f, 0.212f, 0.0f}) * rotZ(9.0f));
    }
    m.b = std::move(metalB);
    m.emit(metalM);
    m.b = std::move(graphB);
    m.emit(graphM);
    m.b = std::move(fillB);
    m.emit(fillM);
    m.b = std::move(tapeB);
    m.emit(tapeM, true);
    m.b = std::move(oakB);
    m.emit(oakM);
    m.b = std::move(blackB);
    m.emit(blackM);
    m.b = std::move(matB);
    m.b.append(printB);
    m.emit(printM);
    m.b = std::move(coreB);
    m.emit(coreM);
    m.b = std::move(glassB);
    m.emit(glassM, false, false, DrawKind::Glass);
}
