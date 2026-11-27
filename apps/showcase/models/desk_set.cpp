// Things on the work desk (origin = centre of the desk top, y = 0 on the top surface,
// footprint 1.30 x 0.65 m, the sitter is on +Z): a spring-balanced task lamp with a
// round shade, an open laptop with its screen off and a charging cable, a felt desk mat,
// an open hardcover notebook with a pen and a ribbon, three loose A4 printouts, a sticky
// note, a reactive-glaze mug holding pencils, a pen and a marker, and an echeveria in a
// terracotta pot with a saucer. All designs are original; printed and written matter
// is "greeked" (word shapes without letters).
//
// Two textures: an atlas for paper / felt / book cloth / aluminium and one for the
// ceramics, leaves, pencil wood and gravel. Every mesh maps its UVs into its region of
// the atlas (uvScale = 1, UVs in tile units).
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "model.h"

namespace {
using namespace showcase;

constexpr float PI = 3.14159265f;

float sat(float x) { return clampf(x, 0.0f, 1.0f); }
float sstep(float a, float b, float x) {
    float t = sat((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
vec3 mix3(vec3 a, vec3 b, float t) { return a * (1.0f - t) + b * t; }
uint32_t hsh(int a, int b, uint32_t s) {
    uint32_t h = uint32_t(a) * 0x8da6b343u ^ uint32_t(b) * 0xd8163841u ^ (s * 0xcb1ab31fu + 0x9e3779b9u);
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return h;
}
float h01(int a, int b, uint32_t s) { return float(hsh(a, b, s) & 0xFFFFFF) / 16777215.0f; }
int wrapi(int a, int n) { return ((a % n) + n) % n; }

// ---------------------------------------------------------------------------
// Atlas regions (tile UV). Margins between regions keep mip levels from bleeding.
struct Rgn {
    float u0, v0, su, sv;
    vec2 at(float x, float y) const { return {u0 + clampf(x, 0.0f, 1.0f) * su, v0 + clampf(y, 0.0f, 1.0f) * sv}; }
    vec2 local(float u, float v) const { return {(u - u0) / su, (v - v0) / sv}; }
};
// atlas A: paper, notebook, cloth, felt, sticky note, aluminium
const Rgn rA4{0.008f, 0.008f, 0.484f, 0.684f};
const Rgn rBook{0.508f, 0.008f, 0.484f, 0.344f};
const Rgn rEdge{0.508f, 0.368f, 0.234f, 0.080f};
const Rgn rCloth{0.508f, 0.464f, 0.234f, 0.228f};
const Rgn rFelt{0.758f, 0.368f, 0.234f, 0.234f};
const Rgn rNote{0.008f, 0.712f, 0.234f, 0.234f};
const Rgn rAlu{0.258f, 0.712f, 0.484f, 0.280f};
// atlas B: ceramics, leaves, wood, gravel
const Rgn rGlaze{0.008f, 0.008f, 0.484f, 0.484f};
const Rgn rTerra{0.508f, 0.008f, 0.484f, 0.484f};
const Rgn rLeaf{0.008f, 0.508f, 0.109f, 0.484f};
const Rgn rLeafDry{0.133f, 0.508f, 0.109f, 0.484f};
const Rgn rWood{0.258f, 0.508f, 0.109f, 0.484f};
const Rgn rGravel{0.383f, 0.508f, 0.234f, 0.234f};

struct Tex {
    vec3 c;
    float rough;
    float h;
};

// ---------------------------------------------------------------------------
// "Greeked" text: word shapes on a baseline, no letters.
struct TL {
    float yb, xL, xR, xh, cov;
    uint32_t seed;
    bool hand;
};

float wordsCov(float x, float y, const TL& l) {
    if (y < l.yb - l.xh * 1.9f - 0.6f || y > l.yb + l.xh * 0.7f + 0.6f || x < l.xL - 1.0f || x > l.xR + 1.0f) return 0.0f;
    float yy = y, xx = x;
    if (l.hand) {
        yy += 0.5f * (noise2(x * 0.06f, float(l.seed % 89u) * 1.7f, l.seed) - 0.5f);  // wandering baseline
        xx += (l.yb - y) * 0.28f;                                                       // slant
    }
    float wx = l.xL;
    for (int w = 0; w < 90; ++w) {
        float len = l.xh * (1.1f + (l.hand ? 5.0f : 4.2f) * h01(w, int(l.seed), 17u));
        if (wx + len > l.xR) {
            if (w > 0) break;
            len = l.xR - wx;
        }
        if (xx < wx - 0.5f) return 0.0f;
        if (xx <= wx + len + 0.5f) {
            float ex = sstep(wx - 0.3f, wx + 0.3f, xx) * (1.0f - sstep(wx + len - 0.3f, wx + len + 0.3f, xx));
            float lw = l.xh * (l.hand ? 0.55f : 0.5f);
            float asc = sstep(0.62f, 0.80f, noise2(xx / lw + 13.7f, float(l.seed % 97u) * 0.31f, l.seed + 5u));
            float dsc = sstep(0.70f, 0.85f, noise2(xx / lw + 41.3f, float(l.seed % 83u) * 0.27f, l.seed + 9u));
            float top = l.yb - l.xh * (1.0f + 0.65f * asc), bot = l.yb + l.xh * 0.5f * dsc;
            float ey = sstep(top - 0.25f, top + 0.25f, yy) * (1.0f - sstep(bot - 0.25f, bot + 0.25f, yy));
            float n = noise2(xx / lw, float(l.seed % 101u) * 0.71f + yy * 0.15f, l.seed + 1u);
            float let = l.hand ? 0.25f + 0.75f * sstep(0.35f, 0.75f, n) : 0.40f + 0.60f * sstep(0.25f, 0.70f, n);
            return ex * ey * let * l.cov;
        }
        wx += len + l.xh * (l.hand ? 1.0f : 0.75f) * (0.8f + 0.4f * h01(w, 3, l.seed));
    }
    return 0.0f;
}

const std::vector<TL>& a4Lines() {
    static const std::vector<TL> L = [] {
        std::vector<TL> v;
        v.push_back({29.0f, 25.0f, 122.0f, 4.0f, 0.92f, 11u, false});
        v.push_back({35.0f, 25.0f, 98.0f, 1.8f, 0.55f, 12u, false});
        float y = 47.0f;
        auto para = [&](int n, uint32_t sd) {
            for (int i = 0; i < n; ++i) {
                float xR = (i == n - 1) ? 25.0f + 165.0f * (0.30f + 0.50f * h01(int(sd), i, 99u)) : 190.0f;
                v.push_back({y, i == 0 ? 31.0f : 25.0f, xR, 1.9f, 0.82f, sd * 131u + uint32_t(i), false});
                y += 5.0f;
            }
            y += 3.0f;
        };
        para(7, 1u);
        para(9, 2u);
        v.push_back({190.0f, 72.0f, 143.0f, 1.6f, 0.6f, 77u, false});  // figure caption
        y = 200.0f;
        para(6, 3u);
        para(8, 4u);
        v.push_back({285.0f, 103.0f, 107.5f, 1.8f, 0.7f, 5u, false});  // page number
        return v;
    }();
    return L;
}

// Analytic box-filtered thin line (texel footprint `tx` mm, line width `w` mm).
float lineCov(float d, float w, float tx) {
    float a = std::fmax(-tx * 0.5f, -w * 0.5f - d), b = std::fmin(tx * 0.5f, w * 0.5f - d);
    return std::fmax(0.0f, b - a) / tx;
}
float segDist(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float t = sat(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy));
    float ex = px - (ax + dx * t), ey = py - (ay + dy * t);
    return std::sqrt(ex * ex + ey * ey);
}
float boxDist(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float qx = std::fabs(px - cx) - hx + r, qy = std::fabs(py - cy) - hy + r;
    float ox = std::fmax(qx, 0.0f), oy = std::fmax(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::fmin(std::fmax(qx, qy), 0.0f) - r;
}

Tex a4Page(float lx, float ly) {
    float x = lx * 210.0f, y = ly * 297.0f;
    float fib = fbm2(x * 0.55f, y * 0.55f, 701u, 3);
    float cloud = fbm2(x * 0.05f, y * 0.05f, 702u, 3);
    vec3 paper = vec3(0.80f, 0.795f, 0.772f) * (0.975f + 0.035f * fib + 0.02f * cloud);
    float cov = 0.0f;
    for (const TL& l : a4Lines()) cov = std::fmax(cov, wordsCov(x, y, l));
    if (x > 25.0f && x < 190.0f) cov = std::fmax(cov, 0.6f * lineCov(y - 38.6f, 0.35f, 0.42f));
    // bar chart figure
    if (x > 44.0f && x < 171.0f && y > 131.0f && y < 183.0f) {
        float f = 0.05f;
        float frame = std::fabs(boxDist(x, y, 107.5f, 157.0f, 62.5f, 25.0f, 0.0f));
        f = std::fmax(f, 0.5f * lineCov(frame, 0.35f, 0.42f));
        if (y > 138.0f && y < 176.0f) f = std::fmax(f, 0.7f * lineCov(x - 56.0f, 0.3f, 0.42f));
        if (x > 56.0f && x < 164.0f) f = std::fmax(f, 0.7f * lineCov(y - 176.0f, 0.3f, 0.42f));
        for (int i = 0; i < 8; ++i) {
            float bx = 62.0f + i * 12.5f, hgt = 9.0f + 27.0f * h01(i, 4, 333u);
            float inside = sstep(bx - 0.2f, bx + 0.2f, x) * (1.0f - sstep(bx + 7.8f, bx + 8.2f, x)) *
                           sstep(176.0f - hgt - 0.2f, 176.0f - hgt + 0.2f, y) * (1.0f - sstep(175.8f, 176.2f, y));
            f = std::fmax(f, inside * (i == 5 ? 0.75f : 0.42f));
        }
        cov = std::fmax(cov, f);
    }
    vec3 ink(0.028f, 0.028f, 0.032f);
    Tex t;
    t.c = mix3(paper, ink, cov);
    t.rough = lerpf(0.86f, 0.62f, cov);
    t.h = 0.5f + 0.10f * (fib - 0.5f) + 0.04f * cov;
    return t;
}

// Notebook spread, 296 x 210 mm, gutter at x = 148, cream ruled paper with handwriting.
const std::vector<TL>& bookLines() {
    static const std::vector<TL> L = [] {
        std::vector<TL> v;
        for (int k = 1; k <= 16; ++k) {
            if (k == 6 || k == 11) continue;
            float yl = 22.0f + 7.0f * k;
            float xR = 14.0f + 120.0f * (k == 1 ? 0.42f : 0.55f + 0.45f * h01(k, 1, 55u));
            v.push_back({yl - 0.6f, k == 1 ? 14.0f : 16.0f, xR, k == 1 ? 2.6f : 2.0f, 0.62f, 400u + uint32_t(k), true});
        }
        for (int k = 1; k <= 4; ++k) {
            float yl = 22.0f + 7.0f * k;
            float xR = 160.0f + 120.0f * (0.45f + 0.5f * h01(k, 2, 56u));
            v.push_back({yl - 0.6f, 160.0f, xR, 2.0f, 0.62f, 500u + uint32_t(k), true});
        }
        for (int k = 15; k <= 18; ++k) {
            float yl = 22.0f + 7.0f * k;
            float xR = 170.0f + 80.0f * (0.35f + 0.6f * h01(k, 3, 57u));
            v.push_back({yl - 0.6f, 170.0f, xR, 2.0f, 0.62f, 600u + uint32_t(k), true});
        }
        // words inside the diagram boxes
        v.push_back({74.0f, 178.0f, 198.0f, 2.0f, 0.62f, 701u, true});
        v.push_back({74.0f, 238.0f, 262.0f, 2.0f, 0.62f, 702u, true});
        v.push_back({104.0f, 204.0f, 232.0f, 2.0f, 0.62f, 703u, true});
        return v;
    }();
    return L;
}

Tex bookSpread(float lx, float ly) {
    float x = lx * 296.0f, y = ly * 210.0f;
    float fib = fbm2(x * 0.6f, y * 0.6f, 711u, 3);
    vec3 paper = vec3(0.795f, 0.745f, 0.635f) * (0.975f + 0.04f * fib);
    float gd = std::fabs(x - 148.0f);
    paper = paper * (0.88f + 0.12f * sstep(0.0f, 9.0f, gd));
    float rule = 0.0f;
    if (gd > 4.0f && y > 18.0f && y < 200.0f) {
        float k = std::round((y - 22.0f) / 7.0f);
        if (k >= 0.0f && k <= 25.0f) rule = lineCov(y - (22.0f + 7.0f * k), 0.3f, 0.6f);
    }
    vec3 c = mix3(paper, vec3(0.42f, 0.50f, 0.60f), rule * 0.55f);
    float cov = 0.0f;
    for (const TL& l : bookLines()) cov = std::fmax(cov, wordsCov(x, y, l));
    // heading underline (left page)
    if (x > 14.0f && x < 66.0f) cov = std::fmax(cov, 0.6f * lineCov(y - (29.0f + 0.9f + 0.3f * std::sin(x * 0.07f)), 0.45f, 0.6f));
    // right page diagram: three boxes and two arrows, a short checklist
    if (x > 150.0f) {
        float d = 1e9f;
        d = std::fmin(d, std::fabs(boxDist(x, y, 188.0f, 72.0f, 18.0f, 7.0f, 2.0f)));
        d = std::fmin(d, std::fabs(boxDist(x, y, 250.0f, 72.0f, 18.0f, 7.0f, 2.0f)));
        d = std::fmin(d, std::fabs(boxDist(x, y, 218.0f, 102.0f, 22.0f, 7.0f, 2.0f)));
        d = std::fmin(d, segDist(x, y, 192.0f, 79.5f, 208.0f, 94.0f));
        d = std::fmin(d, segDist(x, y, 246.0f, 79.5f, 230.0f, 94.0f));
        d = std::fmin(d, segDist(x, y, 208.0f, 94.0f, 203.5f, 92.8f));
        d = std::fmin(d, segDist(x, y, 208.0f, 94.0f, 207.0f, 89.5f));
        d = std::fmin(d, segDist(x, y, 230.0f, 94.0f, 234.5f, 92.8f));
        d = std::fmin(d, segDist(x, y, 230.0f, 94.0f, 231.0f, 89.5f));
        for (int k = 15; k <= 18; ++k) {
            float yl = 22.0f + 7.0f * k;
            d = std::fmin(d, std::fabs(boxDist(x, y, 161.5f, yl - 2.2f, 2.2f, 2.2f, 0.3f)));
            if (k <= 16) {
                d = std::fmin(d, segDist(x, y, 160.0f, yl - 2.6f, 161.4f, yl - 0.9f));
                d = std::fmin(d, segDist(x, y, 161.4f, yl - 0.9f, 164.6f, yl - 5.6f));
            }
        }
        cov = std::fmax(cov, 0.62f * (1.0f - sstep(0.15f, 0.55f, d)));
    }
    vec3 ink(0.012f, 0.018f, 0.075f);
    Tex t;
    t.c = mix3(c, ink, cov);
    t.rough = lerpf(0.88f, 0.55f, cov);
    t.h = 0.5f + 0.10f * (fib - 0.5f);
    return t;
}

Tex pageEdge(float lx, float ly) {
    float n = fbm2(lx * 3.0f, ly * 14.0f, 721u, 3);
    float s = fbm2(lx * 40.0f, ly * 3.0f, 722u, 2);
    Tex t;
    t.c = vec3(0.75f, 0.70f, 0.60f) * (0.86f + 0.10f * n + 0.05f * s) * (0.92f + 0.08f * sstep(0.0f, 0.2f, ly));
    t.rough = 0.92f;
    t.h = 0.5f + 0.3f * (n - 0.5f);
    return t;
}

Tex bookCloth(float lx, float ly) {
    float s1 = fbm2(lx * 6.0f, ly * 60.0f, 731u, 2);
    float s2 = fbm2(lx * 45.0f, ly * 5.0f, 732u, 2);
    float big = fbm2(lx * 3.0f, ly * 3.0f, 733u, 3);
    // plain weave, ~1.9 mm thread pitch (cover ~150 x 214 mm), slubbed weft
    float wx = lx * 80.0f, wy = ly * 112.0f;  // coarse buckram, >= 3 texels per thread
    float cxw = wx - std::floor(wx) - 0.5f, cyw = wy - std::floor(wy) - 0.5f;
    bool over = ((int(std::floor(wx)) + int(std::floor(wy))) & 1) != 0;
    float warp = 1.0f - 4.0f * cxw * cxw, weft = 1.0f - 4.0f * cyw * cyw;
    float weave = over ? warp : weft;
    float slub = sstep(0.62f, 0.85f, fbm2(lx * 4.0f, ly * 300.0f, 735u, 2));
    vec3 c = vec3(0.150f, 0.022f, 0.026f) * (0.80f + 0.14f * s1 + 0.08f * s2 + 0.12f * big + 0.10f * weave + 0.10f * slub);
    float dx = std::fmin(lx, 1.0f - lx) * 152.0f, dy = std::fmin(ly, 1.0f - ly) * 214.0f;
    float edge = 1.0f - sstep(0.4f, 3.5f, std::fmin(dx, dy));
    float corner = 1.0f - sstep(2.0f, 14.0f, std::sqrt(dx * dx + dy * dy));
    float wn = fbm2(lx * 30.0f, ly * 40.0f, 734u, 3);
    float wear = sat(std::fmax(edge * 0.8f, corner) * (0.45f + 0.9f * wn));
    c = mix3(c, vec3(0.34f, 0.21f, 0.20f), wear * 0.65f);
    Tex t;
    t.c = c;
    t.rough = 0.80f + 0.08f * wear;
    t.h = 0.5f + 0.15f * (s1 - 0.5f) + 0.1f * (s2 - 0.5f) + 0.25f * (weave - 0.5f) * (1.0f - 0.6f * wear) + 0.1f * slub;
    return t;
}

// Grey wool felt, tileable within its region (the mat repeats it every 10 cm):
// heathered fibres (short strokes of lighter / darker wool at random angles, 0.2-0.6 mm
// thick, 2-5 mm long), cloudy density mottling at 1-3 cm and small pills.
Tex felt(float lx, float ly) {
    float n = fbm2(lx * 12.0f, ly * 12.0f, 741u, 3, 12);
    float n2 = fbm2(lx * 48.0f, ly * 48.0f, 742u, 2, 48);
    float big = fbm2(lx * 4.0f, ly * 4.0f, 743u, 3, 4);
    const int G = 20;  // fibre cells per tile (5 mm; atlas texel ~0.4 mm)
    float gx = lx * G, gy = ly * G;
    int ix = int(std::floor(gx)), iy = int(std::floor(gy));
    float fl = 0.0f, fd = 0.0f, pill = 0.0f;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = wrapi(ix + dx, G), cy = wrapi(iy + dy, G);
            float ox = float(ix + dx), oy = float(iy + dy);
            for (int k = 0; k < 3; ++k) {
                int kk = cx * 3 + k;
                float px = ox + h01(kk, cy, 744u), py = oy + h01(kk, cy, 745u);
                float a = h01(kk, cy, 746u) * PI;
                float L = 0.5f + 0.7f * h01(kk, cy, 747u);
                float ca = std::cos(a), sa = std::sin(a);
                float rx = gx - px, ry = gy - py;
                float along = rx * ca + ry * sa, across = -rx * sa + ry * ca;
                float w = 0.16f + 0.08f * h01(kk, cy, 748u);
                float s = (1.0f - sstep(w * 0.5f, w, std::fabs(across))) * (1.0f - sstep(L * 0.7f, L, std::fabs(along)));
                float tone = h01(kk, cy, 749u);
                if (tone < 0.35f) fl = std::fmax(fl, s);
                else if (tone > 0.75f) fd = std::fmax(fd, s);
            }
            if (h01(cx, cy, 750u) < 0.05f) {
                float px = ox + 0.5f, py = oy + 0.5f;
                float d = std::sqrt((gx - px) * (gx - px) + (gy - py) * (gy - py));
                pill = std::fmax(pill, 1.0f - sstep(0.18f, 0.32f, d));
            }
        }
    vec3 c = vec3(0.060f, 0.061f, 0.065f) * (0.84f + 0.14f * n + 0.08f * n2 + 0.16f * (big - 0.5f));
    c = mix3(c, vec3(0.082f, 0.081f, 0.082f), 0.30f * fl);
    c = mix3(c, vec3(0.044f, 0.045f, 0.048f), 0.30f * fd);
    c = mix3(c, vec3(0.078f, 0.077f, 0.078f), 0.4f * pill);
    Tex t;
    t.c = c;
    t.rough = 0.90f + 0.05f * n2 + 0.04f * pill;
    t.h = 0.5f + 0.10f * (n2 - 0.5f) + 0.10f * (n - 0.5f) + 0.05f * (fl + fd) + 0.2f * pill;
    return t;
}

Tex stickyNote(float lx, float ly) {
    float x = lx * 76.0f, y = ly * 76.0f;
    float fib = fbm2(x * 0.7f, y * 0.7f, 751u, 3);
    vec3 c = vec3(0.80f, 0.69f, 0.22f) * (0.97f + 0.05f * fib);
    static const TL lines[4] = {{28.0f, 9.0f, 58.0f, 2.8f, 0.75f, 801u, true},
                                {39.0f, 9.0f, 64.0f, 2.8f, 0.75f, 802u, true},
                                {50.0f, 9.0f, 44.0f, 2.8f, 0.75f, 803u, true},
                                {61.0f, 14.0f, 52.0f, 2.8f, 0.75f, 804u, true}};
    float cov = 0.0f;
    for (const TL& l : lines) cov = std::fmax(cov, wordsCov(x, y, l));
    if (x > 8.0f && x < 46.0f) cov = std::fmax(cov, 0.75f * lineCov(y - (48.4f + 0.02f * (x - 8.0f)), 0.5f, 0.32f));  // crossed out
    Tex t;
    t.c = mix3(c, vec3(0.010f, 0.012f, 0.040f), cov);
    t.rough = (y < 15.0f ? 0.68f : 0.84f) - 0.2f * cov;
    t.h = 0.5f + 0.3f * (fib - 0.5f);
    return t;
}

// Bead-blasted aluminium of the laptop deck: colour = F0, palm rests polished by use.
Tex alu(float lx, float ly) {
    float n = fbm2(lx * 30.0f, ly * 22.0f, 761u, 3);
    float fine = fbm2(lx * 160.0f, ly * 110.0f, 762u, 2);
    vec3 c = vec3(0.80f, 0.81f, 0.82f) * (0.975f + 0.03f * n);
    float rough = 0.56f + 0.04f * (n - 0.5f);
    auto ell = [&](float cx, float cy, float rx, float ry) {
        float dx = (lx - cx) / rx, dy = (ly - cy) / ry;
        return 1.0f - sstep(0.55f, 1.0f, std::sqrt(dx * dx + dy * dy));
    };
    float palm = std::fmax(ell(0.21f, 0.82f, 0.16f, 0.17f), ell(0.79f, 0.82f, 0.16f, 0.17f));
    float smudge = 0.0f;
    for (int i = 0; i < 7; ++i) {
        float cx = 0.15f + 0.7f * h01(i, 1, 763u), cy = 0.62f + 0.33f * h01(i, 2, 763u);
        smudge = std::fmax(smudge, ell(cx, cy, 0.025f + 0.02f * h01(i, 3, 763u), 0.035f) * (0.5f + 0.5f * fine));
    }
    // fine dust settled along the far edge (under the screen) and a lid-contact line
    float dust = sstep(0.25f, 0.0f, ly) * sstep(0.45f, 0.75f, fbm2(lx * 70.0f, ly * 70.0f, 764u, 2));
    float contact = 1.0f - sstep(0.004f, 0.012f, std::fabs(ly - 0.035f));
    rough += 0.10f * dust - 0.06f * contact;
    rough -= 0.09f * palm + 0.10f * smudge;
    c = mix3(c * (1.0f - 0.04f * palm), vec3(0.55f, 0.54f, 0.52f), 0.25f * dust);
    Tex t;
    t.c = c;
    t.rough = rough;
    t.h = 0.5f + 0.06f * (fine - 0.5f);
    return t;
}

Tex neutral() { return {vec3(0.5f), 0.8f, 0.5f}; }

Tex sampleA(float u, float v) {
    if (u < 0.5f && v < 0.70f) {
        vec2 l = rA4.local(u, v);
        return a4Page(sat(l.x), sat(l.y));
    }
    if (u >= 0.5f && v < 0.36f) {
        vec2 l = rBook.local(u, v);
        return bookSpread(sat(l.x), sat(l.y));
    }
    if (u >= 0.5f && u < 0.75f && v < 0.456f) {
        vec2 l = rEdge.local(u, v);
        return pageEdge(l.x, sat(l.y));
    }
    if (u >= 0.5f && u < 0.75f && v < 0.70f) {
        vec2 l = rCloth.local(u, v);
        return bookCloth(sat(l.x), sat(l.y));
    }
    if (u >= 0.75f && v < 0.70f) {
        vec2 l = rFelt.local(u, v);
        return felt(l.x, l.y);
    }
    if (v >= 0.70f && u < 0.25f) {
        vec2 l = rNote.local(u, v);
        return stickyNote(sat(l.x), sat(l.y));
    }
    if (v >= 0.70f && u < 0.75f) {
        vec2 l = rAlu.local(u, v);
        return alu(sat(l.x), sat(l.y));
    }
    return neutral();
}

// ---- atlas B ------------------------------------------------------------
// Mug: lathe v runs from the underside (0) over the foot (0.07), the outer wall,
// the rim (0.485) and the inner wall down to the inside bottom (1).
Tex glaze(float lx, float ly) {
    vec3 deep(0.012f, 0.070f, 0.085f), light(0.17f, 0.28f, 0.25f), amber(0.30f, 0.16f, 0.065f);
    vec3 liner(0.70f, 0.655f, 0.55f), clay(0.52f, 0.43f, 0.29f);
    float w1 = fbm2(lx * 8.0f, ly * 3.0f, 771u, 3, 8);
    float streak = fbm2(lx * 24.0f + w1 * 3.0f, ly * 2.5f, 772u, 3, 24);
    float fine = fbm2(lx * 64.0f, ly * 64.0f, 773u, 2, 64);
    float gEdge = 0.088f + 0.018f * (fbm2(lx * 20.0f, 0.5f, 774u, 2, 20) - 0.5f) -
                  0.022f * sstep(0.74f, 0.92f, noise2(lx * 36.0f, 0.5f, 775u, 36));
    Tex t;
    float bead = 0.0f;
    if (ly < gEdge) {
        t.c = clay * (0.90f + 0.12f * fine);
        t.rough = 0.82f;
        t.h = 0.5f + 0.25f * (fine - 0.5f);
    } else if (ly < 0.50f) {
        float k = sstep(0.42f, 0.78f, streak) * (0.35f + 0.65f * sstep(0.20f, 0.46f, ly));
        vec3 c = mix3(deep, light, k * 0.75f);
        float pool = 1.0f - sstep(0.0f, 0.05f, ly - gEdge);
        c = c * (1.0f - 0.35f * pool);
        float rim = 1.0f - sstep(0.0f, 0.03f, std::fabs(ly - 0.487f));
        c = mix3(c, amber, rim * (0.55f + 0.3f * streak));
        t.c = c;
        t.rough = 0.07f + 0.04f * fine;
        bead = 1.0f - sstep(0.0f, 0.012f, ly - gEdge);
        t.h = 0.5f + 0.25f * bead + 0.03f * (streak - 0.5f);
    } else {
        float over = 0.535f + 0.012f * (noise2(lx * 18.0f, 1.5f, 776u, 18) - 0.5f);
        if (ly < over) {
            t.c = mix3(deep, amber, (1.0f - sstep(0.0f, 0.035f, ly - 0.487f)) * 0.55f);
        } else {
            vec3 c = liner * (0.95f + 0.06f * fine);
            c = mix3(c, vec3(0.30f, 0.28f, 0.25f), sstep(0.86f, 1.0f, ly) * 0.35f * (0.6f + 0.6f * fine));  // dust
            t.c = c;
        }
        t.rough = 0.09f + 0.04f * fine + 0.25f * sstep(0.86f, 1.0f, ly);
        t.h = 0.5f;
    }
    // iron speckles through glaze and clay
    float gx = lx * 150.0f, gy = ly * 170.0f;
    int ix = int(std::floor(gx)), iy = int(std::floor(gy));
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ix + dx, cy = iy + dy;
            int hx = wrapi(cx, 150);
            if (h01(hx, cy, 777u) > 0.22f) continue;
            float px = cx + 0.2f + 0.6f * h01(hx, cy, 778u), py = cy + 0.2f + 0.6f * h01(hx, cy, 779u);
            float rr = 0.22f + 0.2f * h01(hx, cy, 780u);
            float d = std::sqrt((gx - px) * (gx - px) + (gy - py) * (gy - py));
            float s = 1.0f - sstep(rr * 0.6f, rr, d);
            t.c = t.c * (1.0f - 0.65f * s);
        }
    return t;
}

// Terracotta (pot and saucer). Pot v: foot 0..0.18, wall ..0.55, band 0.56..0.75,
// rim ..0.79, inside to 0.88.
Tex terracotta(float lx, float ly) {
    vec3 base(0.43f, 0.118f, 0.050f), dark(0.30f, 0.080f, 0.034f), effl(0.50f, 0.40f, 0.32f);
    float m1 = fbm2(lx * 12.0f, ly * 6.0f, 781u, 4, 12);
    float fine = fbm2(lx * 90.0f, ly * 90.0f, 782u, 2, 90);
    vec3 c = mix3(dark, base, 0.35f + 0.65f * m1) * (0.92f + 0.12f * fine);
    float zone = sstep(0.50f, 0.58f, ly) * (1.0f - sstep(0.80f, 0.84f, ly)) + 0.7f * (1.0f - sstep(0.10f, 0.22f, ly));
    float e = sstep(0.58f, 0.80f, fbm2(lx * 10.0f, ly * 8.0f, 783u, 4, 10)) * zone;
    c = mix3(c, effl, sat(e) * (0.10f + 0.45f * fine * fine));
    c = c * (1.0f - 0.22f * (1.0f - sstep(0.10f, 0.30f, ly)));     // water stain near the foot
    c = c * (1.0f - 0.30f * sstep(0.78f, 0.82f, ly));               // damp inside
    float rings = fbm2(lx * 3.0f, ly * 70.0f, 784u, 2, 3);
    Tex t;
    t.c = c;
    t.rough = 0.86f + 0.06f * sat(e);
    t.h = 0.5f + 0.25f * (rings - 0.5f) + 0.25f * (fine - 0.5f) + 0.15f * sat(e);
    return t;
}

Tex leaf(float lx, float ly, bool dry) {
    float sg = std::fabs(lx * 2.0f - 1.0f);
    float n = fbm2(lx * 6.0f, ly * 10.0f, 791u, 3);
    Tex t;
    if (dry) {
        float w = fbm2(lx * 3.0f, ly * 30.0f, 792u, 3);
        t.c = mix3(vec3(0.16f, 0.085f, 0.040f), vec3(0.36f, 0.25f, 0.14f), sstep(0.45f, 0.75f, n) * 0.7f + 0.2f * sg);
        t.rough = 0.85f;
        t.h = 0.5f + 0.6f * (w - 0.5f);
        return t;
    }
    vec3 c(0.215f, 0.360f, 0.300f);
    c = mix3(c, vec3(0.40f, 0.50f, 0.30f), 1.0f - sstep(0.0f, 0.28f, ly));
    float blush = std::fmax(sstep(0.78f, 1.0f, ly), sstep(0.72f, 1.0f, sg) * sstep(0.25f, 0.85f, ly) * 0.75f);
    c = mix3(c, vec3(0.55f, 0.17f, 0.19f), blush * 0.8f);
    c = mix3(c, vec3(0.42f, 0.48f, 0.47f), 0.22f + 0.14f * n);  // farina bloom
    float rub = sstep(0.70f, 0.82f, fbm2(lx * 4.0f + 7.0f, ly * 6.0f, 793u, 3));
    c = mix3(c, vec3(0.13f, 0.27f, 0.20f), rub * 0.7f);
    c = mix3(c, vec3(0.15f, 0.07f, 0.05f), sstep(0.965f, 0.99f, ly));
    t.c = c;
    t.rough = 0.58f - 0.25f * rub;
    t.h = 0.5f + 0.06f * (n - 0.5f);
    return t;
}

Tex pencilWood(float lx, float ly) {
    float grain = fbm2(lx * 20.0f, ly * 2.0f, 801u, 3, 20);
    float g = sstep(0.70f, 0.74f, ly);
    Tex t;
    t.c = mix3(vec3(0.60f, 0.36f, 0.20f) * (0.82f + 0.22f * grain), vec3(0.045f, 0.045f, 0.05f), g);
    t.rough = lerpf(0.62f, 0.33f, g);
    t.h = 0.5f + 0.25f * (grain - 0.5f) * (1.0f - g);
    return t;
}

Tex gravel(float lx, float ly) {
    float gx = lx * 20.0f, gy = ly * 20.0f;
    int ix = int(std::floor(gx)), iy = int(std::floor(gy));
    float best = 1e9f, hgt = 0.0f;
    int bi = 0, bj = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ix + dx, cy = iy + dy;
            for (int k = 0; k < 2; ++k) {
                float px = cx + h01(cx, cy * 3 + k, 811u), py = cy + h01(cx, cy * 3 + k, 812u);
                float rr = 0.30f + 0.28f * h01(cx, cy * 3 + k, 813u);
                float ex = (gx - px) / (rr * (0.8f + 0.4f * h01(cx, cy * 3 + k, 814u))), ey = (gy - py) / rr;
                float d = std::sqrt(ex * ex + ey * ey);
                if (d < 1.0f && d < best) {
                    best = d;
                    bi = cx * 3 + k;
                    bj = cy;
                    hgt = std::sqrt(1.0f - d * d);
                }
            }
        }
    Tex t;
    float soilN = fbm2(lx * 60.0f, ly * 60.0f, 815u, 2);
    if (best < 1.0f) {
        float k = h01(bi, bj, 816u);
        vec3 c = k < 0.35f ? vec3(0.17f, 0.165f, 0.155f) : k < 0.60f ? vec3(0.26f, 0.21f, 0.15f) : k < 0.85f ? vec3(0.065f, 0.06f, 0.055f) : k < 0.95f ? vec3(0.22f, 0.11f, 0.055f) : vec3(0.42f, 0.40f, 0.37f);
        t.c = c * (0.75f + 0.3f * hgt) * (0.9f + 0.2f * soilN);
        t.rough = 0.72f;
        t.h = 0.35f + 0.6f * hgt;
    } else {
        t.c = vec3(0.035f, 0.027f, 0.021f) * (0.8f + 0.4f * soilN);
        t.rough = 0.95f;
        t.h = 0.25f + 0.1f * soilN;
    }
    return t;
}

Tex sampleB(float u, float v) {
    if (v < 0.5f && u < 0.5f) {
        vec2 l = rGlaze.local(u, v);
        return glaze(l.x, sat(l.y));
    }
    if (v < 0.5f) {
        vec2 l = rTerra.local(u, v);
        return terracotta(l.x, sat(l.y));
    }
    if (u < 0.125f) {
        vec2 l = rLeaf.local(u, v);
        return leaf(sat(l.x), sat(l.y), false);
    }
    if (u < 0.25f) {
        vec2 l = rLeafDry.local(u, v);
        return leaf(sat(l.x), sat(l.y), true);
    }
    if (u < 0.375f) {
        vec2 l = rWood.local(u, v);
        return pencilWood(l.x, sat(l.y));
    }
    if (u < 0.625f && v < 0.75f) {
        vec2 l = rGravel.local(u, v);
        return gravel(l.x, l.y);
    }
    return neutral();
}

// ---------------------------------------------------------------------------
// Geometry helpers
uint32_t vtx(MeshBuilder& b, vec3 p, vec3 n, vec2 uv) {
    b.vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y});
    return uint32_t(b.vertices.size() - 1);
}
// Triangle wound so that its face normal agrees with the vertex normals.
void tri(MeshBuilder& b, uint32_t i0, uint32_t i1, uint32_t i2) {
    const auto &A = b.vertices[i0], &B = b.vertices[i1], &C = b.vertices[i2];
    vec3 pa(A.px, A.py, A.pz), pb(B.px, B.py, B.pz), pc(C.px, C.py, C.pz);
    vec3 fn = cross(pb - pa, pc - pa);
    if (dot(fn, fn) < 1e-20f) return;
    vec3 vn(A.nx + B.nx + C.nx, A.ny + B.ny + C.ny, A.nz + B.nz + C.nz);
    if (dot(fn, vn) < 0.0f) std::swap(i1, i2);
    b.indices.insert(b.indices.end(), {i0, i1, i2});
}
void quadIdx(MeshBuilder& b, uint32_t a, uint32_t c, uint32_t d, uint32_t e) {
    tri(b, a, c, d);
    tri(b, a, d, e);
}
void uvConst(MeshBuilder& b, size_t from, vec2 uv) {
    for (size_t i = from; i < b.vertices.size(); ++i) {
        b.vertices[i].u = uv.x;
        b.vertices[i].v = uv.y;
    }
}
void put(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src = MeshBuilder{};
}

struct Outline {
    std::vector<vec2> p, n;
    std::vector<float> s;
    float total = 0;
};
// Convex polygon (x, z) with rounded corners.
Outline roundedPoly(const std::vector<vec2>& poly, float rc, int segC) {
    Outline o;
    size_t N = poly.size();
    vec2 c{0, 0};
    for (const vec2& q : poly) {
        c.x += q.x / float(N);
        c.y += q.y / float(N);
    }
    auto edgeN = [&](vec2 a, vec2 b) {
        float ex = b.x - a.x, ey = b.y - a.y, l = std::sqrt(ex * ex + ey * ey);
        vec2 n{ey / l, -ex / l};
        float mx = 0.5f * (a.x + b.x) - c.x, my = 0.5f * (a.y + b.y) - c.y;
        if (n.x * mx + n.y * my < 0) n = {-n.x, -n.y};
        return n;
    };
    for (size_t i = 0; i < N; ++i) {
        vec2 pv = poly[(i + N - 1) % N], pc = poly[i], pn = poly[(i + 1) % N];
        vec2 n0 = edgeN(pv, pc), n1 = edgeN(pc, pn);
        float k = rc / (1.0f + n0.x * n1.x + n0.y * n1.y);
        vec2 C{pc.x - (n0.x + n1.x) * k, pc.y - (n0.y + n1.y) * k};
        float a0 = std::atan2(n0.y, n0.x), a1 = std::atan2(n1.y, n1.x), da = a1 - a0;
        while (da > PI) da -= 2 * PI;
        while (da < -PI) da += 2 * PI;
        for (int j = 0; j <= segC; ++j) {
            float a = a0 + da * float(j) / float(segC);
            vec2 n{std::cos(a), std::sin(a)};
            o.p.push_back({C.x + n.x * rc, C.y + n.y * rc});
            o.n.push_back(n);
        }
    }
    float acc = 0;
    for (size_t i = 0; i < o.p.size(); ++i) {
        if (i > 0) acc += std::hypot(o.p[i].x - o.p[i - 1].x, o.p[i].y - o.p[i - 1].y);
        o.s.push_back(acc);
    }
    o.total = acc + std::hypot(o.p[0].x - o.p.back().x, o.p[0].y - o.p.back().y);
    return o;
}
std::vector<vec2> rect(float hx, float hz) { return {{-hx, -hz}, {hx, -hz}, {hx, hz}, {-hx, hz}}; }

struct Prof {
    float o, y, nr, ny;
};
std::vector<Prof> roundProfile(float y0, float y1, float rb, float rt, int sb, int st) {
    std::vector<Prof> pr;
    if (rb > 0)
        for (int k = 0; k <= sb; ++k) {
            float a = -PI / 2 + PI / 2 * float(k) / float(sb);
            pr.push_back({-rb + rb * std::cos(a), y0 + rb + rb * std::sin(a), std::cos(a), std::sin(a)});
        }
    else
        pr.push_back({0, y0, 1, 0});
    if (rt > 0)
        for (int k = 0; k <= st; ++k) {
            float a = PI / 2 * float(k) / float(st);
            pr.push_back({-rt + rt * std::cos(a), y1 - rt + rt * std::sin(a), std::cos(a), std::sin(a)});
        }
    else
        pr.push_back({0, y1, 1, 0});
    return pr;
}
// part: 0 side, 1 top cap, 2 bottom cap; s = arc length along the outline.
using UVFn = std::function<vec2(int part, vec3 p, float s)>;
// Solid swept along a closed outline with a (offset, y) profile: slabs with rounded
// plan corners and filleted edges (laptop, boards, keys, mat edge, ...).
void sweepSolid(MeshBuilder& b, const Outline& ol, const std::vector<Prof>& pr, bool capBottom, bool capTop, const UVFn& uv) {
    size_t P = ol.p.size(), R = pr.size();
    uint32_t base = uint32_t(b.vertices.size());
    for (size_t r = 0; r < R; ++r)
        for (size_t i = 0; i <= P; ++i) {
            size_t k = i % P;
            float s = i == P ? ol.total : ol.s[k];
            vec3 p(ol.p[k].x + ol.n[k].x * pr[r].o, pr[r].y, ol.p[k].y + ol.n[k].y * pr[r].o);
            vec3 n = normalize(vec3(ol.n[k].x * pr[r].nr, pr[r].ny, ol.n[k].y * pr[r].nr));
            vtx(b, p, n, uv(0, p, s));
        }
    uint32_t W = uint32_t(P + 1);
    for (uint32_t r = 0; r + 1 < R; ++r)
        for (uint32_t i = 0; i < P; ++i) {
            uint32_t a = base + r * W + i;
            quadIdx(b, a, a + 1, a + 1 + W, a + W);
        }
    vec3 cc(0, 0, 0);
    for (const vec2& q : ol.p) cc = cc + vec3(q.x, 0, q.y) / float(P);
    for (int cap = 0; cap < 2; ++cap) {
        if ((cap == 0 && !capBottom) || (cap == 1 && !capTop)) continue;
        size_t r = cap ? R - 1 : 0;
        vec3 n(0, cap ? 1.0f : -1.0f, 0);
        vec3 pc(cc.x, pr[r].y, cc.z);
        uint32_t c0 = vtx(b, pc, n, uv(cap ? 1 : 2, pc, 0));
        for (size_t i = 0; i < P; ++i) {
            vec3 p(ol.p[i].x + ol.n[i].x * pr[r].o, pr[r].y, ol.p[i].y + ol.n[i].y * pr[r].o);
            vtx(b, p, n, uv(cap ? 1 : 2, p, ol.s[i]));
        }
        for (uint32_t i = 0; i < P; ++i) tri(b, c0, c0 + 1 + i, c0 + 1 + (i + 1) % uint32_t(P));
    }
}
// Rounded-rectangle slab centred on the origin (plan corner radius rc).
void slab(MeshBuilder& b, float hx, float hz, float y0, float y1, float rc, float rb, float rt, int segC, const UVFn& uv,
          bool capBottom = true) {
    sweepSolid(b, roundedPoly(rect(hx, hz), rc, segC), roundProfile(y0, y1, rb, rt, rb > 0 ? 2 : 1, rt > 0 ? 2 : 1), capBottom, true, uv);
}
// Lathe with explicit texture v per profile point (r, h, v) and u across [u0, u1].
void latheV(MeshBuilder& b, vec3 base, const std::vector<vec3>& prof, int seg, float u0, float u1, float vs = 1.0f, float v0 = 0.0f) {
    std::vector<vec2> p2;
    for (const vec3& q : prof) p2.push_back({q.x, q.y});
    size_t start = b.vertices.size();
    b.lathe(base, p2, seg, false, false);
    for (size_t i = 0; i < prof.size(); ++i)
        for (int k = 0; k <= seg; ++k) {
            auto& v = b.vertices[start + i * size_t(seg + 1) + size_t(k)];
            v.u = u0 + (u1 - u0) * float(k) / float(seg);
            v.v = v0 + prof[i].z * vs;
        }
}
std::vector<vec3> catmull(const std::vector<vec3>& c, float step) {
    std::vector<vec3> out;
    for (size_t i = 0; i + 1 < c.size(); ++i) {
        vec3 p0 = c[i ? i - 1 : i], p1 = c[i], p2 = c[i + 1], p3 = c[i + 2 < c.size() ? i + 2 : i + 1];
        int per = std::max(1, int(length(p2 - p1) / step));
        for (int k = 0; k < per; ++k) {
            float t = float(k) / float(per), t2 = t * t, t3 = t2 * t;
            out.push_back((p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f);
        }
    }
    out.push_back(c.back());
    return out;
}
std::vector<vec3> helix(vec3 A, vec3 B, float R, int turns, int per) {
    vec3 ax = normalize(B - A);
    vec3 ref = std::fabs(ax.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 e1 = normalize(cross(ax, ref)), e2 = cross(ax, e1);
    std::vector<vec3> out;
    int n = turns * per;
    for (int k = 0; k <= n; ++k) {
        float t = float(k) / float(n), a = 2 * PI * float(turns) * t;
        out.push_back(A + (B - A) * t + (e1 * std::cos(a) + e2 * std::sin(a)) * R);
    }
    return out;
}
// Segment-segment distance (for keeping the pens in the mug apart).
float segSegDist(vec3 p1, vec3 q1, vec3 p2, vec3 q2) {
    vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r), c = dot(d1, r), bb = dot(d1, d2);
    float den = a * e - bb * bb, s = den > 1e-12f ? sat((bb * f - c * e) / den) : 0.0f;
    float t = (bb * s + f) / e;
    if (t < 0) {
        t = 0;
        s = sat(-c / a);
    } else if (t > 1) {
        t = 1;
        s = sat((bb - c) / a);
    }
    return length((p1 + d1 * s) - (p2 + d2 * t));
}
mat4 rotYd(float deg) { return d3::rotateY(deg * kDegToRad); }

// Felt mat top: a grid aligned to `cell`, every cell mapped onto the tileable felt
// region; corner cells are subdivided and pulled onto the rounded corners.
void feltTop(MeshBuilder& b, float hx, float hz, float rc, float y, float cell, const Rgn& R) {
    auto lines = [&](float h) {
        std::vector<float> L{-h, -h + rc};
        int k0 = int(std::ceil((-h + rc) / cell + 1e-3f)), k1 = int(std::floor((h - rc) / cell - 1e-3f));
        for (int k = k0; k <= k1; ++k) L.push_back(float(k) * cell);
        L.push_back(h - rc);
        L.push_back(h);
        return L;
    };
    std::vector<float> xs = lines(hx), zs = lines(hz);
    for (size_t i = 0; i + 1 < xs.size(); ++i)
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            bool corner = (i == 0 || i + 2 == xs.size()) && (j == 0 || j + 2 == zs.size());
            int n = corner ? 4 : 1;
            float gx = std::floor(0.5f * (xs[i] + xs[i + 1]) / cell) * cell, gz = std::floor(0.5f * (zs[j] + zs[j + 1]) / cell) * cell;
            uint32_t base = uint32_t(b.vertices.size());
            for (int bj = 0; bj <= n; ++bj)
                for (int ai = 0; ai <= n; ++ai) {
                    float x = lerpf(xs[i], xs[i + 1], float(ai) / float(n)), z = lerpf(zs[j], zs[j + 1], float(bj) / float(n));
                    if (corner) {
                        float ccx = (x < 0 ? -1.0f : 1.0f) * (hx - rc), ccz = (z < 0 ? -1.0f : 1.0f) * (hz - rc);
                        float dx = x - ccx, dz = z - ccz, l = std::sqrt(dx * dx + dz * dz);
                        if (l > rc) {
                            x = ccx + dx / l * rc;
                            z = ccz + dz / l * rc;
                        }
                    }
                    vtx(b, {x, y, z}, {0, 1, 0}, R.at((x - gx) / cell, (z - gz) / cell));
                }
            uint32_t W = uint32_t(n + 1);
            for (uint32_t bj = 0; bj < uint32_t(n); ++bj)
                for (uint32_t ai = 0; ai < uint32_t(n); ++ai) {
                    uint32_t a = base + bj * W + ai;
                    quadIdx(b, a, a + 1, a + 1 + W, a + W);
                }
        }
}

// ---------------------------------------------------------------------------
// Pencil: rounded-hex lacquered shaft, sharpened cone whose cut scallops the paint.
// Axis +Y from the blunt end (y = 0) to the tip (y = len). paint / wood builders.
void pencil(MeshBuilder& paint, MeshBuilder& wood, float len, float coneLen) {
    const float Rh = 0.0040f;
    std::vector<vec2> hex;
    for (int i = 0; i < 6; ++i) hex.push_back({Rh * std::cos(PI / 3 * i), Rh * std::sin(PI / 3 * i)});
    Outline ol = roundedPoly(hex, 0.0007f, 2);
    size_t P = ol.p.size();
    float y0 = len - coneLen;
    uint32_t base = uint32_t(paint.vertices.size());
    std::vector<float> cut(P);
    for (size_t i = 0; i < P; ++i) {
        float rho = std::hypot(ol.p[i].x, ol.p[i].y);
        cut[i] = y0 + coneLen * (1.0f - rho / Rh);
    }
    for (int r = 0; r < 2; ++r)
        for (size_t i = 0; i <= P; ++i) {
            size_t k = i % P;
            vtx(paint, {ol.p[k].x, r ? cut[k] : 0.0f, ol.p[k].y}, {ol.n[k].x, 0, ol.n[k].y}, {0, 0});
        }
    uint32_t W = uint32_t(P + 1);
    for (uint32_t i = 0; i < P; ++i) quadIdx(paint, base + i, base + i + 1, base + W + i + 1, base + W + i);
    uint32_t c0 = vtx(paint, {0, 0, 0}, {0, -1, 0}, {0, 0});
    for (size_t i = 0; i < P; ++i) vtx(paint, {ol.p[i].x, 0, ol.p[i].y}, {0, -1, 0}, {0, 0});
    for (uint32_t i = 0; i < P; ++i) tri(paint, c0, c0 + 1 + i, c0 + 1 + (i + 1) % uint32_t(P));
    // cone
    const int NC = 7;
    float tipY = len - 0.0004f;
    base = uint32_t(wood.vertices.size());
    for (int j = 0; j <= NC; ++j)
        for (size_t i = 0; i <= P; ++i) {
            size_t k = i % P;
            float ang = std::atan2(ol.p[k].y, ol.p[k].x);
            vec3 dir(std::cos(ang), 0, std::sin(ang));
            float t = float(j) / float(NC);
            float y = cut[k] + (tipY - cut[k]) * t;
            float rr = Rh * (len - y) / coneLen;
            vec3 n = normalize(dir + vec3(0, Rh / coneLen, 0));
            float uu = float(i) / float(P);
            vtx(wood, dir * rr + vec3(0, y, 0), n, rWood.at(uu, (y - y0) / coneLen));
        }
    for (uint32_t j = 0; j < uint32_t(NC); ++j)
        for (uint32_t i = 0; i < P; ++i) {
            uint32_t a = base + j * W + i;
            quadIdx(wood, a, a + 1, a + 1 + W, a + W);
        }
    // blunt graphite tip
    uint32_t tc = vtx(wood, {0, len - 0.0001f, 0}, {0, 1, 0}, rWood.at(0.5f, 1.0f));
    for (uint32_t i = 0; i < P; ++i) tri(wood, tc, base + uint32_t(NC) * W + i, base + uint32_t(NC) * W + i + 1);
}

// Ballpoint pen, axis +Y from the writing tip (y = 0); clip on +X.
void pen(MeshBuilder& body, MeshBuilder& chrome) {
    latheV(chrome, {0, 0, 0}, {{0.0f, 0.0f, 0}, {0.00045f, 0.0002f, 0}, {0.0006f, 0.0009f, 0}, {0.0011f, 0.0030f, 0}, {0.0016f, 0.0042f, 0}, {0.0019f, 0.0050f, 0}}, 12, 0, 0);
    latheV(body, {0, 0, 0},
           {{0.0018f, 0.0048f, 0}, {0.0024f, 0.0060f, 0}, {0.0040f, 0.0150f, 0}, {0.0046f, 0.0230f, 0}, {0.0048f, 0.0300f, 0},
            {0.0047f, 0.0700f, 0}, {0.0046f, 0.1170f, 0}, {0.0040f, 0.1172f, 0}},
           20, 0, 0);
    latheV(chrome, {0, 0, 0}, {{0.0040f, 0.1168f, 0}, {0.00475f, 0.1172f, 0}, {0.00480f, 0.1205f, 0}, {0.0040f, 0.1210f, 0}}, 16, 0, 0);
    latheV(body, {0, 0, 0},
           {{0.0040f, 0.1206f, 0}, {0.0046f, 0.1210f, 0}, {0.0045f, 0.1330f, 0}, {0.0041f, 0.1360f, 0}, {0.0030f, 0.1370f, 0}, {0.0f, 0.1372f, 0}},
           20, 0, 0);
    latheV(chrome, {0, 0, 0}, {{0.0f, 0.1360f, 0}, {0.0027f, 0.1360f, 0}, {0.0028f, 0.1405f, 0}, {0.0022f, 0.1418f, 0}, {0.0f, 0.1420f, 0}}, 12, 0, 0);
    // clip: a bent strip from the cap down along the barrel
    std::vector<vec3> clip{{0.0040f, 0.1345f, 0}, {0.0060f, 0.1335f, 0}, {0.0062f, 0.1250f, 0}, {0.0058f, 0.1020f, 0}, {0.0053f, 0.0990f, 0}};
    std::vector<vec3> cp = catmull(clip, 0.003f);
    MeshBuilder t;
    t.tube(cp, 0.0011f, 6);
    t.transform(scale({0.7f, 1.0f, 1.6f}));
    chrome.append(t);
}

// Felt-tip marker with its cap on, axis +Y from the bottom: light grey barrel with a
// black end plug, black cap with a clip on +X.
void marker(MeshBuilder& barrel, MeshBuilder& cap) {
    latheV(barrel, {0, 0, 0},
           {{0.0f, 0.0015f, 0}, {0.0060f, 0.0015f, 0}, {0.0070f, 0.0030f, 0}, {0.0076f, 0.0060f, 0}, {0.0076f, 0.0860f, 0}, {0.0070f, 0.0870f, 0}},
           20, 0, 0);
    latheV(cap, {0, 0, 0}, {{0.0f, 0.0f, 0}, {0.0058f, 0.0f, 0}, {0.0064f, 0.0006f, 0}, {0.0064f, 0.0020f, 0}}, 16, 0, 0);
    latheV(cap, {0, 0, 0},
           {{0.0072f, 0.0855f, 0}, {0.0080f, 0.0858f, 0}, {0.0081f, 0.0900f, 0}, {0.0080f, 0.1280f, 0}, {0.0074f, 0.1330f, 0}, {0.0050f, 0.1345f, 0},
            {0.0f, 0.1350f, 0}},
           20, 0, 0);
    MeshBuilder t;
    t.roundedBox({0.0074f, 0.094f, -0.0022f}, {0.0098f, 0.130f, 0.0022f}, 0.0009f, 1);
    cap.append(t);
}

// Echeveria leaf in its own frame: length along +X, width along Z, top towards +Y.
void leafMesh(MeshBuilder& b, float L, float W, float T, float curl, const Rgn& R, int nu, int nv) {
    auto shape = [](float t) {
        if (t < 0.62f) return lerpf(0.34f, 1.0f, sstep(0.0f, 0.62f, t) * 0.5f + 0.5f * std::sqrt(t / 0.62f));
        float q = (t - 0.62f) / 0.38f;
        return std::pow(std::cos(q * PI * 0.5f), 0.75f);
    };
    auto th = [](float t) { return (1.0f - 0.45f * t) * std::sqrt(sat((1.0f - t) / 0.18f)); };
    for (int side = 0; side < 2; ++side) {
        size_t start = b.vertices.size();
        b.sheet(nu, nv, [&](float s, float t) {
            float sg = side ? (2.0f * s - 1.0f) : (1.0f - 2.0f * s);  // normals: cross(ds, dt) = up on the top
            float x = L * t;
            float yc = L * curl * t * t + W * 0.10f * sg * sg * sstep(0.0f, 0.6f, t);
            float z = sg * 0.5f * W * shape(t);
            float edge = std::pow(sat(1.0f - sg * sg), 0.32f);  // plump, rounded margins
            float y = side ? yc + T * 0.22f * edge * th(t) : yc - T * 0.78f * edge * th(t);
            return vec3(x, y, z);
        });
        for (int j = 0; j <= nv; ++j)
            for (int i = 0; i <= nu; ++i) {
                float s = float(i) / float(nu);
                auto& v = b.vertices[start + size_t(j) * size_t(nu + 1) + size_t(i)];
                vec2 uv = R.at(side ? s : 1.0f - s, float(j) / float(nv));
                v.u = uv.x;
                v.v = uv.y;
            }
    }
}

}  // namespace

D3_MODEL(desk_set, "Things on the work desk: task lamp, laptop, notebook, papers, pen mug, succulent", 1.30f, 0.45f, 0.65f) {
    using namespace showcase;
    // ---- textures and materials ----
    int texA = m.texture(
        "desk_set/atlas-paper",
        [](float u, float v) {
            Tex t = sampleA(u, v);
            return vec4(t.c.x, t.c.y, t.c.z, t.rough);
        },
        [](float u, float v) { return sampleA(u, v).h; }, 0.12f);
    int texB = m.texture(
        "desk_set/atlas-craft",
        [](float u, float v) {
            Tex t = sampleB(u, v);
            return vec4(t.c.x, t.c.y, t.c.z, t.rough);
        },
        [](float u, float v) { return sampleB(u, v).h; }, 0.12f);
    auto mk = [&](const char* name, vec3 albedo, float rough, float metal = 0.0f, int tex = -1, float transmission = 0.0f) {
        Material mt;
        mt.name = name;
        mt.albedo = albedo;
        mt.roughness = rough;
        mt.metallic = metal;
        if (tex >= 0) {
            mt.albedoTexture = tex;
            mt.normalTexture = tex;
            mt.uvScaleU = mt.uvScaleV = 1.0f;
        }
        mt.transmission = transmission;
        return m.material(mt);
    };
    const uint32_t mPaper = mk("desk_set/paper", vec3(0.97f, 0.95f, 0.91f), 0.85f, 0.0f, texA, 0.3f);
    const uint32_t mCloth = mk("desk_set/book-cloth", vec3(1.0f), 0.8f, 0.0f, texA);
    const uint32_t mFelt = mk("desk_set/felt", vec3(1.10f, 1.0f, 0.86f), 0.95f, 0.0f, texA);
    const uint32_t mAlu = mk("desk_set/aluminium", vec3(1.0f), 0.36f, 1.0f, texA);
    const uint32_t mGlaze = mk("desk_set/glaze", vec3(1.0f, 0.90f, 0.84f), 0.1f, 0.0f, texB);
    const uint32_t mTerra = mk("desk_set/terracotta", vec3(0.86f, 0.93f, 1.0f), 0.88f, 0.0f, texB);
    const uint32_t mLeaf = mk("desk_set/leaf", vec3(1.0f), 0.55f, 0.0f, texB, 0.12f);
    const uint32_t mWood = mk("desk_set/pencil-wood", vec3(1.0f), 0.6f, 0.0f, texB);
    const uint32_t mGravel = mk("desk_set/gravel", vec3(1.0f), 0.8f, 0.0f, texB);
    const uint32_t mKeys = mk("desk_set/black-plastic", vec3(0.026f, 0.026f, 0.028f), 0.42f);
    const uint32_t mKeysWorn = mk("desk_set/black-plastic-worn", vec3(0.030f, 0.030f, 0.032f), 0.24f);
    const uint32_t mMatte = mk("desk_set/matte-black", vec3(0.018f, 0.018f, 0.019f), 0.62f);
    const uint32_t mBezel = mk("desk_set/bezel-glass", vec3(0.004f, 0.004f, 0.005f), 0.04f);
    const uint32_t mPanel = mk("desk_set/screen-off", vec3(0.011f, 0.012f, 0.015f), 0.05f);
    const uint32_t mHinge = mk("desk_set/hinge", vec3(0.06f, 0.06f, 0.065f), 0.35f);
    const uint32_t mPad = mk("desk_set/trackpad", vec3(0.79f, 0.80f, 0.81f), 0.50f, 1.0f);
    const uint32_t mCoat = mk("desk_set/lamp-coat", vec3(0.66f, 0.62f, 0.50f), 0.48f);
    const uint32_t mSteel = mk("desk_set/steel", vec3(0.62f, 0.62f, 0.63f), 0.2f, 1.0f);
    const uint32_t mBrass = mk("desk_set/brass", vec3(0.80f, 0.62f, 0.28f), 0.3f, 1.0f);
    const uint32_t mEnamel = mk("desk_set/shade-inside", vec3(0.78f, 0.77f, 0.74f), 0.45f);
    const uint32_t mBulb = mk("desk_set/bulb", vec3(0.80f, 0.80f, 0.78f), 0.35f, 0.0f, -1, 0.5f);
    const uint32_t mCable = mk("desk_set/cable", vec3(0.66f, 0.66f, 0.64f), 0.55f);
    const uint32_t mPencilG = mk("desk_set/pencil-green", vec3(0.018f, 0.076f, 0.040f), 0.30f);
    const uint32_t mPencilN = mk("desk_set/pencil-natural", vec3(0.56f, 0.29f, 0.13f), 0.34f);
    const uint32_t mPenNavy = mk("desk_set/pen-navy", vec3(0.015f, 0.025f, 0.077f), 0.36f);
    const uint32_t mPenWhite = mk("desk_set/pen-white", vec3(0.70f, 0.70f, 0.68f), 0.30f);
    const uint32_t mRibbon = mk("desk_set/ribbon", vec3(0.43f, 0.22f, 0.021f), 0.6f);

    MeshBuilder gPaper, gCloth, gFelt, gAlu, gGlaze, gTerra, gLeaf, gWood, gGravel, gKeys, gKeysWorn, gMatte, gBezel, gPanel, gHinge,
        gPad, gCoat, gSteel, gBrass, gEnamel, gBulb, gCable, gPencilG, gPencilN, gPenNavy, gPenWhite, gRibbon;
    MeshBuilder t;  // scratch

    // ---- felt desk mat ----
    const float MAT_T = 0.003f;
    const float matCX = 0.12f, matCZ = 0.06f, matHX = 0.43f, matHZ = 0.19f, matRC = 0.008f;
    {
        Outline ol = roundedPoly(rect(matHX, matHZ), matRC, 4);
        sweepSolid(t, ol, roundProfile(0.0f, MAT_T, 0.0006f, 0.0010f, 1, 2), false, false,
                   [](int, vec3, float) { return rFelt.at(0.5f, 0.5f); });
        feltTop(t, matHX - 0.0010f, matHZ - 0.0010f, matRC - 0.0010f, MAT_T, 0.10f, rFelt);
        put(gFelt, t, d3::translate({matCX, 0, matCZ}));
    }
    auto onMat = [&](float x, float z) {
        return std::fabs(x - matCX) < matHX && std::fabs(z - matCZ) < matHZ;
    };

    // ---- laptop (open, screen off) ----
    const float LX = -0.05f, LZ = -0.005f;
    const mat4 lapXf = d3::translate({LX, MAT_T, LZ}) * rotYd(1.5f);
    const float hx = 0.152f, hz = 0.1075f, feet = 0.0012f, yd = feet + 0.0125f;
    {
        slab(t, hx, hz, feet, yd, 0.009f, 0.0058f, 0.0016f, 6, [&](int part, vec3 p, float) {
            if (part == 1) return rAlu.at((p.x + hx) / (2 * hx), (p.z + hz) / (2 * hz));
            return rAlu.at(0.5f, 0.04f);
        });
        put(gAlu, t, lapXf);
        // rubber feet
        for (int i = 0; i < 4; ++i) {
            float fx = (i & 1) ? hx - 0.025f : -hx + 0.025f, fz = (i & 2) ? hz - 0.02f : -hz + 0.02f;
            t.cylinder({fx, 0.0f, fz}, 0.0045f, feet + 0.0004f, 12);
        }
        // keyboard well and USB-C ports (left side)
        const float wellZ0 = -hz + 0.0165f, wellD = 0.1086f;
        slab(t, 0.1395f, wellD * 0.5f, yd - 0.0004f, yd + 0.00018f, 0.003f, 0.0f, 0.0f, 3, [](int, vec3, float) { return vec2{0, 0}; }, false);
        t.transform(d3::translate({0, 0, wellZ0 + wellD * 0.5f}));
        MeshBuilder ports;
        const float portY = feet + 0.0086f;
        for (int i = 0; i < 2; ++i) {
            float zc = -0.045f + 0.016f * i;
            ports.roundedBox({-hx - 0.0001f, portY - 0.0013f, zc - 0.0042f}, {-hx + 0.002f, portY + 0.0013f, zc + 0.0042f}, 0.0012f, 1);
        }
        t.append(ports);
        put(gMatte, t, lapXf);
        // keys: six rows, chiclet caps with rounded corners
        const float U = 0.272f / 14.5f, G = 0.0024f, kb0 = yd + 0.00018f, kb1 = yd + 0.0013f;
        std::vector<std::vector<float>> rows = {
            std::vector<float>(14, 14.5f / 14.0f),
            {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1.5f},
            {1.5f, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
            {1.75f, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1.75f},
            {2.25f, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2.25f},
            {1, 1, 1, 1.25f, 5, 1.25f, 1, 1, 1, 1}};
        auto key = [&](MeshBuilder& dst, float x0, float x1, float z0, float z1) {
            MeshBuilder k;
            sweepSolid(k, roundedPoly(rect(0.5f * (x1 - x0), 0.5f * (z1 - z0)), 0.0016f, 1), roundProfile(kb0, kb1, 0.0f, 0.00045f, 1, 1), false, true,
                       [](int, vec3, float) { return vec2{0, 0}; });
            k.transform(d3::translate({0.5f * (x0 + x1), 0, 0.5f * (z0 + z1)}));
            dst.append(k);
        };
        MeshBuilder keys, worn;
        float z = wellZ0 + 0.0028f;
        for (size_t r = 0; r < rows.size(); ++r) {
            float depth = r == 0 ? 0.0095f : 0.0160f;
            float x = -0.136f;
            for (size_t k = 0; k < rows[r].size(); ++k) {
                float w = rows[r][k] * U;
                bool isWorn = (r == 5 && k == 4) || (r == 3 && k >= 1 && k <= 4) || (r == 2 && k == 3) || (r == 4 && k == 0);
                if (r == 5 && k >= 7 && k <= 9) {  // arrow cluster: left, up/down, right
                    if (k == 8) {
                        key(keys, x + G * 0.5f, x + w - G * 0.5f, z, z + depth * 0.5f - G * 0.25f);
                        key(keys, x + G * 0.5f, x + w - G * 0.5f, z + depth * 0.5f + G * 0.25f, z + depth);
                    } else {
                        key(keys, x + G * 0.5f, x + w - G * 0.5f, z + depth * 0.5f + G * 0.25f, z + depth);
                    }
                } else {
                    key(isWorn ? worn : keys, x + G * 0.5f, x + w - G * 0.5f, z, z + depth);
                }
                x += w;
            }
            z += depth + 0.0027f;
        }
        put(gKeys, keys, lapXf);
        put(gKeysWorn, worn, lapXf);
        // trackpad
        slab(t, 0.0575f, 0.033f, yd - 0.0003f, yd + 0.00012f, 0.0045f, 0.0f, 0.0001f, 3, [](int, vec3, float) { return vec2{0, 0}; }, false);
        put(gPad, t, lapXf * d3::translate({0, 0, 0.063f}));
        // hinge barrel
        t.cylinder({0, -0.125f, 0}, 0.0034f, 0.25f, 16);
        put(gHinge, t, lapXf * d3::translate({0, yd + 0.0010f, -hz - 0.0006f}) * rotZ(-90.0f));
        // lid, opened 110 degrees; lid frame: hinge axis = x axis, screen side = -Y
        const mat4 lidXf = lapXf * d3::translate({0, yd + 0.0012f, -hz - 0.0008f}) * rotX(-110.0f);
        const float lidL = 0.212f, lidT = 0.0055f, lidC = lidL * 0.5f - 0.003f;
        slab(t, hx, lidL * 0.5f, 0.0f, lidT, 0.009f, 0.0010f, 0.0025f, 6, [&](int part, vec3 p, float) {
            if (part == 1) return rAlu.at((p.x + hx) / (2 * hx), 0.5f - p.z / lidL);
            return rAlu.at(0.5f, 0.04f);
        });
        put(gAlu, t, lidXf * d3::translate({0, 0, lidC}));
        {
            Outline ol = roundedPoly(rect(hx - 0.0015f, lidL * 0.5f - 0.0015f), 0.0075f, 5);
            sweepSolid(t, ol, roundProfile(-0.0003f, 0.0001f, 0.00015f, 0.0f, 1, 1), true, false, [](int, vec3, float) { return vec2{0, 0}; });
            put(gBezel, t, lidXf * d3::translate({0, 0, lidC}));
        }
        t.quad({-0.138f, -0.00034f, 0.020f}, {0.276f, 0, 0}, {0, 0, 0.1725f});
        t.cylinder({0, -0.00046f, 0.2008f}, 0.0012f, 0.00014f, 12);
        put(gPanel, t, lidXf);
    }
    // charging cable plugged into the left port
    {
        const float portY = feet + 0.0086f, zc = -0.045f;
        t.roundedBox({-hx - 0.0016f, portY - 0.0011f, zc - 0.0039f}, {-hx + 0.0006f, portY + 0.0011f, zc + 0.0039f}, 0.0010f, 2);
        put(gSteel, t, lapXf);
        // plug overmould and strain relief (lathe axis +Y turned to -X)
        t.roundedBox({-hx - 0.0175f, portY - 0.0029f, zc - 0.0055f}, {-hx - 0.0014f, portY + 0.0029f, zc + 0.0055f}, 0.0024f, 3);
        put(gCable, t, lapXf);
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0027f, 0.0f}, {0.0025f, 0.004f}, {0.0019f, 0.0085f}, {0.0016f, 0.0100f}}, 14, false, false);
        put(gCable, t, lapXf * d3::translate({-hx - 0.0172f, portY, zc}) * rotZ(90.0f));
        const float cr = 0.0016f;
        vec3 s0 = transformPoint(lapXf, {-hx - 0.0265f, portY, zc});
        vec3 s1 = transformPoint(lapXf, {-hx - 0.040f, portY - 0.003f, zc - 0.002f});
        std::vector<vec3> ctrl = {s0, s1};
        const float pts[][2] = {{-0.248f, -0.075f}, {-0.268f, -0.100f}, {-0.284f, -0.128f}, {-0.296f, -0.160f}, {-0.302f, -0.205f},
                                {-0.306f, -0.255f}, {-0.309f, -0.300f}, {-0.311f, -0.318f}};
        for (const auto& q : pts) ctrl.push_back({q[0], (onMat(q[0], q[1]) ? MAT_T : 0.0f) + cr, q[1]});
        ctrl.push_back({-0.3115f, cr * 1.2f, -0.3262f});
        ctrl.push_back({-0.312f, -0.007f, -0.3312f});
        ctrl.push_back({-0.312f, -0.040f, -0.3315f});
        ctrl.push_back({-0.312f, -0.110f, -0.3315f});
        t.tube(catmull(ctrl, 0.012f), cr, 6);
        put(gCable, t, mat4::identity());
    }

    // ---- notebook: A5 hardcover, open, pen and ribbon ----
    {
        const mat4 nbXf = d3::translate({0.36f, MAT_T, 0.10f}) * rotYd(-10.0f);
        const float BT = 0.0024f;
        for (int side = -1; side <= 1; side += 2) {
            float cx = side * 0.0795f;
            slab(t, 0.0765f, 0.1075f, 0.0f, BT, 0.003f, 0.0008f, 0.0009f, 3, [&](int part, vec3 p, float s) {
                if (part == 1) return rCloth.at((p.x + 0.0765f) / 0.153f, (p.z + 0.1075f) / 0.215f);
                if (part == 0) return rCloth.at(0.01f, s / 0.75f);
                return rCloth.at(0.5f, 0.5f);
            });
            put(gCloth, t, nbXf * d3::translate({cx, 0, 0}));
        }
        size_t st = t.vertices.size();
        t.roundedBox({-0.007f, 0.0f, -0.1075f}, {0.007f, 0.0017f, 0.1075f}, 0.0007f, 2);
        uvConst(t, st, rCloth.at(0.5f, 0.02f));
        put(gCloth, t, nbXf);

        auto yTop = [&](float d, float T) {
            return BT + T * (1.0f - std::exp(-d / 0.011f)) * (1.0f - 0.25f * sstep(0.136f, 0.1485f, d)) + 0.0011f * std::sin(PI * d / 0.1485f);
        };
        const float Tl = 0.0052f, Tr = 0.0060f, zH = 0.1045f, dMax = 0.1485f;
        // pages are never flat: a soft wave along the spine axis, the fore edge
        // springing up at one corner (right page head, left page tail)
        auto yPg = [&](float d, float T, float zz, int side) {
            float w = 0.00045f * std::sin(zz * 31.0f + side * 1.3f) * sstep(0.02f, 0.12f, d);
            float cz = side > 0 ? sstep(0.02f, zH, -zz) : sstep(0.04f, zH, zz);
            float corner = (side > 0 ? 0.0062f : 0.0026f) * std::pow(sstep(0.07f, dMax, d), 2.0f) * cz * cz;
            return yTop(d, T) + w + corner;
        };
        for (int side = -1; side <= 1; side += 2) {
            float T = side < 0 ? Tl : Tr;
            const int NU = 22, NV = 14;
            std::vector<float> ds;
            for (int i = 0; i <= NU; ++i) ds.push_back(0.0015f + (dMax - 0.0015f) * std::pow(float(i) / NU, 1.6f));
            uint32_t base = uint32_t(t.vertices.size());
            for (int j = 0; j <= NV; ++j)
                for (int i = 0; i <= NU; ++i) {
                    float d = ds[size_t(i)], zz = -zH + 2 * zH * float(j) / NV;
                    float dy = (yPg(d + 0.0005f, T, zz, side) - yPg(d - 0.0005f, T, zz, side)) / 0.001f;
                    float dz = (yPg(d, T, zz + 0.0005f, side) - yPg(d, T, zz - 0.0005f, side)) / 0.001f;
                    vec3 n = normalize(vec3(-side * dy, 1.0f, -dz));
                    vtx(t, {side * d, yPg(d, T, zz, side), zz}, n, rBook.at(0.5f + side * d / 0.296f, (zz + 0.105f) / 0.21f));
                }
            uint32_t W = NU + 1;
            for (uint32_t j = 0; j < uint32_t(NV); ++j)
                for (uint32_t i = 0; i < uint32_t(NU); ++i) {
                    uint32_t a = base + j * W + i;
                    quadIdx(t, a, a + 1, a + 1 + W, a + W);
                }
            // fore edge
            base = uint32_t(t.vertices.size());
            for (int j = 0; j <= NV; ++j) {
                float zz = -zH + 2 * zH * float(j) / NV;
                float yt = yPg(dMax, T, zz, side);
                // fore edge fans out slightly towards the top pages
                vtx(t, {side * (dMax - 0.0012f), BT, zz}, {float(side), 0, 0}, rEdge.at((zz + zH) / (2 * zH), 0.0f));
                vtx(t, {side * dMax, yt, zz}, {float(side), 0, 0}, rEdge.at((zz + zH) / (2 * zH), 1.0f));
            }
            for (uint32_t j = 0; j < uint32_t(NV); ++j) quadIdx(t, base + 2 * j, base + 2 * j + 1, base + 2 * j + 3, base + 2 * j + 2);
            // head and tail
            for (int e = -1; e <= 1; e += 2) {
                base = uint32_t(t.vertices.size());
                for (int i = 0; i <= NU; ++i) {
                    float d = ds[size_t(i)];
                    vtx(t, {side * d, BT, e * zH}, {0, 0, float(e)}, rEdge.at(d / dMax, 0.0f));
                    float yy = yPg(d, T, e * zH, side);
                    vtx(t, {side * d, yy, e * zH}, {0, 0, float(e)}, rEdge.at(d / dMax, std::fmin(1.0f, (yy - BT) / T)));
                }
                for (uint32_t i = 0; i < uint32_t(NU); ++i) quadIdx(t, base + 2 * i, base + 2 * i + 1, base + 2 * i + 3, base + 2 * i + 2);
            }
        }
        put(gPaper, t, nbXf);

        // pen lying across the right page, clip turned up and to the side
        {
            const float px = 0.079f, pz = 0.004f, ang = -50.0f, half = 0.071f;
            float yMax = 0;
            for (int k = 0; k <= 20; ++k) {
                float s = -half + 2 * half * float(k) / 20.0f;
                float d = px + s * std::cos(ang * kDegToRad);
                yMax = std::fmax(yMax, yPg(d, Tr, pz + s * std::sin(ang * kDegToRad), 1));
            }
            MeshBuilder body, chrome;
            pen(body, chrome);
            mat4 xf = nbXf * d3::translate({px, yMax + 0.0048f, pz}) * rotYd(-ang) * rotZ(-90.0f) * d3::translate({0, -half, 0}) * rotYd(-60.0f);
            put(gPenNavy, body, xf);
            put(gSteel, chrome, xf);
        }
        // ribbon bookmark leaving the gutter at the tail and lying on the mat
        {
            std::vector<vec3> path = catmull({{0.0012f, BT + 0.0020f, 0.092f}, {0.0018f, BT + 0.0016f, zH + 0.0015f}, {0.0040f, 0.0020f, 0.1115f},
                                              {0.0080f, 0.0003f, 0.1230f}, {0.0140f, 0.0003f, 0.1420f}, {0.0170f, 0.0003f, 0.1560f}},
                                             0.004f);
            int nv = int(path.size()) - 1;
            t.sheet(2, nv, [&](float s, float tt) {
                int i = std::min(nv, int(std::round(tt * nv)));
                vec3 p = path[size_t(i)];
                vec3 tg = normalize(path[size_t(std::min(nv, i + 1))] - path[size_t(std::max(0, i - 1))]);
                vec3 side = normalize(cross(vec3(0, 1, 0), tg));
                float notch = (i == nv) ? 0.003f * (1.0f - std::fabs(2 * s - 1)) : 0.0f;
                return p + side * ((s - 0.5f) * 0.0065f) - tg * notch;
            });
            put(gRibbon, t, nbXf);
        }
    }

    // ---- sticky note ----
    {
        size_t st = t.vertices.size();
        t.sheet(8, 10, [](float s, float tt) {
            float lift = 0.0035f * std::pow(sstep(0.35f, 1.0f, tt), 2.0f) + 0.0006f * std::pow(std::fabs(2 * s - 1), 3.0f) * tt;
            return vec3((s - 0.5f) * 0.076f, 0.0002f + lift, (tt - 0.5f) * 0.076f);
        });
        for (int j = 0; j <= 10; ++j)
            for (int i = 0; i <= 8; ++i) {
                auto& v = t.vertices[st + size_t(j) * 9 + size_t(i)];
                vec2 uv = rNote.at(float(i) / 8, float(j) / 10);
                v.u = uv.x;
                v.v = uv.y;
            }
        put(gPaper, t, d3::translate({0.118f, MAT_T, 0.205f}) * rotYd(-12.0f));
    }

    // ---- three loose A4 printouts, slightly overlapping ----
    {
        struct Sh {
            float cx, cz, yaw;
            bool flip;
        };
        const Sh sh[3] = {{-0.468f, 0.112f, 6.0f, true}, {-0.492f, 0.094f, -7.0f, false}, {-0.466f, 0.104f, -14.0f, false}};
        auto H = [](float x, float z) { return 0.00025f + 0.0014f * fbm2(x * 6.0f + 3.0f, z * 6.0f + 5.0f, 905u, 3); };
        for (int k = 0; k < 3; ++k) {
            const Sh& s = sh[k];
            float c = std::cos(s.yaw * kDegToRad), sn = std::sin(s.yaw * kDegToRad);
            size_t st = t.vertices.size();
            const int NU = 12, NV = 16;
            t.sheet(NU, NV, [&](float u, float v) {
                float lx = (u - 0.5f) * 0.21f, lz = (v - 0.5f) * 0.297f;
                float X = s.cx + lx * c + lz * sn, Z = s.cz - lx * sn + lz * c;
                float y = H(X, Z) + 0.00035f * float(k);
                if (k == 2) {
                    float cu = std::fmax(0.0f, (u + v - 1.32f) / 0.68f);
                    y += 0.009f * std::pow(cu, 2.4f) + 0.0012f * sstep(0.88f, 1.0f, v);
                }
                if (k == 0) y += 0.0022f * std::pow(sstep(0.75f, 1.0f, u) * sstep(0.0f, 0.25f, 1.0f - v), 1.4f);  // corner lifted off the desk
                if (k == 1) y += 0.0015f * std::pow(sstep(0.80f, 1.0f, 1.0f - u) * sstep(0.7f, 1.0f, v), 1.5f);
                return vec3(X, y, Z);
            });
            for (int j = 0; j <= NV; ++j)
                for (int i = 0; i <= NU; ++i) {
                    auto& vv = t.vertices[st + size_t(j) * (NU + 1) + size_t(i)];
                    float su = float(i) / NU, sv = float(j) / NV;
                    vec2 uv = s.flip ? rA4.at(1 - su, 1 - sv) : rA4.at(su, sv);
                    vv.u = uv.x;
                    vv.v = uv.y;
                }
        }
        put(gPaper, t, mat4::identity());
    }

    // ---- mug with pencils, a pen and a marker ----
    {
        const mat4 mugXf = d3::translate({0.30f, 0, -0.212f}) * rotYd(-35.0f);
        const std::vector<vec3> prof = {
            {0.0000f, 0.0040f, 0.000f}, {0.0300f, 0.0040f, 0.020f}, {0.0335f, 0.0022f, 0.030f}, {0.0350f, 0.0000f, 0.040f},
            {0.0372f, 0.0002f, 0.050f}, {0.0392f, 0.0018f, 0.060f}, {0.0402f, 0.0050f, 0.075f}, {0.0418f, 0.0200f, 0.140f},
            {0.0430f, 0.0450f, 0.250f}, {0.0436f, 0.0750f, 0.380f}, {0.0436f, 0.0900f, 0.450f}, {0.0431f, 0.0942f, 0.470f},
            {0.0420f, 0.0956f, 0.487f}, {0.0404f, 0.0950f, 0.503f}, {0.0391f, 0.0930f, 0.518f}, {0.0387f, 0.0700f, 0.600f},
            {0.0381f, 0.0350f, 0.730f}, {0.0362f, 0.0145f, 0.820f}, {0.0322f, 0.0090f, 0.870f}, {0.0200f, 0.0079f, 0.930f},
            {0.0000f, 0.0076f, 1.000f}};
        latheV(t, {0, 0, 0}, prof, 40, rGlaze.u0, rGlaze.u0 + rGlaze.su, rGlaze.sv, rGlaze.v0);
        // handle (oval section), roots slightly inside the wall
        {
            MeshBuilder hnd;
            std::vector<vec3> hp = catmull({{0.0395f, 0.0800f, 0}, {0.0480f, 0.0790f, 0}, {0.0610f, 0.0740f, 0}, {0.0670f, 0.0580f, 0},
                                            {0.0645f, 0.0390f, 0}, {0.0540f, 0.0270f, 0}, {0.0410f, 0.0230f, 0}},
                                           0.003f);
            hnd.tube(hp, 0.0050f, 10);
            hnd.transform(scale({1.0f, 1.0f, 0.70f}));
            for (auto& v : hnd.vertices) {
                vec2 uv = rGlaze.at(0.1f + v.v * 2.5f, 0.15f + v.u * 8.0f);
                v.u = uv.x;
                v.v = uv.y;
            }
            t.append(hnd);
        }
        put(gGlaze, t, mugXf);

        // items standing in the mug, leaning on the rim
        struct Item {
            int kind;  // 0 green pencil, 1 natural pencil, 2 white pen, 3 marker
            float len, r, phi, delta, roll;
        };
        Item items[4] = {{0, 0.168f, 0.0041f, 200.0f, 18.0f, 10.0f},
                         {1, 0.128f, 0.0041f, 300.0f, -22.0f, 40.0f},
                         {2, 0.142f, 0.0049f, 70.0f, 10.0f, 150.0f},
                         {3, 0.135f, 0.0082f, 130.0f, -14.0f, 250.0f}};
        const float rimY = 0.0950f, rIn = 0.0389f;
        vec3 A[4], B[4];
        float tau[4], psi[4];
        for (int i = 0; i < 4; ++i) {
            for (int attempt = 0; attempt < 40; ++attempt) {
                Item& it = items[i];
                float ph = it.phi * kDegToRad, rb = 0.0175f;
                vec3 Bp(rb * std::cos(ph), 0.0105f, rb * std::sin(ph));
                float ps = ph + PI + it.delta * kDegToRad;
                vec3 dir(std::cos(ps), 0, std::sin(ps));
                float Rr = rIn - it.r - 0.0006f;
                float bd = Bp.x * dir.x + Bp.z * dir.z, b2 = Bp.x * Bp.x + Bp.z * Bp.z;
                float k = -bd + std::sqrt(std::fmax(0.0f, bd * bd - b2 + Rr * Rr));
                float ta = std::atan(k / (rimY - Bp.y));
                vec3 ax(std::sin(ta) * dir.x, std::cos(ta), std::sin(ta) * dir.z);
                bool ok = true;
                for (int j = 0; j < i; ++j)
                    if (segSegDist(Bp, Bp + ax * it.len, A[j], B[j]) < it.r + items[j].r + 0.0006f) ok = false;
                A[i] = Bp;
                B[i] = Bp + ax * it.len;
                tau[i] = ta;
                psi[i] = ps;
                if (ok) break;
                it.delta += 9.0f;
                it.phi += 7.0f;
            }
        }
        for (int i = 0; i < 4; ++i) {
            mat4 xf = mugXf * d3::translate(A[i]) * d3::rotateY(-psi[i]) * rotZ(-tau[i] / kDegToRad) * rotYd(items[i].roll);
            MeshBuilder body, extra;
            switch (items[i].kind) {
                case 0:
                    pencil(body, extra, items[i].len, 0.019f);
                    put(gPencilG, body, xf);
                    put(gWood, extra, xf);
                    break;
                case 1:
                    pencil(body, extra, items[i].len, 0.017f);
                    put(gPencilN, body, xf);
                    put(gWood, extra, xf);
                    break;
                case 2:
                    pen(body, extra);
                    put(gPenWhite, body, xf);
                    put(gSteel, extra, xf);
                    break;
                default:
                    marker(body, extra);
                    put(gPenWhite, body, xf);
                    put(gKeys, extra, xf);
                    break;
            }
        }
    }

    // ---- echeveria in a terracotta pot with saucer ----
    {
        const mat4 plXf = d3::translate({0.522f, 0, -0.192f}) * rotYd(30.0f);
        latheV(t, {0, 0, 0},
               {{0.0f, 0.0f, 0.00f}, {0.0420f, 0.0f, 0.10f}, {0.0450f, 0.0020f, 0.13f}, {0.0530f, 0.0140f, 0.30f}, {0.0545f, 0.0158f, 0.34f},
                {0.0530f, 0.0162f, 0.37f}, {0.0508f, 0.0145f, 0.40f}, {0.0440f, 0.0048f, 0.55f}, {0.0410f, 0.0040f, 0.60f}, {0.0f, 0.0040f, 0.70f}},
               40, rTerra.u0, rTerra.u0 + rTerra.su, rTerra.sv, rTerra.v0);
        const float py = 0.0040f;
        latheV(t, {0, py, 0},
               {{0.0f, 0.0f, 0.00f}, {0.0300f, 0.0f, 0.10f}, {0.0340f, 0.0025f, 0.13f}, {0.0352f, 0.0100f, 0.18f}, {0.0430f, 0.0700f, 0.55f},
                {0.0436f, 0.0712f, 0.56f}, {0.0478f, 0.0720f, 0.59f}, {0.0490f, 0.0742f, 0.61f}, {0.0490f, 0.0900f, 0.73f}, {0.0482f, 0.0918f, 0.75f},
                {0.0460f, 0.0926f, 0.77f}, {0.0430f, 0.0919f, 0.79f}, {0.0420f, 0.0895f, 0.81f}, {0.0416f, 0.0845f, 0.86f}},
               36, rTerra.u0, rTerra.u0 + rTerra.su, rTerra.sv, rTerra.v0);
        put(gTerra, t, plXf);
        // gravel top dressing
        const float soil = py + 0.0845f;
        {
            size_t st = t.vertices.size();
            t.lathe({0, soil, 0}, {{0.0418f, 0.0f}, {0.020f, 0.0012f}, {0.0f, 0.0016f}}, 40, false, false);
            for (size_t i = st; i < t.vertices.size(); ++i) {
                auto& v = t.vertices[i];
                vec2 uv = rGravel.at(v.px / 0.0840f + 0.5f, v.pz / 0.0840f + 0.5f);
                v.u = uv.x;
                v.v = uv.y;
            }
            put(gGravel, t, plXf);
        }
        // rosette: leaves on a golden-angle spiral, outer ones flatter and bigger
        MeshBuilder leaves, dry;
        const int N = 32;
        latheV(leaves, {0, soil, 0}, {{0.0068f, 0.0f, 0.1f}, {0.0062f, 0.006f, 0.1f}, {0.0f, 0.008f, 0.1f}}, 10, rLeaf.u0 + 0.5f * rLeaf.su,
               rLeaf.u0 + 0.5f * rLeaf.su, 0.0f, rLeaf.v0);
        for (int k = 0; k < N + 2; ++k) {
            bool isDry = k < 2;
            float f = isDry ? 0.0f : float(k - 2) / float(N - 1);
            float g = std::pow(f, 1.35f);
            float L = isDry ? 0.034f : lerpf(0.058f, 0.016f, g) * (0.93f + 0.14f * h01(k, 6, 990u));
            float W = isDry ? 0.018f : lerpf(0.030f, 0.011f, g);
            float T = isDry ? 0.0018f : lerpf(0.0080f, 0.0048f, f);
            float pitch = isDry ? 1.0f : lerpf(12.0f, 76.0f, std::pow(f, 1.1f)) + 4.0f * (h01(k, 5, 990u) - 0.5f);
            float curl = isDry ? 0.02f : lerpf(0.20f, 0.08f, f);
            float az = isDry ? 75.0f + 150.0f * float(k) : float(k) * 137.508f + 11.0f;
            float r0 = isDry ? 0.0050f : lerpf(0.0060f, 0.0008f, f);
            float y0 = soil + (isDry ? 0.0026f : 0.0030f + 0.016f * std::pow(f, 0.8f));
            MeshBuilder lf;
            leafMesh(lf, L, W, T, curl, isDry ? rLeafDry : rLeaf, 5, 6);
            float azr = az * kDegToRad;
            lf.transform(d3::translate({r0 * std::cos(azr), y0, -r0 * std::sin(azr)}) * d3::rotateY(azr) * rotZ(pitch));
            (isDry ? dry : leaves).append(lf);
        }
        leaves.append(dry);
        put(gLeaf, leaves, plXf);
    }

    // ---- task lamp: weighted base, two spring-balanced arms, round shade ----
    {
        const mat4 lampXf = d3::translate({-0.530f, 0, -0.200f}) * rotYd(25.0f);
        // base and turret
        t.lathe({0, 0, 0},
                {{0.0f, 0.0f}, {0.0700f, 0.0f}, {0.0745f, 0.0008f}, {0.0768f, 0.0030f}, {0.0772f, 0.0080f}, {0.0760f, 0.0125f}, {0.0730f, 0.0150f},
                 {0.0650f, 0.0165f}, {0.0400f, 0.0185f}, {0.0260f, 0.0205f}, {0.0220f, 0.0215f}, {0.0f, 0.0215f}},
                40, false, false);
        t.lathe({0, 0, 0}, {{0.0f, 0.0214f}, {0.0170f, 0.0214f}, {0.0175f, 0.0230f}, {0.0175f, 0.0400f}, {0.0165f, 0.0420f}, {0.0f, 0.0422f}}, 24, false, false);
        // yoke cheeks and spring anchor tabs
        for (int sd = -1; sd <= 1; sd += 2) {
            float x0 = sd < 0 ? -0.0165f : 0.0125f, x1 = sd < 0 ? -0.0125f : 0.0165f;
            t.roundedBox({x0, 0.036f, -0.011f}, {x1, 0.078f, 0.011f}, 0.0015f, 1);
            float a0 = sd < 0 ? -0.0245f : 0.0125f, a1 = sd < 0 ? -0.0125f : 0.0245f;
            t.roundedBox({a0, 0.036f, -0.034f}, {a1, 0.046f, -0.008f}, 0.0015f, 1);
        }
        const float a1 = 78.0f * kDegToRad, b1 = -15.0f * kDegToRad, L1 = 0.340f, L2 = 0.300f;
        const vec3 P0(0, 0.066f, 0);
        const vec3 d1(0, std::sin(a1), std::cos(a1)), n1(0, std::cos(a1), -std::sin(a1));
        const vec3 P1 = P0 + d1 * L1;
        const vec3 d2(0, std::sin(b1), std::cos(b1)), n2(0, std::cos(b1), -std::sin(b1));
        const vec3 P2 = P1 + d2 * L2;
        // knuckles (along x)
        auto xcyl = [&](MeshBuilder& dst, vec3 c, float r, float hw, int seg) {
            MeshBuilder k;
            k.lathe({0, 0, 0}, {{0.0f, -hw}, {r - 0.0008f, -hw}, {r, -hw + 0.0008f}, {r, hw - 0.0008f}, {r - 0.0008f, hw}, {0.0f, hw}}, seg, false, false);
            k.transform(d3::translate(c) * rotZ(-90.0f));
            dst.append(k);
        };
        xcyl(t, P1, 0.0078f, 0.0150f, 20);
        xcyl(t, P2, 0.0068f, 0.0120f, 20);
        // shade (outer), tilted 30 degrees forward
        const vec3 axis(0, std::cos(30.0f * kDegToRad), -std::sin(30.0f * kDegToRad));
        const vec3 nTop = P2 + vec3(0, -0.014f, 0.012f);
        const float shH = 0.1385f;
        const mat4 shXf = d3::translate(nTop - axis * shH) * rotX(-30.0f);
        std::vector<vec2> outer = {{0.0741f, -0.0004f}, {0.0746f, 0.0020f}, {0.0738f, 0.0080f}, {0.0725f, 0.0150f}, {0.0690f, 0.0320f}, {0.0630f, 0.0520f},
                                   {0.0545f, 0.0700f},  {0.0440f, 0.0870f}, {0.0320f, 0.1010f}, {0.0220f, 0.1120f}, {0.0178f, 0.1190f}, {0.0172f, 0.1240f},
                                   {0.0172f, 0.1330f},  {0.0155f, 0.1375f}, {0.0f, 0.1385f}};
        {
            MeshBuilder sh;
            sh.lathe({0, 0, 0}, outer, 36, false, false);
            put(t, sh, shXf);
        }
        put(gCoat, t, lampXf);
        // shade inside (white enamel) incl. the rolled lip
        {
            std::vector<vec2> inner;
            for (int i = int(outer.size()) - 1; i >= 1; --i) {
                vec2 a = outer[size_t(i)], pa = outer[size_t(std::max(0, i - 1))], na = outer[size_t(std::min(int(outer.size()) - 1, i + 1))];
                float dr = na.x - pa.x, dh = na.y - pa.y, l = std::sqrt(dr * dr + dh * dh);
                vec2 nrm{dh / l, -dr / l};  // outward
                inner.push_back({std::fmax(0.0f, a.x - nrm.x * 0.0009f), a.y - nrm.y * 0.0009f});
            }
            inner.front().x = 0.0f;
            inner.push_back({0.0731f, -0.0002f});
            inner.push_back({0.0736f, -0.0009f});
            inner.push_back({0.0741f, -0.0004f});
            t.lathe({0, 0, 0}, inner, 36, false, false);
            put(gEnamel, t, lampXf * shXf);
        }
        // bulb, socket
        t.sphere({0, 0.058f, 0}, 0.029f, 18, 10);
        t.lathe({0, 0, 0}, {{0.0f, 0.070f}, {0.0150f, 0.080f}, {0.0130f, 0.090f}, {0.0f, 0.092f}}, 14, false, false);
        put(gBulb, t, lampXf * shXf);
        t.lathe({0, 0, 0}, {{0.0f, 0.084f}, {0.0158f, 0.084f}, {0.0162f, 0.088f}, {0.0162f, 0.128f}, {0.0f, 0.128f}}, 24, false, false);
        put(gMatte, t, lampXf * shXf);
        // black cable clips on both arms
        auto frameAt = [](vec3 o, vec3 x, vec3 y, vec3 z) {
            mat4 f = mat4::identity();
            f.c[0] = vec4(x, 0);
            f.c[1] = vec4(y, 0);
            f.c[2] = vec4(z, 0);
            f.c[3] = vec4(o, 1);
            return f;
        };
        for (float s : {0.09f, 0.21f}) {
            MeshBuilder cl;
            cl.roundedBox({-0.0098f, -0.0078f, -0.0028f}, {0.0098f, 0.0036f, 0.0028f}, 0.0012f, 1);
            put(gMatte, cl, lampXf * frameAt(P2 - d2 * s, vec3(1, 0, 0), n2, d2));
            cl.roundedBox({-0.0130f, -0.0040f, -0.0028f}, {0.0130f, 0.0090f, 0.0028f}, 0.0012f, 1);
            put(gMatte, cl, lampXf * frameAt(P1 - d1 * s, vec3(1, 0, 0), n1, d1));
        }
        // steel: arm rods, pivots, springs, bracket
        for (int sd = -1; sd <= 1; sd += 2) {
            vec3 ox(sd * 0.0085f, 0, 0), ix(sd * 0.0052f, 0, 0);
            t.tube({P0 + ox - d1 * 0.012f, P1 + ox + d1 * 0.004f}, 0.0032f, 10);
            t.tube({P1 + ix - d2 * 0.046f, P2 + ix + d2 * 0.004f}, 0.0030f, 10);
        }
        xcyl(t, P0, 0.0045f, 0.0205f, 16);
        xcyl(t, P1, 0.0040f, 0.0175f, 16);
        xcyl(t, P2, 0.0036f, 0.0140f, 16);
        const vec3 pinL = P0 + d1 * 0.160f;
        xcyl(t, pinL, 0.0016f, 0.0235f, 10);
        for (int sd = -1; sd <= 1; sd += 2) {
            vec3 s0(sd * 0.0215f, 0.041f, -0.028f), s1 = pinL + vec3(sd * 0.0215f, 0, 0);
            vec3 dd = normalize(s1 - s0);
            vec3 c0 = s0 + dd * 0.012f, c1 = s1 - dd * 0.012f;
            t.tube(helix(c0, c1, 0.0033f, 24, 4), 0.00055f, 3, false);
            t.tube({s0, c0}, 0.0006f, 5);
            t.tube({c1, s1}, 0.0006f, 5);
        }
        {
            vec3 tail = P1 - d2 * 0.040f, mid = P1 + d2 * 0.110f;
            vec3 u0 = tail + n2 * 0.0135f, u1 = mid + n2 * 0.0135f;
            t.tube({tail, u0}, 0.0011f, 6);
            t.tube({mid, u1}, 0.0011f, 6);
            xcyl(t, mid, 0.0013f, 0.0060f, 8);
            vec3 dd = normalize(u1 - u0);
            t.tube(helix(u0 + dd * 0.010f, u1 - dd * 0.010f, 0.0030f, 22, 4), 0.0005f, 3, false);
            t.tube({u0, u0 + dd * 0.010f}, 0.0006f, 5);
            t.tube({u1 - dd * 0.010f, u1}, 0.0006f, 5);
        }
        t.tube({P2, nTop + axis * 0.0015f}, 0.0030f, 10);
        put(gSteel, t, lampXf);
        // brass tension knobs (+x side)
        auto knob = [&](vec3 c, float r) {
            MeshBuilder k;
            k.lathe({0, 0, 0},
                    {{0.0f, 0.0f}, {r * 0.95f, 0.0f}, {r, 0.0012f}, {r, 0.0068f}, {r * 0.88f, 0.0092f}, {r * 0.55f, 0.0106f}, {0.0f, 0.0109f}}, 20,
                    false, false);
            k.transform(d3::translate(c) * rotZ(-90.0f));
            t.append(k);
        };
        knob(P0 + vec3(0.0205f, 0, 0), 0.0105f);
        knob(P1 + vec3(0.0175f, 0, 0), 0.0090f);
        knob(P2 + vec3(0.0140f, 0, 0), 0.0080f);
        put(gBrass, t, lampXf);
        // brass collar where the shade narrows into its neck
        t.lathe({0, 0, 0}, {{0.0176f, 0.1170f}, {0.0188f, 0.1176f}, {0.0190f, 0.1200f}, {0.0188f, 0.1232f}, {0.0174f, 0.1238f}}, 24, false, false);
        put(gBrass, t, lampXf * shXf);
        // cable: from the shade, under the upper arm, round the elbow, behind the lower
        // arm, over the base and off the back edge of the desk
        const float cr = 0.0021f;
        std::vector<vec3> c = {nTop + axis * 0.004f + vec3(0, 0.003f, -0.006f), P2 - d2 * 0.012f - n2 * 0.010f};
        for (float s : {0.05f, 0.12f, 0.19f, 0.25f}) c.push_back(P2 - d2 * s - n2 * 0.0050f);
        c.push_back(P1 + d2 * 0.014f - n2 * 0.011f);
        c.push_back(P1 + vec3(0, -0.0125f, 0.003f));
        c.push_back(P1 - d1 * 0.016f + n1 * 0.011f);
        for (float s : {0.05f, 0.12f, 0.19f, 0.26f}) c.push_back(P1 - d1 * s + n1 * 0.0058f);
        c.push_back(P0 + d1 * 0.035f + n1 * 0.010f);
        c.push_back(P0 + n1 * 0.0125f);
        c.push_back(vec3(0, 0.050f, -0.021f));
        c.push_back(vec3(0, 0.0300f, -0.0255f));
        c.push_back(vec3(0, 0.0245f, -0.033f));
        c.push_back(vec3(0, 0.0222f, -0.045f));
        c.push_back(vec3(0, 0.0202f, -0.060f));
        c.push_back(vec3(0, 0.0185f, -0.071f));
        c.push_back(vec3(0, 0.0125f, -0.0810f));
        c.push_back(vec3(0, 0.0045f, -0.0845f));
        for (vec3& q : c) q = transformPoint(lampXf, q);
        c.push_back({-0.575f, cr, -0.300f});
        c.push_back({-0.578f, cr, -0.317f});
        c.push_back({-0.5788f, cr * 1.2f, -0.3262f});
        c.push_back({-0.579f, -0.007f, -0.3312f});
        c.push_back({-0.579f, -0.050f, -0.3318f});
        c.push_back({-0.579f, -0.120f, -0.3318f});
        t.tube(catmull(c, 0.016f), cr, 6);
        put(gCable, t, mat4::identity());
    }

    // ---- small life details: things used and put down ----
    {
        // two coins on the mat, one partly over the other
        const float coinR[2] = {0.0115f, 0.0095f}, coinT[2] = {0.0019f, 0.0017f};
        const vec3 coinP[2] = {{0.468f, MAT_T, -0.085f}, {0.482f, MAT_T + 0.0002f, -0.070f}};
        for (int k = 0; k < 2; ++k) {
            float r = coinR[k], h = coinT[k];
            t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {r - 0.0004f, 0.0f}, {r, 0.0004f}, {r, h - 0.0004f}, {r - 0.0004f, h}, {r - 0.0010f, h},
                                {r - 0.0012f, h - 0.0002f}, {0.0f, h - 0.0002f}}, 28, false, false);
            mat4 xf = d3::translate(coinP[k]) * rotYd(37.0f * float(k));
            if (k == 1) xf = xf * rotZ(4.0f);
            put(gBrass, t, xf);
        }
        // hair tie: a loose, slightly squashed elastic loop
        {
            std::vector<vec3> p;
            for (int i = 0; i <= 40; ++i) {
                float a = float(i) / 40.0f * 6.2831853f;
                float r = 0.0165f * (1.0f + 0.12f * std::sin(2.0f * a + 0.7f));
                p.push_back({r * std::cos(a) * 1.15f, 0.0021f + 0.0007f * std::sin(3.0f * a), r * std::sin(a) * 0.85f});
            }
            p.back() = p.front();
            t.tube(p, 0.0021f, 8, false);
            put(gMatte, t, d3::translate({0.255f, MAT_T, -0.090f}) * rotYd(20.0f));
        }
        // eraser, worn round at one end
        {
            t.roundedBox({-0.020f, 0.0f, -0.0085f}, {0.020f, 0.010f, 0.0085f}, 0.0022f, 2);
            for (auto& v : t.vertices)
                if (v.px > 0.012f) v.py = std::fmin(v.py, 0.010f - 0.25f * (v.px - 0.012f) * (v.px - 0.012f) / 0.004f);
            put(gPenWhite, t, d3::translate({0.215f, MAT_T, -0.045f}) * rotYd(-28.0f));
        }
        // paper clip on the corner of the sticky note side
        {
            std::vector<vec3> p = {{0.000f, 0, 0.000f},   {0.026f, 0, 0.000f},  {0.030f, 0, 0.0035f}, {0.026f, 0, 0.007f},
                                   {0.004f, 0, 0.007f},   {0.0005f, 0, 0.0045f}, {0.004f, 0, 0.0020f}, {0.022f, 0, 0.0020f},
                                   {0.0245f, 0, 0.0040f}, {0.022f, 0, 0.0055f},  {0.010f, 0, 0.0055f}};
            t.tube(catmull(p, 0.0015f), 0.00045f, 6);
            put(gSteel, t, d3::translate({-0.010f, MAT_T + 0.00045f, 0.205f}) * rotYd(65.0f));
        }
        // binder clip holding the top edge of the printouts
        {
            const vec3 bc = {-0.478f, 0.0012f, -0.046f};
            const mat4 xf = d3::translate(bc) * rotYd(-4.0f);
            // jaws: a triangular-section black steel body
            t.roundedBox({-0.016f, -0.0004f, -0.0010f}, {0.016f, 0.0004f, 0.0120f}, 0.0003f, 1);
            MeshBuilder top;
            top.roundedBox({-0.016f, -0.0004f, -0.0010f}, {0.016f, 0.0004f, 0.0120f}, 0.0003f, 1);
            top.transform(d3::translate({0, 0.0012f, 0}) * rotX(-24.0f));
            t.append(top);
            t.roundedBox({-0.016f, -0.0003f, 0.0105f}, {0.016f, 0.0060f, 0.0125f}, 0.0006f, 1);
            put(gMatte, t, xf);
            // folded-back wire handles
            for (int sd = -1; sd <= 1; sd += 2) {
                std::vector<vec3> p = {{float(sd) * 0.011f, 0.0025f, 0.0100f}, {float(sd) * 0.011f, 0.0045f, 0.0030f},
                                       {float(sd) * 0.010f, 0.0050f, -0.0140f}, {0.0f, 0.0052f, -0.0175f},
                                       {float(-sd) * 0.003f, 0.0052f, -0.0165f}};
                if (sd < 0) p = {{-0.011f, 0.0006f, 0.0100f}, {-0.011f, 0.0008f, 0.0020f}, {-0.010f, 0.0010f, -0.0140f}, {0.0f, 0.0012f, -0.0175f},
                                 {0.011f, 0.0010f, -0.0140f}, {0.011f, 0.0008f, 0.0020f}, {0.011f, 0.0006f, 0.0100f}};
                else p = {{-0.011f, 0.0040f, 0.0100f}, {-0.011f, 0.0065f, 0.0040f}, {-0.010f, 0.0095f, -0.0080f}, {0.0f, 0.0105f, -0.0110f},
                          {0.010f, 0.0095f, -0.0080f}, {0.011f, 0.0065f, 0.0040f}, {0.011f, 0.0040f, 0.0100f}};
                t.tube(catmull(p, 0.0015f), 0.0006f, 6);
            }
            put(gSteel, t, xf);
        }
        // a folded note (tri-fold, half opened) on the desk by the lamp
        {
            const int NU = 12, NV = 6;
            size_t st = t.vertices.size();
            t.sheet(NU, NV, [](float s, float v) {
                float x = (s - 0.5f) * 0.099f;
                float y = 0.0003f;
                float a = std::fabs(x) - 0.0165f;
                if (a > 0.0f) y += a * (x > 0 ? 0.42f : 0.18f);
                return vec3(x, y, (v - 0.5f) * 0.070f);
            });
            for (int j = 0; j <= NV; ++j)
                for (int i = 0; i <= NU; ++i) {
                    auto& vv = t.vertices[st + size_t(j) * (NU + 1) + size_t(i)];
                    vec2 uv = rA4.at(0.01f + 0.03f * float(i) / NU, 0.01f + 0.02f * float(j) / NV);
                    vv.u = uv.x;
                    vv.v = uv.y;
                }
            put(gPaper, t, d3::translate({-0.360f, 0.0f, -0.250f}) * rotYd(38.0f));
        }
        // pencil shavings: thin frilled curls next to the mug
        for (int k = 0; k < 3; ++k) {
            std::vector<vec3> p;
            float R = 0.0055f + 0.0015f * float(k);
            for (int i = 0; i <= 10; ++i) {
                float a = float(i) / 10.0f * 4.4f;
                p.push_back({R * std::cos(a), 0.0012f + 0.0007f * std::sin(a * 1.7f), R * std::sin(a) * 0.8f});
            }
            t.tube(p, 0.0008f, 5);
            t.transform(scale({1.0f, 0.35f, 1.0f}));
            uvConst(t, 0, rWood.at(0.5f, 0.3f + 0.2f * float(k)));
            put(gWood, t, d3::translate({0.240f + 0.014f * float(k), 0.0f, -0.272f + 0.009f * float(k * k)}) * rotYd(70.0f * float(k)));
        }
        // a dropped echeveria leaf and a few crumbs of top dressing around the pot
        {
            MeshBuilder lf;
            leafMesh(lf, 0.030f, 0.016f, 0.0050f, 0.10f, rLeafDry, 5, 6);
            lf.transform(d3::translate({0.600f, 0.0023f, -0.115f}) * rotYd(140.0f) * rotZ(-4.0f));
            put(gLeaf, lf, mat4::identity());
            for (int k = 0; k < 7; ++k) {
                float a = 1.1f + float(k) * 0.83f + 0.3f * h01(k, 1, 77u);
                float r = 0.060f + 0.022f * h01(k, 2, 77u);
                float s = 0.0011f + 0.0012f * h01(k, 3, 77u);
                t.sphere({0.522f + r * std::cos(a), s * 0.6f, -0.192f + r * std::sin(a)}, s, 6, 4);
            }
            uvConst(t, 0, rGravel.at(0.4f, 0.6f));
            put(gGravel, t, mat4::identity());
        }
    }

    // ---- emit ----
    auto emit = [&](MeshBuilder& g, uint32_t mat, bool twoSided = false) {
        m.b.append(g);
        m.emit(mat, twoSided);
    };
    emit(gFelt, mFelt);
    emit(gAlu, mAlu);
    emit(gKeys, mKeys);
    emit(gKeysWorn, mKeysWorn);
    emit(gMatte, mMatte);
    emit(gBezel, mBezel);
    emit(gPanel, mPanel);
    emit(gHinge, mHinge);
    emit(gPad, mPad);
    emit(gPaper, mPaper, true);
    emit(gCloth, mCloth);
    emit(gRibbon, mRibbon, true);
    emit(gGlaze, mGlaze);
    emit(gTerra, mTerra);
    emit(gLeaf, mLeaf);
    emit(gGravel, mGravel);
    emit(gWood, mWood);
    emit(gPencilG, mPencilG);
    emit(gPencilN, mPencilN);
    emit(gPenNavy, mPenNavy);
    emit(gPenWhite, mPenWhite);
    emit(gCoat, mCoat);
    emit(gSteel, mSteel);
    emit(gBrass, mBrass);
    emit(gEnamel, mEnamel);
    emit(gBulb, mBulb);
    emit(gCable, mCable);
}
