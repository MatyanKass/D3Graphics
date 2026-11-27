// Open bookcase in oiled solid oak, 0.80 x 1.85 x 0.32 m, of our own design:
// two 22 mm side panels (scribed at the back bottom for the skirting), a recessed plinth,
// six housed shelves (front edges set back 10 mm, the loaded ones sag by a millimetre or
// two), oak back rails top and bottom and a blackened steel X-brace across the open back.
// Filled like a real shelf at home: rows of cloth hardbacks, jacketed books and
// paperbacks of varied size (rounded spines with foil rules and label blocks, no text),
// leaning books, horizontal stacks, a steel bookend, two linen storage boxes with
// leather pulls (one with a brass label holder), a trailing heart-leaf plant in a
// terracotta pot, an oak photo frame with an abstract print, a stoneware bottle vase.
// Front +Z, origin = centre of the footprint on the floor.
#include "model.h"

#include <algorithm>
#include <array>
#include <functional>

namespace {
using namespace showcase;

// ---------------------------------------------------------------------------
// Tileable value noise with independent periods along x and y.
inline uint32_t hsh(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float h01(int x, int y, uint32_t s) { return float(hsh(x, y, s) & 0xFFFFFF) / 16777215.0f; }
inline int wrapi(int a, int p) { return p > 0 ? ((a % p) + p) % p : a; }
float vn(float x, float y, int px, int py, uint32_t s) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - float(xi), fy = y - float(yi);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    int x0 = wrapi(xi, px), x1 = wrapi(xi + 1, px), y0 = wrapi(yi, py), y1 = wrapi(yi + 1, py);
    float a = h01(x0, y0, s), b = h01(x1, y0, s), c = h01(x0, y1, s), d = h01(x1, y1, s);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
inline float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline vec3 mix3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }

// ---------------------------------------------------------------------------
// Oak. One tile = 2.0 m along the grain (u) x 0.5 m across (v), so a whole side panel
// fits without repeating; every part maps into its own window of it. Edge-glued staves,
// each sawn at its own distance from the pith: growth rings (cylinders around a
// wandering axis) cut by the board plane give flat-sawn cathedral figure next to
// straight grain. Earlywood: a darker porous band at the start of each ring.
constexpr float kOakU = 2.0f, kOakV = 0.5f;
constexpr float kStaveY[] = {0.0f, 0.105f, 0.232f, 0.355f, 0.5f};

struct OakS { float early, pore, glue, tone; int stave; };
OakS oakS(float u, float v) {
    float x = u * kOakU, y = v * kOakV;
    int s = 0;
    while (s < 3 && y >= kStaveY[s + 1]) ++s;
    float y0 = kStaveY[s], y1 = kStaveY[s + 1], w = y1 - y0;
    uint32_t sd = 3100u + uint32_t(s) * 53u;
    float h1 = h01(s, 1, sd), h2 = h01(s, 2, sd), h3 = h01(s, 3, sd), h4 = h01(s, 4, sd);
    float xs = x + 4.3f * h4;
    float yc = y0 + w * (0.15f + 0.7f * h1) + 0.04f * (vn(xs * 1.2f, 0.5f, 0, 0, sd + 5) - 0.5f);
    float dist = 0.004f + 0.025f * h2 + (h3 - 0.5f) * 0.02f * xs + 0.06f * (vn(xs * 1.5f, 1.5f, 0, 0, sd + 6) - 0.5f);
    dist = std::sqrt(dist * dist + 0.0025f * 0.0025f);
    float dy = y - yc + 0.0015f * (vn(xs * 7.0f, y * 30.0f, 0, 0, sd + 12) - 0.5f);
    float r = std::sqrt(dy * dy + dist * dist);
    float ang = std::atan2(dy, dist);
    r *= 1.0f + 0.05f * (vn(ang * 2.0f + 7.0f * float(s), xs * 2.2f, 0, 0, sd + 7) - 0.5f);
    float phase = r * 250.0f + 7.0f * vn(r * 8.0f, float(s), 0, 0, sd + 8) + 2.0f * vn(r * 35.0f, float(s) + 0.5f, 0, 0, sd + 11);
    int ring = int(std::floor(phase));
    float f = phase - float(ring);
    float hr = h01(ring, s, sd + 10);
    float ew = 0.22f + 0.12f * hr;
    float early = sstep(0.0f, 0.08f, f) * (1.0f - sstep(ew, ew + 0.18f, f));
    early = std::fmax(early * (0.7f + 0.3f * hr), 0.25f * sstep(0.6f, 1.0f, f));
    float pn = 0.7f * vn(x * 30.0f, y * 520.0f, 0, 0, 3191) + 0.3f * vn(x * 80.0f, y * 700.0f, 0, 0, 3199);
    float pore = sstep(0.62f, 0.85f, pn) * (0.2f + 0.8f * early);
    float glue = std::fmin(y - y0, y1 - y);
    float tone = 0.6f * vn(x * 3.0f, y * 4.0f, 0, 0, 3192) + 0.4f * vn(x * 9.0f, y * 24.0f, 0, 0, 3193);
    return {early, pore, glue, tone, s};
}
// Medullary rays: short lenticular flecks across the grain, stronger where the board is
// close to quarter-sawn (small dist); a few mm long, never thinner than ~3 texels.
float oakRay(float u, float v) {
    float x = u * kOakU, y = v * kOakV;
    float cell = vn(x * 40.0f, y * 260.0f, 0, 0, 3201);
    float len = vn(x * 9.0f, y * 90.0f, 0, 0, 3202);
    return sstep(0.80f, 0.93f, cell) * sstep(0.45f, 0.8f, len);
}
vec4 oakAlbedo(float u, float v) {
    OakS o = oakS(u, v);
    float x = u * kOakU, y = v * kOakV;
    // per-stave hue: some boards warmer/redder, some greyer (albedo ~0.30-0.48 linear)
    float hs = h01(o.stave, 9, 3194), hh = h01(o.stave, 11, 3195);
    vec3 light = mix3(srgb(190, 150, 104), srgb(182, 148, 110), hh);
    vec3 dark = mix3(srgb(142, 98, 60), srgb(132, 98, 66), hh), poreC = srgb(96, 64, 38);
    float k = clampf(0.65f * o.early + 0.4f * (o.tone - 0.5f) + 0.10f, 0.0f, 1.0f);
    vec3 c = mix3(light, dark, k) * (1.0f + 0.20f * (hs - 0.5f));
    // pores read as fine dark streaks along the grain, densest in earlywood
    c = mix3(c, poreC, o.pore * 0.65f);
    float ray = oakRay(u, v);
    c = mix3(c, srgb(206, 172, 128), 0.35f * ray * (1.0f - o.early));
    // mineral streak / sap stain, rare and large
    float streak = sstep(0.78f, 0.95f, vn(x * 1.3f, y * 14.0f, 0, 0, 3196));
    c = c * (1.0f - 0.12f * streak);
    // slight UV darkening/ambering variation at metre scale
    c = c * (0.94f + 0.12f * vn(x * 0.7f, y * 1.5f, 0, 0, 3197));
    c = c * (1.0f - 0.10f * sstep(0.001f, 0.0f, o.glue));
    // satin oil finish: pores and earlywood duller, rays and smudged patches glossier
    float smudge = vn(x * 6.0f, y * 8.0f, 0, 0, 3198);
    float rough = 0.40f + 0.10f * o.early + 0.18f * o.pore - 0.06f * ray + 0.10f * (smudge - 0.5f);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.25f, 0.8f));
}
float oakHeight(float u, float v) {
    OakS o = oakS(u, v);
    // shallow pores: deep ones turn into bright specks on the bevels at grazing light
    return 0.6f - 0.16f * o.pore - 0.08f * o.early + 0.04f * oakRay(u, v) - 0.2f * sstep(0.0008f, 0.0f, o.glue);
}

// ---------------------------------------------------------------------------
// Second texture: one 0.5 m tile shared by everything soft or printed.
//   u < 0.25, v < 0.35 : the framed print (mat with a bevelled window + abstract image)
//   u < 0.25, v >= 0.35: page edges of the books (fine striations along the pages)
//   0.25 <= u < 0.625  : book cloth (fine mottled buckram), periodic along v
//   u >= 0.625         : coarse slubby linen for the storage boxes, periodic along v
// Neutral (multiplied by the material colour) except for the print.
constexpr float kMiscM = 0.5f, kK = 1.0f / kMiscM;   // metres per tile, tile units per metre
constexpr float kIslandU = 0.25f, kPhotoV = 0.35f;
constexpr float kClothU0 = 0.25f, kPrintU0 = 0.4375f, kLinenU0 = 0.625f;
inline float regionW(float u0) { return u0 < kLinenU0 ? 0.1875f : 0.375f; }
// Print: the photo quad of 0.120 x 0.170 m maps to the island at (2.5 mm, 2.5 mm).
constexpr float kPhotoQW = 0.120f, kPhotoQH = 0.170f, kPhotoOff = 0.0025f;

vec3 printImage(float px, float py) {
    // Abstract colour field: a veiled warm disc over soft horizontal bands, dusk tones.
    float wx = px + 0.04f * (vn(px * 3.0f, py * 3.0f, 0, 0, 711) - 0.5f);
    float wy = py + 0.05f * (vn(px * 2.5f + 4.0f, py * 2.5f, 0, 0, 712) - 0.5f);
    float hz = 0.40f + 0.05f * (vn(wx * 2.0f, 3.0f, 0, 0, 713) - 0.5f);
    vec3 top = srgb(92, 108, 132), mid = srgb(196, 152, 146), glow = srgb(226, 200, 164);
    vec3 deep = srgb(48, 68, 78), shallow = srgb(112, 130, 132);
    vec3 c;
    if (wy > hz) {
        float t = (wy - hz) / (1.0f - hz);
        c = t < 0.35f ? mix3(glow, mid, sstep(0.0f, 0.35f, t)) : mix3(mid, top, sstep(0.3f, 1.0f, t));
    } else {
        float t = wy / hz;
        float streak = vn(wx * 1.4f, wy * 22.0f, 0, 0, 714);
        c = mix3(deep, shallow, sstep(0.0f, 1.0f, t) * (0.6f + 0.5f * streak));
        float refl = std::exp(-((wx - 0.64f) * (wx - 0.64f)) / (0.004f + 0.01f * t)) * sstep(0.2f, 1.0f, t) * (0.3f + 0.7f * streak);
        c = mix3(c, glow, 0.55f * refl);
    }
    float horizon = std::exp(-((wy - hz) * (wy - hz)) / 0.0012f);
    c = mix3(c, glow, 0.5f * horizon);
    float dx = (wx - 0.64f) / 0.75f, dy = wy - 0.63f;
    float disc = sstep(0.105f, 0.085f, std::sqrt(dx * dx * 1.0f + dy * dy) * 1.33f);
    c = mix3(c, srgb(232, 196, 142), 0.75f * disc);
    float grain = vn(px * 300.0f, py * 420.0f, 0, 0, 715) - 0.5f;
    return c * (1.0f + 0.05f * grain);
}

// Plain weave height in 0..1 at texel coords; period 6 texels, smooth (cos) profiles
// with per-thread width jitter so it never reads as a perfect grid.
float clothWeave(float tx, float ty) {
    const float P = 6.0f, TAU = 6.2831853f;
    float ix = std::floor(tx / P), iy = std::floor(ty / P);
    float jx = 0.25f * (vn(ix * 0.37f, ty / 40.0f, 0, 0, 761) - 0.5f);
    float jy = 0.25f * (vn(tx / 40.0f, iy * 0.37f, 0, 0, 762) - 0.5f);
    float warp = 0.5f + 0.5f * std::cos(TAU * (tx / P + jx));
    float weft = 0.5f + 0.5f * std::cos(TAU * (ty / P + jy));
    bool over = (int(ix) + int(iy)) & 1;
    float h = over ? 0.6f * warp + 0.4f * weft : 0.4f * warp + 0.6f * weft;
    return clampf(h, 0.0f, 1.0f);
}
vec4 miscAlbedo(float u, float v) {
    float tx = u * 1024.0f, ty = v * 1024.0f;
    if (u < kIslandU) {
        if (v < kPhotoV) {
            float mx = u * kMiscM - kPhotoOff, my = v * kMiscM - kPhotoOff;   // metres on the photo quad
            const float cx = kPhotoQW * 0.5f, cy = kPhotoQH * 0.5f + 0.005f, hw = 0.037f, hh = 0.050f;
            float ex = std::fabs(mx - cx) - hw, ey = std::fabs(my - cy) - hh;
            float fib = vn(tx / 3.0f, ty / 3.0f, 0, 0, 721);
            if (ex < 0.0f && ey < 0.0f) {
                vec3 c = printImage((mx - (cx - hw)) / (2 * hw), (my - (cy - hh)) / (2 * hh));
                return vec4(c.x, c.y, c.z, 0.38f);
            }
            float e = std::fmax(ex, ey);
            if (e < 0.0016f) {
                // bevelled cut of the mat: the white core shows, lit from above
                float lit = ey > ex ? (my > cy ? 0.86f : 0.70f) : 0.78f;
                return vec4(lit, lit * 0.985f, lit * 0.95f, 0.9f);
            }
            vec3 mat = srgb(226, 221, 208) * (0.97f + 0.05f * fib);
            return vec4(mat.x, mat.y, mat.z, 0.92f);
        }
        // page edges: striations along v (the pages), varying across u
        float st = 0.6f * vn(tx / 2.0f, ty / 64.0f, 0, 0, 731) + 0.4f * vn(tx / 5.0f, ty / 128.0f, 0, 0, 732);
        float big = vn(tx / 40.0f, ty / 60.0f, 0, 0, 733);
        float c = (0.92f - 0.045f * st) * (0.96f + 0.06f * big);
        return vec4(c, c * 0.99f, c * 0.97f, 0.74f + 0.08f * st);
    }
    if (u < kLinenU0) {
        // book cloth (u < kPrintU0) and printed paper covers: nearly featureless at the
        // texel scale, a slow tone drift so every book (each at its own offset) gets its
        // own shade, faint fibres; cloth is matt, paper satin with a few smudges
        float fine = vn(tx / 2.0f, ty / 2.0f, 0, 512, 741);
        float fib = vn(tx / 2.0f, ty / 16.0f, 0, 64, 742);
        float big = 0.8f * vn(tx / 150.0f, ty / 256.0f, 0, 4, 744) + 0.2f * vn(tx / 40.0f, ty / 64.0f, 0, 16, 745);
        if (u < kPrintU0) {
            // buckram: plain weave of ~0.6 mm threads (6 texels per repeat) under starch,
            // threads vary in thickness (slubs), worn high spots slightly lighter and glossier
            float wv = clothWeave(tx, ty);
            float wear = sstep(0.6f, 0.9f, vn(tx / 30.0f, ty / 50.0f, 0, 32, 748));
            float c = (0.85f + 0.045f * (wv - 0.5f) + 0.05f * (fine - 0.5f) + 0.02f * (fib - 0.5f)) * (0.93f + 0.14f * (big - 0.5f));
            c *= 1.0f + 0.06f * wear;
            return vec4(c, c, c, 0.82f + 0.04f * (0.5f - wv) - 0.08f * wear);
        }
        float smudge = vn(tx / 24.0f, ty / 32.0f, 0, 32, 746);
        float c = (0.90f + 0.02f * (fine - 0.5f)) * (0.95f + 0.08f * (big - 0.5f));
        return vec4(c, c, c, 0.50f + 0.14f * (smudge - 0.5f) + 0.04f * (fine - 0.5f));
    }
    // linen: slubby warp and weft threads, a few nubs
    float w1 = vn(tx / 3.4f, ty / 22.0f, 0, 16, 751);
    float w2 = vn(tx / 22.0f, ty / 3.4f, 0, 256, 752);
    float f1 = vn(tx / 2.6f, ty / 2.6f * 0.25f, 0, 0, 753);
    float nub = sstep(0.82f, 0.96f, vn(tx / 6.0f, ty / 8.0f, 0, 128, 754));
    float t = 0.30f * w1 + 0.30f * w2 + 0.15f * f1 + 0.10f * nub + 0.15f * clothWeave(tx * 0.75f, ty * 0.75f);
    float big = vn(tx / 120.0f, ty / 128.0f, 0, 8, 755);
    float c = (0.84f + 0.08f * (t - 0.5f) + 0.04f * nub) * (0.95f + 0.1f * (big - 0.5f));
    return vec4(c, c * 0.99f, c * 0.97f, 0.88f + 0.06f * (0.5f - t));
}
float miscHeight(float u, float v) {
    float tx = u * 1024.0f, ty = v * 1024.0f;
    if (u < kIslandU) {
        if (v < kPhotoV) return 0.5f;
        return 0.5f + 0.10f * (vn(tx / 4.0f, ty / 64.0f, 0, 0, 731) - 0.5f);
    }
    if (u < kLinenU0) {
        // only gentle, low-frequency relief: fine normal noise turns into blotches under TAA
        float slow = vn(tx / 48.0f, ty / 64.0f, 0, 16, 747);
        if (u < kPrintU0) return 0.5f + 0.18f * (slow - 0.5f) + 0.12f * (clothWeave(tx, ty) - 0.5f);
        return 0.5f + 0.12f * (slow - 0.5f);
    }
    // relief only from the coarser slubs (fine normal noise blotches under TAA)
    float w1 = vn(tx / 7.0f, ty / 28.0f, 0, 16, 756);
    float w2 = vn(tx / 28.0f, ty / 7.0f, 0, 128, 757);
    float nub = sstep(0.82f, 0.96f, vn(tx / 6.0f, ty / 8.0f, 0, 128, 754));
    return clampf(0.5f + 0.12f * (clothWeave(tx * 0.75f, ty * 0.75f) - 0.5f) + 0.10f * (w1 - 0.5f) + 0.10f * (w2 - 0.5f) + 0.05f * nub, 0.0f, 1.0f);
}

// ---------------------------------------------------------------------------
// Material slots: every slot is one draw at the end.
enum Slot {
    S_OAK, S_OAK_END, S_STEEL, S_BRASS, S_PAPER, S_PAPER_OLD,
    S_CLOTH0, S_CLOTH7 = S_CLOTH0 + 7,
    S_PRINT0, S_PRINT7 = S_PRINT0 + 7,
    S_LINEN_A, S_LINEN_B, S_LEATHER, S_POT, S_SOIL, S_LEAF, S_VASE, S_VASE_FOOT, S_PHOTO, S_BOARD,
    S_COUNT
};
using Builders = std::array<MeshBuilder, S_COUNT>;

mat4 cols(vec3 cx, vec3 cy, vec3 cz, vec3 t) {
    mat4 m = mat4::identity();
    m.c[0] = vec4(cx, 0);
    m.c[1] = vec4(cy, 0);
    m.c[2] = vec4(cz, 0);
    m.c[3] = vec4(t, 1);
    return m;
}

// Appends the triangles of `src` for which keep(tri) is true to `dst`.
void appendIf(MeshBuilder& dst, const MeshBuilder& src, const std::function<bool(size_t)>& keep) {
    std::vector<int> map(src.vertices.size(), -1);
    for (size_t t = 0; t + 2 < src.indices.size(); t += 3) {
        if (!keep(t / 3)) continue;
        for (int k = 0; k < 3; ++k) {
            uint32_t i = src.indices[t + size_t(k)];
            if (map[i] < 0) {
                map[i] = int(dst.vertices.size());
                dst.vertices.push_back(src.vertices[i]);
            }
            dst.indices.push_back(uint32_t(map[i]));
        }
    }
}
void appendXf(MeshBuilder& dst, MeshBuilder& t, const mat4& xf) {
    t.transform(xf);
    dst.append(t);
    t = MeshBuilder();
}

// roundedBox faces in build order: fixed axis, then the two parameter axes.
constexpr int kFace[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 2, 0}, {1, 0, 2}, {2, 0, 1}, {2, 1, 0}};

// Solid oak part: grain along axis g; long-grain faces -> `face`, end grain -> `end`.
// `off` (metres) picks this part's window in the oak tile. Optional sag (along x).
void woodBox(MeshBuilder& face, MeshBuilder& end, vec3 mn, vec3 mx, float r, int seg, int g, vec2 off,
             const mat4& xf = mat4::identity(), float sag = 0.0f, float sagL = 1.0f) {
    MeshBuilder t;
    t.roundedBox(mn, mx, r, seg);
    size_t per = t.vertices.size() / 6, triPer = t.indices.size() / 18;
    vec3 ext = mx - mn;
    for (size_t i = 0; i < t.vertices.size(); ++i) {
        auto& v = t.vertices[i];
        vec3 p(v.px, v.py, v.pz);
        int a = kFace[i / per][0];
        if (a != g) {
            int o = 3 - a - g;
            v.u = p[g] - mn[g] + off.x;
            v.v = p[o] - mn[o] + off.y;
        } else {
            int b = (g + 1) % 3, c = (g + 2) % 3;
            int wide = ext[b] > ext[c] ? b : c, thin = wide == b ? c : b;
            v.u = p[wide] - mn[wide] + 0.6f * off.x + 0.05f;
            v.v = (p[thin] - mn[thin]) * 1.5f + off.y + 0.02f;
        }
        if (sag > 0.0f) {
            float q = 2.0f * v.px / sagL;
            v.py -= sag * std::fmax(0.0f, 1.0f - q * q);
        }
    }
    t.transform(xf);
    appendIf(face, t, [&](size_t k) { return kFace[k / triPer][0] != g; });
    appendIf(end, t, [&](size_t k) { return kFace[k / triPer][0] == g; });
}

// Rounded box textured from a region of the misc tile: per face the narrower side goes
// along u (squeezed if it does not fit), the other along v (periodic). `o01` in [0,1)^2
// picks the window.
void remapRegion(MeshBuilder& t, size_t from, float u0, float extentU, vec2 o01) {
    float rw = regionW(u0);
    float s = std::fmin(1.0f, (rw - 0.012f) / std::fmax(extentU * kK, 1e-4f));
    float room = std::fmax(0.0f, rw - 0.012f - extentU * kK * s);
    for (size_t i = from; i < t.vertices.size(); ++i) {
        auto& v = t.vertices[i];
        v.u = u0 + 0.006f + room * o01.x + v.u * kK * s;
        v.v = o01.y + v.v * kK;
    }
}
void regionBox(MeshBuilder& dst, vec3 mn, vec3 mx, float r, int seg, float u0, vec2 o01, const mat4& xf) {
    MeshBuilder t;
    t.roundedBox(mn, mx, r, seg);
    size_t per = t.vertices.size() / 6;
    vec3 ext = mx - mn;
    float maxNarrow = 0.0f;
    for (int f = 0; f < 6; ++f) maxNarrow = std::fmax(maxNarrow, std::fmin(ext[kFace[f][1]], ext[kFace[f][2]]));
    for (size_t i = 0; i < t.vertices.size(); ++i) {
        auto& v = t.vertices[i];
        vec3 p(v.px, v.py, v.pz);
        int b = kFace[i / per][1], c = kFace[i / per][2];
        int nar = ext[b] <= ext[c] ? b : c, wid = nar == b ? c : b;
        v.u = p[nar] - mn[nar];
        v.v = p[wid] - mn[wid] + 0.37f * float(i / per);
    }
    remapRegion(t, 0, u0, maxNarrow, o01);
    appendXf(dst, t, xf);
}
// Page block: u across the thickness (x), v along the pages, inside the paper island.
void paperBox(MeshBuilder& dst, vec3 mn, vec3 mx, float r, vec2 o01, const mat4& xf) {
    MeshBuilder t;
    // paper is guillotine-cut: a plain box (same face order as roundedBox)
    (void)r;
    t.box(mn, mx);
    size_t per = t.vertices.size() / 6;
    vec3 ext = mx - mn;
    for (size_t i = 0; i < t.vertices.size(); ++i) {
        auto& v = t.vertices[i];
        vec3 p(v.px, v.py, v.pz);
        int a = kFace[i / per][0];
        if (a == 0) {  // against the covers: hidden
            v.u = 0.12f;
            v.v = 0.6f;
            continue;
        }
        int o = a == 1 ? 2 : 1;
        float roomU = std::fmax(0.0f, kIslandU - 0.014f - ext.x * kK);
        float roomV = std::fmax(0.0f, 1.0f - kPhotoV - 0.014f - ext[o] * kK);
        v.u = 0.007f + roomU * o01.x + (p.x - mn.x) * kK;
        v.v = kPhotoV + 0.007f + roomV * o01.y + (p[o] - mn[o]) * kK;
    }
    appendXf(dst, t, xf);
}

// ---------------------------------------------------------------------------
// Bevelled slab from a 2D outline (a, b), counter-clockwise: faces at w = 0 and
// w = thick (point = O + A*a + B*b + N*w), quarter-round edges of radius r. Grain along b.
void earClip(const std::vector<vec2>& p, std::vector<uint32_t>& tris) {
    std::vector<int> idx(p.size());
    for (size_t i = 0; i < p.size(); ++i) idx[i] = int(i);
    auto cr = [](vec2 o, vec2 a, vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    int guard = 0;
    while (idx.size() > 3 && guard++ < 20000) {
        bool clipped = false;
        for (size_t k = 0; k < idx.size(); ++k) {
            int i0 = idx[(k + idx.size() - 1) % idx.size()], i1 = idx[k], i2 = idx[(k + 1) % idx.size()];
            if (cr(p[size_t(i0)], p[size_t(i1)], p[size_t(i2)]) <= 1e-12f) continue;
            bool inside = false;
            for (int j : idx) {
                if (j == i0 || j == i1 || j == i2) continue;
                vec2 q = p[size_t(j)];
                if (cr(p[size_t(i0)], p[size_t(i1)], q) > 0 && cr(p[size_t(i1)], p[size_t(i2)], q) > 0 && cr(p[size_t(i2)], p[size_t(i0)], q) > 0) {
                    inside = true;
                    break;
                }
            }
            if (inside) continue;
            tris.insert(tris.end(), {uint32_t(i0), uint32_t(i1), uint32_t(i2)});
            idx.erase(idx.begin() + long(k));
            clipped = true;
            break;
        }
        if (!clipped) break;
    }
    if (idx.size() == 3) tris.insert(tris.end(), {uint32_t(idx[0]), uint32_t(idx[1]), uint32_t(idx[2])});
}
struct Corner { vec2 p; float r; };
std::vector<vec2> filletPoly(const std::vector<Corner>& c, int n) {
    std::vector<vec2> out;
    size_t m = c.size();
    for (size_t i = 0; i < m; ++i) {
        vec2 P = c[i].p, A = c[(i + m - 1) % m].p, Bn = c[(i + 1) % m].p;
        vec2 d1{P.x - A.x, P.y - A.y}, d2{Bn.x - P.x, Bn.y - P.y};
        float l1 = std::sqrt(d1.x * d1.x + d1.y * d1.y), l2 = std::sqrt(d2.x * d2.x + d2.y * d2.y);
        d1 = vec2{d1.x / l1, d1.y / l1};
        d2 = vec2{d2.x / l2, d2.y / l2};
        float rc = c[i].r;
        vec2 C{P.x - d1.x * rc + d2.x * rc, P.y - d1.y * rc + d2.y * rc};
        for (int k = 0; k <= n; ++k) {
            float th = 0.5f * kPi * float(k) / float(n);
            float cs = std::cos(th), sn = std::sin(th);
            out.push_back(vec2{C.x + (-d2.x * cs + d1.x * sn) * rc, C.y + (-d2.y * cs + d1.y * sn) * rc});
        }
    }
    return out;
}
void bevelSlab(MeshBuilder& face, MeshBuilder& end, const std::vector<vec2>& poly, vec3 O, vec3 A, vec3 B, vec3 N,
               float thick, float r, int seg, vec2 off, bool flipU = false) {
    size_t n = poly.size();
    // outward in-plane normals per vertex (CCW outline: outward = right of the tangent)
    std::vector<vec2> nrm(n);
    for (size_t i = 0; i < n; ++i) {
        vec2 a = poly[(i + n - 1) % n], b = poly[i], c = poly[(i + 1) % n];
        vec2 e1{b.x - a.x, b.y - a.y}, e2{c.x - b.x, c.y - b.y};
        float l1 = std::sqrt(e1.x * e1.x + e1.y * e1.y), l2 = std::sqrt(e2.x * e2.x + e2.y * e2.y);
        vec2 n1{e1.y / l1, -e1.x / l1}, n2{e2.y / l2, -e2.x / l2};
        vec2 s{n1.x + n2.x, n1.y + n2.y};
        float ls = std::sqrt(s.x * s.x + s.y * s.y);
        s = vec2{s.x / ls, s.y / ls};
        float cosh = s.x * n1.x + s.y * n1.y;
        float mit = 1.0f / std::fmax(cosh, 0.5f);
        nrm[i] = vec2{s.x * mit, s.y * mit};
    }
    auto P3 = [&](vec2 q, float w) { return O + A * q.x + B * q.y + N * w; };
    // rings: front bevel (w = thick), then back bevel (w = 0)
    struct Ring { float inset, w, cn, sn; };
    std::vector<Ring> rings;
    for (int k = 0; k <= seg; ++k) {
        float th = 0.5f * kPi * float(k) / float(seg);
        rings.push_back({r * (1 - std::sin(th)), thick - r * (1 - std::cos(th)), std::cos(th), std::sin(th)});
    }
    for (int k = seg; k >= 0; --k) {
        float th = 0.5f * kPi * float(k) / float(seg);
        rings.push_back({r * (1 - std::sin(th)), r * (1 - std::cos(th)), -std::cos(th), std::sin(th)});
    }
    // side strips, segment by segment, long grain vs end grain by the edge direction
    for (size_t i = 0; i < n; ++i) {
        size_t j = (i + 1) % n;
        vec2 e{poly[j].x - poly[i].x, poly[j].y - poly[i].y};
        bool endGrain = std::fabs(e.x) > std::fabs(e.y);
        MeshBuilder& dst = endGrain ? end : face;
        uint32_t base = uint32_t(dst.vertices.size());
        for (const Ring& rg : rings) {
            for (size_t q : {i, j}) {
                vec2 nn = nrm[q];
                vec2 pp{poly[q].x - nn.x * rg.inset, poly[q].y - nn.y * rg.inset};
                vec3 p = P3(pp, rg.w);
                float ln = std::sqrt(nn.x * nn.x + nn.y * nn.y);
                vec3 nw = normalize(A * (nn.x / ln) * rg.sn + B * (nn.y / ln) * rg.sn + N * rg.cn);
                float uu, vv;
                if (endGrain) { uu = pp.x + 0.5f * off.x + 0.07f; vv = rg.w * 1.5f + off.y + 0.3f; }
                else { uu = (flipU ? 1.9f - pp.y : pp.y) + off.x; vv = rg.w + off.y + 0.33f; }
                dst.vertices.push_back({p.x, p.y, p.z, nw.x, nw.y, nw.z, uu, vv});
            }
        }
        for (uint32_t k = 0; k + 1 < uint32_t(rings.size()); ++k) {
            uint32_t a = base + 2 * k, b = a + 1, c = a + 2, d = a + 3;
            // check orientation against the normal
            const d3::gfx::Vertex &va = dst.vertices[a], &vb = dst.vertices[b], &vc = dst.vertices[c];
            vec3 g = cross(vec3(vb.px - va.px, vb.py - va.py, vb.pz - va.pz), vec3(vc.px - va.px, vc.py - va.py, vc.pz - va.pz));
            vec3 nv(va.nx + vb.nx, va.ny + vb.ny, va.nz + vb.nz);
            if (dot(g, nv) >= 0) dst.indices.insert(dst.indices.end(), {a, b, c, b, d, c});
            else dst.indices.insert(dst.indices.end(), {a, c, b, b, c, d});
        }
    }
    // caps
    std::vector<vec2> inset(n);
    for (size_t i = 0; i < n; ++i) inset[i] = vec2{poly[i].x - nrm[i].x * r, poly[i].y - nrm[i].y * r};
    std::vector<uint32_t> tris;
    earClip(inset, tris);
    for (int side = 0; side < 2; ++side) {
        vec3 nn = side ? N : -N;
        float w = side ? thick : 0.0f;
        uint32_t base = uint32_t(face.vertices.size());
        for (const vec2& q : inset) {
            vec3 p = P3(q, w);
            face.vertices.push_back({p.x, p.y, p.z, nn.x, nn.y, nn.z, (flipU ? 1.9f - q.y : q.y) + off.x, q.x + off.y});
        }
        for (size_t t = 0; t + 2 < tris.size(); t += 3) {
            uint32_t a = base + tris[t], b = base + tris[t + 1], c = base + tris[t + 2];
            const d3::gfx::Vertex &va = face.vertices[a], &vb = face.vertices[b], &vc = face.vertices[c];
            vec3 g = cross(vec3(vb.px - va.px, vb.py - va.py, vb.pz - va.pz), vec3(vc.px - va.px, vc.py - va.py, vc.pz - va.pz));
            if (dot(g, nn) >= 0) face.indices.insert(face.indices.end(), {a, b, c});
            else face.indices.insert(face.indices.end(), {a, c, b});
        }
    }
}

// Smooth Catmull-Rom resampling of a control polyline.
std::vector<vec3> smoothPath(const std::vector<vec3>& c, int perSeg) {
    std::vector<vec3> out;
    size_t n = c.size();
    for (size_t i = 0; i + 1 < n; ++i) {
        vec3 p0 = c[i > 0 ? i - 1 : i], p1 = c[i], p2 = c[i + 1], p3 = c[i + 2 < n ? i + 2 : i + 1];
        for (int k = 0; k < perSeg; ++k) {
            float t = float(k) / float(perSeg), t2 = t * t, t3 = t2 * t;
            vec3 q = 0.5f * ((2.0f * p1) + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                             (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3);
            out.push_back(q);
        }
    }
    out.push_back(c.back());
    return out;
}

// ---------------------------------------------------------------------------
// Books. Local frame: standing, thickness along x (centred), height along y from 0,
// depth along z (centred) with the spine at +z.
enum BookType { kCloth, kJacket, kPaperback };
struct Book {
    BookType type;
    float T, H, D;
    int cover;     // slot
    int paper;     // slot
    int deco;      // 0..3
    int decoSlot;  // slot of the label / band
    vec2 uvo;      // texture window
};

void bookSpineBand(MeshBuilder& dst, const Book& b, float zb, float bulge, float y0, float y1, float lift) {
    dst.sheet(8, 1, [&](float s, float t) {
        float a = kPi * (s - 0.5f) * 0.94f;
        return vec3((b.T * 0.5f + lift) * std::sin(a), y0 + t * (y1 - y0), zb + (bulge + lift) * std::cos(a));
    });
}

void buildBook(Builders& B, const Book& b, const mat4& xf) {
    MeshBuilder cov, pap, dec, foil;
    const float cu0 = b.type == kCloth ? kClothU0 : kPrintU0;
    const float T = b.T, H = b.H, D = b.D;
    if (b.type != kPaperback) {
        const float bd = 0.0024f, sq = 0.003f, sw = 0.0022f;
        const float bulge = clampf(T * 0.16f, 0.002f, 0.007f);
        const float zb = D * 0.5f - bulge;
        // boards
        MeshBuilder t;
        t.roundedBox({-T / 2, 0, -D / 2}, {-T / 2 + bd, H, zb + 0.0006f}, 0.0008f, 1);
        t.roundedBox({T / 2 - bd, 0, -D / 2}, {T / 2, H, zb + 0.0006f}, 0.0008f, 1);
        size_t per = t.vertices.size() / 12;
        for (size_t i = 0; i < t.vertices.size(); ++i) {
            auto& v = t.vertices[i];
            int a = kFace[(i / per) % 6][0];
            float zz = v.pz + D / 2, yy = v.py, xx = v.px + T / 2;
            if (a == 0) { v.u = zz; v.v = yy; }
            else if (a == 1) { v.u = xx; v.v = zz; }
            else { v.u = xx; v.v = yy; }
            v.v += 0.31f * float(i / per);
        }
        remapRegion(t, 0, cu0, D, b.uvo);
        cov.append(t);
        // rounded spine: shell of thickness sw (outer, inner, head and tail caps)
        auto outer = [&](float a) { return vec2{T * 0.5f * std::sin(a), zb + bulge * std::cos(a)}; };
        auto inner = [&](float a) { return vec2{(T * 0.5f - sw) * std::sin(a), zb + (bulge - sw) * std::cos(a) - 0.0004f}; };
        MeshBuilder sp;
        sp.sheet(8, 1, [&](float s, float tt) {
            vec2 q = outer(kPi * (s - 0.5f));
            return vec3(q.x, tt * H, q.y);
        });
        sp.sheet(8, 1, [&](float s, float tt) {
            vec2 q = inner(kPi * (0.5f - s));
            return vec3(q.x, tt * H, q.y);
        });
        for (int e = 0; e < 2; ++e) {
            float y = e ? H : 0.0f;
            sp.sheet(8, 1, [&](float s, float tt) {
                float a = kPi * ((e ? 1.0f - s : s) - 0.5f);
                vec2 qi = inner(a), qo = outer(a);
                return vec3(qi.x + (qo.x - qi.x) * tt, y, qi.y + (qo.y - qi.y) * tt);
            });
        }
        // spine UVs: u around (narrow), v along the height, continuing the cover window
        remapRegion(sp, 0, cu0, T * 1.7f, vec2{b.uvo.x * 0.7f, b.uvo.y + 0.13f});
        cov.append(sp);
        // page block, a little below the boards (squares)
        paperBox(pap, {-T / 2 + bd, sq, -D / 2 + sq}, {T / 2 - bd, H - sq, zb - 0.0005f}, 0.0007f, b.uvo, mat4::identity());
        // decoration on the spine
        const float lift = 0.00025f;
        if (b.deco == 1 || b.deco == 2) {
            float ys[4] = {H - 0.020f, H - 0.024f, 0.020f, 0.024f};
            for (float y : ys) bookSpineBand(foil, b, zb, bulge, y, y + 0.0012f, lift);
        }
        if (b.deco == 2) {
            float y0 = H * 0.64f, y1 = y0 + std::fmin(0.05f, H * 0.17f);
            bookSpineBand(dec, b, zb, bulge, y0, y1, lift * 0.6f);
            bookSpineBand(foil, b, zb, bulge, y0 - 0.004f, y0 - 0.003f, lift);
            bookSpineBand(foil, b, zb, bulge, y1 + 0.003f, y1 + 0.004f, lift);
        }
        if (b.deco == 3) {
            float y1 = H * 0.26f;
            bookSpineBand(dec, b, zb, bulge, 0.004f, y1, lift * 0.6f);
            bookSpineBand(foil, b, zb, bulge, y1 + 0.004f, y1 + 0.0052f, lift);
            bookSpineBand(foil, b, zb, bulge, H * 0.80f, H * 0.80f + 0.0012f, lift);
        }
    } else {
        // paperback: card cover wrapped round the block, flat spine with small radii
        const float rc = std::fmin(0.0016f, T * 0.2f);
        std::vector<vec2> path;
        path.push_back({-T / 2, -D / 2});
        for (int side = 0; side < 2; ++side) {
            // corner at (-T/2, D/2) then (T/2, D/2)
            vec2 P = side ? vec2{T / 2, D / 2} : vec2{-T / 2, D / 2};
            vec2 d1 = side ? vec2{1, 0} : vec2{0, 1}, d2 = side ? vec2{0, -1} : vec2{1, 0};
            vec2 C{P.x - d1.x * rc + d2.x * rc, P.y - d1.y * rc + d2.y * rc};
            for (int k = 0; k <= 3; ++k) {
                float th = 0.5f * kPi * float(k) / 3.0f;
                path.push_back({C.x + (-d2.x * std::cos(th) + d1.x * std::sin(th)) * rc, C.y + (-d2.y * std::cos(th) + d1.y * std::sin(th)) * rc});
            }
        }
        path.push_back({T / 2, -D / 2});
        int np = int(path.size());
        cov.sheet(np - 1, 1, [&](float s, float tt) {
            float f = s * float(np - 1);
            int i0 = std::min(int(f), np - 2);
            float fr = f - float(i0);
            vec2 a = path[size_t(i0)], c = path[size_t(i0 + 1)];
            return vec3(a.x + (c.x - a.x) * fr, tt * H, a.y + (c.y - a.y) * fr);
        });
        remapRegion(cov, 0, cu0, 2.0f * D + T, b.uvo);
        paperBox(pap, {-T / 2 + 0.0004f, 0.0004f, -D / 2 + 0.0002f}, {T / 2 - 0.0004f, H - 0.0002f, D / 2 - 0.0009f}, 0.0005f, b.uvo,
                 mat4::identity());
        float x0 = -T / 2 + rc, x1 = T / 2 - rc, z = D / 2 + 0.00018f;
        auto band = [&](MeshBuilder& d, float y0, float y1) { d.quad({x0, y0, z}, {x1 - x0, 0, 0}, {0, y1 - y0, 0}); };
        if (b.deco == 1) band(dec, H - 0.052f, H - 0.014f);
        if (b.deco == 2) { band(dec, H * 0.34f, H * 0.52f); band(dec, H - 0.010f, H - 0.006f); }
        if (b.deco == 3) {
            float e = std::fmin(0.010f, (x1 - x0) * 0.7f);
            dec.quad({-e / 2, 0.014f, z}, {e, 0, 0}, {0, e, 0});
            band(dec, H * 0.70f, H * 0.70f + 0.003f);
        }
    }
    appendXf(B[size_t(b.cover)], cov, xf);
    appendXf(B[size_t(b.paper)], pap, xf);
    if (!dec.vertices.empty()) {
        remapRegion(dec, 0, kPrintU0, 0.06f, vec2{b.uvo.y, b.uvo.x});
        appendXf(B[size_t(b.decoSlot)], dec, xf);
    }
    if (!foil.vertices.empty()) appendXf(B[S_BRASS], foil, xf);
}

// Book generator. size: 0 mixed, 1 smaller (paperbacks), 2 large (art books).
Book makeBook(d3::Rng& r, float maxH, int size, int& lastCover) {
    Book b;
    float p = r.uniform();
    if (size == 1) b.type = p < 0.2f ? kCloth : (p < 0.35f ? kJacket : kPaperback);
    else if (size == 2) b.type = p < 0.6f ? kCloth : kJacket;
    else b.type = p < 0.42f ? kCloth : (p < 0.62f ? kJacket : kPaperback);
    if (b.type == kPaperback) {
        b.H = r.uniform() < 0.2f ? r.range(0.210f, 0.235f) : r.range(0.176f, 0.205f);
        b.D = b.H * r.range(0.60f, 0.68f);
        b.T = r.uniform() < 0.3f ? r.range(0.008f, 0.014f) : r.range(0.014f, 0.034f);
    } else if (size == 2) {
        b.H = r.range(0.285f, 0.325f);
        b.D = b.H * r.range(0.72f, 0.80f);
        b.T = r.range(0.020f, 0.042f);
    } else {
        b.H = r.range(0.205f, 0.285f);
        b.D = b.H * r.range(0.64f, 0.74f);
        b.T = r.uniform() < 0.25f ? r.range(0.014f, 0.022f) : r.range(0.022f, 0.048f);
    }
    if (b.H > maxH) {
        float s = maxH / b.H;
        b.H *= s;
        b.D *= std::fmax(s, 0.85f);
    }
    int c;
    do {
        c = int(r.uniform() * 8.0f) % 8;
    } while (c == lastCover);
    lastCover = c;
    b.cover = (b.type == kCloth ? S_CLOTH0 : S_PRINT0) + c;
    b.paper = r.uniform() < 0.35f ? S_PAPER_OLD : S_PAPER;
    b.deco = int(r.uniform() * 4.0f) % 4;
    if (b.type == kCloth) b.decoSlot = S_PRINT0 + (c + 3 + int(r.uniform() * 2.0f)) % 8;
    else b.decoSlot = S_PRINT0 + (c + 2 + int(r.uniform() * 5.0f)) % 8;
    if (b.decoSlot == b.cover) b.decoSlot = S_PRINT0 + (c + 4) % 8;
    b.uvo = vec2{r.uniform(), r.uniform()};
    return b;
}

// ---------------------------------------------------------------------------
// Carcass dimensions
constexpr float kW = 0.80f, kH = 1.85f, kDp = 0.32f, kSide = 0.022f, kShelfT = 0.026f;
constexpr float kXin = kW * 0.5f - kSide;                 // inner face of the sides
constexpr float kShelfFront = 0.150f, kShelfBack = -0.150f;
constexpr float kTop[5] = {0.090f, 0.472f, 0.824f, 1.166f, 1.498f};   // top faces of the shelves
constexpr float kClear[5] = {0.356f, 0.326f, 0.316f, 0.306f, 0.326f};
constexpr float kSag[5] = {0.0f, 0.0026f, 0.0022f, 0.0010f, 0.0016f};
constexpr float kSagL = 2.0f * kXin + 0.016f;

float shelfY(int sh, float x) {
    float q = 2.0f * x / kSagL;
    return kTop[sh] - kSag[sh] * std::fmax(0.0f, 1.0f - q * q);
}
float restY(int sh, float x0, float x1) { return std::fmax(shelfY(sh, x0), shelfY(sh, x1)); }

struct Shelf {
    Builders& B;
    d3::Rng& r;
    int lastCover = -1;
    // Upright row from x0 towards x1 (either direction). Returns the free end and the
    // height of the last book. `raiseUntil`: books left of this x stand 1.8 mm higher.
    float row(int sh, float x0, float x1, int size, float& lastH, float raiseFrom = 1e9f, float raiseTo = -1e9f) {
        float dir = x1 > x0 ? 1.0f : -1.0f;
        float x = x0;
        lastH = 0.0f;
        for (int guard = 0; guard < 60; ++guard) {
            Book b = makeBook(r, kClear[sh] - 0.012f, size, lastCover);
            if (std::fabs(x1 - x) < b.T + 0.0005f) {
                b.T = std::fabs(x1 - x) - 0.0008f;
                if (b.T < 0.009f) break;
            }
            float xa = dir > 0 ? x : x - b.T, xb = xa + b.T;
            // spines are never in a line: most sit 4-20 mm back, a few were pushed in
            // deep, one now and then sticks out where it was last put back
            float pr = r.uniform();
            float zFront = kShelfFront - 0.004f - r.range(0.0f, 0.016f);
            if (pr < 0.10f) zFront = kShelfFront + r.range(0.004f, 0.016f);
            else if (pr < 0.22f) zFront -= r.range(0.018f, 0.034f);
            if (zFront - b.D < kShelfBack + 0.004f) zFront = kShelfBack + 0.004f + b.D;
            float y = restY(sh, xa, xb);
            float mid = 0.5f * (xa + xb);
            if (mid > raiseFrom && mid < raiseTo) y += 0.0018f;
            // a little yaw and a hair of tilt (a book never stands quite plumb); the
            // gap to the next book grows with the tilt so neighbours do not cut in
            float yaw = r.range(-1.4f, 1.4f), tilt = r.range(-0.5f, 0.5f);
            float slack = std::fabs(tilt) * kDegToRad * b.H * 0.5f;
            buildBook(B, b, translate({mid, y, zFront - b.D * 0.5f}) * rotateY(yaw * kDegToRad) * rotZ(tilt));
            lastH = b.H;
            x += dir * (b.T + slack + r.range(0.0004f, 0.0016f) + (r.uniform() < 0.12f ? r.range(0.002f, 0.006f) : 0.0f));
        }
        return x;
    }
    // A book leaning on the face at xN (the neighbour of height Hn): dir = -1 leans
    // towards -x (the row is on its left), +1 towards +x.
    void lean(int sh, float xN, float Hn, float deg, int dirLean, int size) {
        Book b = makeBook(r, kClear[sh] - 0.03f, size, lastCover);
        float th = deg * kDegToRad;
        float reach = std::fmin(b.H, Hn / std::cos(th)) * std::sin(th);
        float zFront = kShelfFront - 0.01f - r.range(0.0f, 0.012f);
        if (dirLean < 0) {
            float px = xN + reach + 0.0004f;
            mat4 xf = translate({px, shelfY(sh, px), zFront - b.D * 0.5f}) * rotZ(deg) * translate({b.T * 0.5f, 0, 0});
            buildBook(B, b, xf);
        } else {
            float px = xN - reach - 0.0004f;
            mat4 xf = translate({px, shelfY(sh, px), zFront - b.D * 0.5f}) * rotZ(-deg) * translate({-b.T * 0.5f, 0, 0});
            buildBook(B, b, xf);
        }
    }
    // Horizontal stack, spines to the front, centred at cx.
    float stack(int sh, float cx, int count, int size, float maxLen) {
        std::vector<Book> bs;
        for (int i = 0; i < count; ++i) {
            Book b = makeBook(r, maxLen, size, lastCover);
            if (b.type == kPaperback && size != 1) b.T = std::fmax(b.T, 0.016f);
            bs.push_back(b);
        }
        std::sort(bs.begin(), bs.end(), [](const Book& a, const Book& c) { return a.H * a.D > c.H * c.D; });
        float y = shelfY(sh, cx);
        for (size_t i = 0; i < bs.size(); ++i) {
            const Book& b = bs[i];
            float yaw = r.range(-3.5f, 3.5f) * (i == 0 ? 0.4f : 1.0f);
            float zFront = kShelfFront - 0.006f - r.range(0.0f, 0.012f);
            float x = cx + r.range(-0.008f, 0.008f);
            mat4 xf = translate({x, y + b.T * 0.5f, zFront - b.D * 0.5f}) * rotateY(yaw * kDegToRad) * rotZ(-90.0f) *
                      translate({0, -b.H * 0.5f, 0});
            buildBook(B, b, xf);
            y += b.T + 0.0003f;
        }
        return y;
    }
};

// ---------------------------------------------------------------------------
// Heart-leaf blade: base at the origin, along `L`, face normal `Nn`.
void leafBlade(MeshBuilder& dst, vec3 o, vec3 L, vec3 Nn, float len, float fold, float curl) {
    vec3 Wd = normalize(cross(Nn, L));
    Nn = normalize(cross(L, Wd));
    dst.sheet(5, 7, [&](float s, float t) {
        float xs = s * 2.0f - 1.0f;
        float sh = std::pow(std::sin(kPi * std::pow(0.06f + 0.94f * t, 0.72f)), 1.1f) * (1.0f - 0.45f * std::pow(t, 2.5f));
        float w = len * 0.31f * sh;
        float back = len * 0.16f * xs * xs * std::pow(1.0f - t, 4.0f);  // basal lobes around the petiole
        float along = t * len - back;
        float lift = -fold * std::fabs(xs) * w - curl * len * t * t;
        return o + L * along + Wd * (xs * w) + Nn * lift;
    });
}

}  // namespace

D3_MODEL(bookshelf, "Open oak bookcase with books, boxes, a trailing plant, a framed print and a vase", 0.80f, 1.85f, 0.32f) {
    using namespace showcase;
    // ---- textures and materials ----
    int oakTex = m.texture("bookshelf/oak", oakAlbedo, oakHeight, 0.12f);
    int miscTex = m.texture("bookshelf/misc", miscAlbedo, miscHeight, 0.30f);
    std::array<uint32_t, S_COUNT> mat{};
    std::array<bool, S_COUNT> twoSided{};
    auto oakMat = [&](int slot, const char* name, vec3 tint) {
        Material o;
        o.name = name;
        o.albedo = tint;
        o.albedoTexture = oakTex;
        o.normalTexture = oakTex;
        o.uvScaleU = 1.0f / kOakU;
        o.uvScaleV = 1.0f / kOakV;
        mat[size_t(slot)] = m.material(o);
    };
    auto plain = [&](int slot, const std::string& name, vec3 albedo, float rough, float metal = 0.0f, float trans = 0.0f) {
        Material o;
        o.name = name;
        o.albedo = albedo;
        o.roughness = rough;
        o.metallic = metal;
        o.transmission = trans;
        mat[size_t(slot)] = m.material(o);
    };
    auto misc = [&](int slot, const std::string& name, vec3 albedo) {
        Material o;
        o.name = name;
        o.albedo = albedo;
        o.albedoTexture = miscTex;
        o.normalTexture = miscTex;
        o.uvScaleU = o.uvScaleV = 1.0f;
        mat[size_t(slot)] = m.material(o);
    };
    oakMat(S_OAK, "bookshelf/oak", vec3(0.96f, 0.96f, 1.02f));
    oakMat(S_OAK_END, "bookshelf/oak-end", vec3(0.80f, 0.74f, 0.70f));
    plain(S_STEEL, "bookshelf/steel-black", srgb(46, 45, 44), 0.50f);
    plain(S_BRASS, "bookshelf/brass", vec3(1.0f, 0.78f, 0.40f) * 0.82f, 0.32f, 1.0f);
    misc(S_PAPER, "bookshelf/paper", srgb(240, 236, 226));
    misc(S_PAPER_OLD, "bookshelf/paper-old", srgb(228, 214, 184));
    const int cloth[8][3] = {{46, 74, 58}, {40, 52, 80}, {108, 40, 42}, {176, 128, 58}, {92, 104, 112}, {160, 148, 128}, {50, 50, 52}, {44, 92, 96}};
    const int print[8][3] = {{228, 218, 196}, {184, 100, 72}, {150, 170, 182}, {32, 32, 34}, {140, 156, 124}, {200, 152, 140}, {204, 160, 66}, {236, 232, 222}};
    for (int i = 0; i < 8; ++i) {
        misc(S_CLOTH0 + i, "bookshelf/cloth-" + std::to_string(i), srgb(cloth[i][0], cloth[i][1], cloth[i][2]));
        misc(S_PRINT0 + i, "bookshelf/print-" + std::to_string(i), srgb(print[i][0], print[i][1], print[i][2]));
        twoSided[size_t(S_CLOTH0 + i)] = twoSided[size_t(S_PRINT0 + i)] = true;
    }
    misc(S_LINEN_A, "bookshelf/linen-oat", srgb(188, 176, 156));
    misc(S_LINEN_B, "bookshelf/linen-slate", srgb(112, 118, 120));
    plain(S_LEATHER, "bookshelf/leather", srgb(110, 66, 40), 0.55f);
    plain(S_POT, "bookshelf/terracotta", srgb(178, 104, 74), 0.86f);
    plain(S_SOIL, "bookshelf/soil", srgb(56, 42, 32), 0.95f);
    plain(S_LEAF, "bookshelf/leaf", srgb(36, 68, 28), 0.32f, 0.0f, 0.3f);
    plain(S_VASE, "bookshelf/glaze", srgb(158, 168, 152), 0.30f);
    plain(S_VASE_FOOT, "bookshelf/stoneware", srgb(186, 168, 140), 0.85f);
    misc(S_PHOTO, "bookshelf/photo", vec3(1.0f));
    plain(S_BOARD, "bookshelf/hardboard", srgb(108, 84, 62), 0.8f);
    twoSided[S_BRASS] = twoSided[S_LEAF] = true;

    Builders B;
    MeshBuilder& oak = B[S_OAK];
    MeshBuilder& oakE = B[S_OAK_END];

    // ---- carcass ----
    {
        // side panels: scribed 20 x 80 mm at the back bottom for the skirting
        std::vector<Corner> outline = {{{0.160f, 0.0f}, 0.003f}, {{0.160f, kH}, 0.006f}, {{-0.160f, kH}, 0.006f},
                                       {{-0.160f, 0.080f}, 0.003f}, {{-0.140f, 0.080f}, 0.004f}, {{-0.140f, 0.0f}, 0.003f}};
        std::vector<vec2> poly = filletPoly(outline, 4);
        bevelSlab(oak, oakE, poly, {-kW / 2, 0.0018f, 0}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}, kSide, 0.0025f, 3, {0.04f, 0.165f});
        bevelSlab(oak, oakE, poly, {kXin, 0.0018f, 0}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}, kSide, 0.0025f, 3, {0.02f, 0.33f}, true);
        // shelves (housed 6 mm into the sides), the loaded ones sag a little
        const float xe = kXin + 0.006f;
        for (int s = 0; s < 5; ++s) {
            float zb = (s == 0) ? -0.142f : kShelfBack;
            vec2 off{0.1f + 0.21f * float(s), 0.02f + 0.045f * float((s * 3) % 5)};
            woodBox(oak, oakE, {-xe, kTop[s] - kShelfT, zb}, {xe, kTop[s], kShelfFront}, 0.0025f, 2, 0, off, mat4::identity(), kSag[s], kSagL);
        }
        // top board, flush with the sides, front set back 2 mm
        woodBox(oak, oakE, {-xe, kH - kShelfT, -0.152f}, {xe, kH, 0.158f}, 0.003f, 2, 0, {1.12f, 0.18f});
        // back rails and plinth
        woodBox(oak, oakE, {-xe, kH - kShelfT - 0.060f, -0.160f}, {xe, kH - kShelfT + 0.0015f, -0.142f}, 0.002f, 2, 0, {0.95f, 0.40f});
        woodBox(oak, oakE, {-xe, kTop[0], -0.160f}, {xe, kTop[0] + 0.060f, -0.142f}, 0.002f, 2, 0, {1.0f, 0.06f});
        woodBox(oak, oakE, {-xe, 0.001f, 0.112f}, {xe, kTop[0] - kShelfT, 0.130f}, 0.002f, 2, 0, {1.05f, 0.25f});
        // X-brace: two 20 x 3 mm blackened steel flats screwed to the back edges
        for (int k = 0; k < 2; ++k) {
            vec3 a{-kW / 2 + kSide * 0.68f, 0.135f, 0}, b{kW / 2 - kSide * 0.68f, kH - 0.075f, 0};
            if (k) std::swap(a.y, b.y);
            vec3 d = b - a;
            float len = length(d), ang = std::atan2(d.y, d.x) / kDegToRad;
            float z = -0.160f - 0.0016f - 0.0031f * float(k);
            MeshBuilder t;
            t.roundedBox({-len / 2 - 0.002f, -0.010f, -0.0015f}, {len / 2 + 0.002f, 0.010f, 0.0015f}, 0.0012f, 2);
            appendXf(B[S_STEEL], t, translate({0, 0.5f * (a.y + b.y), z}) * rotZ(ang));
            for (const vec3& ext : {a, b}) {
                t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0048f, 0.0f}, {0.0046f, 0.0008f}, {0.0034f, 0.0016f}, {0.0f, 0.0019f}}, 14, false, true);
                appendXf(B[S_STEEL], t, translate({ext.x, ext.y, z - 0.0015f}) * rotX(-90.0f));
            }
        }
    }

    // anti-tip wall bracket: a small steel angle screwed under the top board at the
    // back, its upstand meeting the wall plane (with two screw heads)
    {
        MeshBuilder t;
        const float bxc = 0.21f, yb = kH - kShelfT;
        t.roundedBox({bxc - 0.018f, yb - 0.0025f, -0.160f}, {bxc + 0.018f, yb, -0.118f}, 0.0006f, 1);
        t.roundedBox({bxc - 0.018f, yb - 0.040f, -0.1625f}, {bxc + 0.018f, yb, -0.160f}, 0.0006f, 1);
        appendXf(B[S_STEEL], t, mat4::identity());
        for (int k = 0; k < 2; ++k) {
            t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0038f, 0.0f}, {0.0030f, 0.0012f}, {0.0f, 0.0015f}}, 12, false, true);
            appendXf(B[S_STEEL], t, translate({bxc + (k ? 0.009f : -0.009f), yb - 0.0025f, -0.132f}) * rotX(180.0f));
        }
    }
    // felt-padded glides under the side panels (the case stands on four points, not
    // its whole edge, so a dark hairline of floor shows under each side)
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = 0; sz < 2; ++sz) {
            MeshBuilder t;
            t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0085f, 0.0f}, {0.0092f, 0.0008f}, {0.0092f, 0.0018f}, {0.0f, 0.0018f}}, 14, true, false);
            appendXf(B[S_STEEL], t, translate({float(sx) * (kW / 2 - kSide / 2), 0.0f, sz ? 0.140f : -0.125f}));
        }

    d3::Rng& rng = m.rng;
    Shelf sh{B, rng};
    float lastH = 0.0f;

    // ---- shelf 0 (floor level): big linen box, a stack of art books, two tall books ----
    auto storageBox = [&](float cx, float y, float W, float H, float D, int slot, bool label, vec2 o01) {
        float z0 = kShelfFront - 0.010f - D;
        regionBox(B[size_t(slot)], {cx - W / 2 + 0.003f, y, z0 + 0.003f}, {cx + W / 2 - 0.003f, y + H - 0.006f, z0 + D - 0.003f}, 0.003f, 2, kLinenU0, o01,
                  mat4::identity());
        // the lid never goes back square: a degree of twist and a couple of mm off
        float lyaw = label ? 0.9f : -1.3f, lox = label ? 0.0015f : -0.002f;
        mat4 lidXf = translate({cx + lox, 0, z0 + D * 0.5f}) * rotateY(lyaw * kDegToRad) * translate({-cx, 0, -(z0 + D * 0.5f)});
        regionBox(B[size_t(slot)], {cx - W / 2, y + H - 0.046f, z0}, {cx + W / 2, y + H, z0 + D}, 0.0045f, 2, kLinenU0,
                  vec2{1.0f - o01.x, o01.y + 0.3f}, lidXf);
        float zf = z0 + D - 0.003f;
        // leather pull: flat loop with brass rivets
        float py = y + (H - 0.046f) * 0.55f;
        {
            MeshBuilder t;
            std::vector<vec3> c = {{-0.024f, 0, -0.002f}, {-0.020f, 0, 0.004f}, {-0.012f, 0, 0.011f}, {0.0f, 0, 0.0135f},
                                   {0.012f, 0, 0.011f}, {0.020f, 0, 0.004f}, {0.024f, 0, -0.002f}};
            t.tube(smoothPath(c, 3), 0.0021f, 8, true);
            t.transform(scale({1.0f, 3.6f, 1.0f}));
            appendXf(B[S_LEATHER], t, translate({cx, py, zf}));
            for (int e = 0; e < 2; ++e) {
                t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0036f, 0.0f}, {0.0034f, 0.0010f}, {0.0022f, 0.0019f}, {0.0f, 0.0022f}}, 14, false, true);
                appendXf(B[S_BRASS], t, translate({cx + (e ? 0.0215f : -0.0215f), py, zf + 0.0012f}) * rotX(90.0f));
            }
        }
        if (label) {
            float ly = y + (H - 0.046f) * 0.80f, lw = 0.070f, lh = 0.036f, bt = 0.0035f;
            MeshBuilder t;
            t.roundedBox({cx - lw / 2, ly - lh / 2, zf}, {cx + lw / 2, ly - lh / 2 + bt, zf + 0.0016f}, 0.0006f, 1);
            t.roundedBox({cx - lw / 2, ly + lh / 2 - bt, zf}, {cx + lw / 2, ly + lh / 2, zf + 0.0016f}, 0.0006f, 1);
            t.roundedBox({cx - lw / 2, ly - lh / 2, zf}, {cx - lw / 2 + bt, ly + lh / 2, zf + 0.0016f}, 0.0006f, 1);
            t.roundedBox({cx + lw / 2 - bt, ly - lh / 2, zf}, {cx + lw / 2, ly + lh / 2, zf + 0.0016f}, 0.0006f, 1);
            appendXf(B[S_BRASS], t, mat4::identity());
            paperBox(B[S_PAPER], {cx - lw / 2 + 0.002f, ly - lh / 2 + 0.002f, zf}, {cx + lw / 2 - 0.002f, ly + lh / 2 - 0.002f, zf + 0.0006f}, 0.0002f,
                     vec2{0.3f, 0.7f}, mat4::identity());
        }
    };
    storageBox(-0.200f, kTop[0], 0.340f, 0.250f, 0.270f, S_LINEN_A, true, {0.2f, 0.1f});
    const float stackTop0 = sh.stack(0, 0.158f, 3, 2, 0.300f);
    sh.row(0, kXin - 0.0008f, 0.318f, 2, lastH);

    // ---- shelf 1: a long row held by a steel bookend, a small slate linen box ----
    {
        const float bx = 0.150f;  // inner face of the bookend's upright
        float xr = sh.row(1, -kXin + 0.0008f, bx - 0.0006f, 0, lastH, 0.04f, 0.2f);
        (void)xr;
        // bookend: 1.8 mm blackened steel, base plate under the last books
        std::vector<Corner> up = {{{0.108f, 0.0f}, 0.002f}, {{0.108f, 0.165f}, 0.012f}, {{-0.032f, 0.165f}, 0.012f}, {{-0.032f, 0.0f}, 0.002f}};
        std::vector<vec2> poly = filletPoly(up, 4);
        float yb = shelfY(1, bx);
        bevelSlab(B[S_STEEL], B[S_STEEL], poly, {bx, yb, 0}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}, 0.0018f, 0.0006f, 2, {0, 0});
        MeshBuilder t;
        t.roundedBox({0.040f, yb - 0.0004f, -0.032f}, {bx + 0.0018f, yb + 0.0018f, 0.108f}, 0.0006f, 1);
        appendXf(B[S_STEEL], t, mat4::identity());
        storageBox(0.280f, kTop[1], 0.190f, 0.170f, 0.270f, S_LINEN_B, false, {0.6f, 0.5f});
    }

    // ---- shelf 2: two rows and a horizontal stack between them ----
    sh.row(2, -kXin + 0.0008f, -0.032f, 0, lastH);
    const float stackTop2 = sh.stack(2, 0.088f, 4, 0, 0.215f);
    sh.row(2, kXin - 0.0008f, 0.205f, 0, lastH);

    // ---- shelf 3: trailing plant, framed print, a row with a leaning book ----
    {
        float xEnd = sh.row(3, kXin - 0.0008f, 0.07f, 0, lastH);
        sh.lean(3, xEnd + 0.0008f, lastH, 16.0f, +1, 1);
    }
    float stackTop4 = 0.0f;
    // ---- shelf 4 (eye level): smaller books leaning, the vase, a stack ----
    {
        float xEnd = sh.row(4, -kXin + 0.0008f, -0.11f, 1, lastH);
        sh.lean(4, xEnd - 0.0008f, lastH, 21.0f, -1, 1);
        stackTop4 = sh.stack(4, 0.262f, 3, 1, 0.200f);
    }

    // ---- terracotta pot with a trailing heart-leaf plant (shelf 3, left) ----
    {
        const vec3 P{-0.272f, kTop[3], 0.030f};
        MeshBuilder t;
        t.lathe(P, {{0.0f, 0.0f}, {0.043f, 0.0f}, {0.0462f, 0.0028f}, {0.0545f, 0.080f}, {0.0575f, 0.083f}, {0.0592f, 0.086f},
                    {0.0598f, 0.103f}, {0.0588f, 0.1058f}, {0.0562f, 0.1062f}, {0.0548f, 0.1035f}, {0.0538f, 0.090f}},
                40, true, false);
        B[S_POT].append(t);
        t = MeshBuilder();
        t.lathe(P, {{0.0f, 0.0935f}, {0.020f, 0.0932f}, {0.040f, 0.0918f}, {0.0545f, 0.0890f}}, 32, false, false);
        B[S_SOIL].append(t);
        t = MeshBuilder();
        // vines: (start angle, length, kind) kind 0 = upright tuft, 1 = trailing over the front edge
        struct Vine { float ang, reach, drop, side; int kind; };
        const Vine vines[] = {{95.0f, 0.08f, 0.0f, 0.0f, 0},  {320.0f, 0.08f, 0.0f, 0.0f, 0}, {25.0f, 0.07f, 0.0f, 0.0f, 0},
                              {60.0f, 0.0f, 0.31f, 0.05f, 1},
                              {120.0f, 0.0f, 0.21f, -0.03f, 1}, {20.0f, 0.0f, 0.13f, 0.09f, 1}, {85.0f, 0.0f, 0.08f, -0.01f, 1}};
        MeshBuilder leaves, stems;
        for (const Vine& vi : vines) {
            float a = vi.ang * kDegToRad;
            vec3 s0 = P + vec3(0.012f * std::cos(a), 0.092f, 0.012f * std::sin(a));
            std::vector<vec3> ctrl;
            if (vi.kind == 0) {
                vec3 dir(std::cos(a), 0, std::sin(a));
                ctrl = {s0, s0 + vec3(0, 0.05f, 0) + dir * 0.015f, s0 + vec3(0, 0.09f, 0) + dir * 0.045f, s0 + vec3(0, 0.105f, 0) + dir * vi.reach};
            } else {
                float sx = vi.side;
                float zEdge = kShelfFront + 0.012f;
                ctrl = {s0,
                        s0 + vec3(0.01f * std::cos(a), 0.035f, 0.02f),
                        vec3(P.x + sx * 0.3f, P.y + 0.112f, P.z + 0.062f),
                        vec3(P.x + sx * 0.6f, kTop[3] + 0.020f, zEdge - 0.004f),
                        vec3(P.x + sx * 0.8f, kTop[3] - 0.030f, zEdge + 0.006f),
                        vec3(P.x + sx * 1.0f + 0.01f, kTop[3] - vi.drop * 0.6f, zEdge + 0.012f),
                        vec3(P.x + sx * 1.1f - 0.01f, kTop[3] - vi.drop, zEdge + 0.018f)};
            }
            std::vector<vec3> path = smoothPath(ctrl, 5);
            stems.tube(path, 0.0016f, 5, true);
            // leaves along the vine
            float acc = 0.0f, next = 0.02f;
            int li = 0;
            for (size_t i = 1; i < path.size(); ++i) {
                acc += length(path[i] - path[i - 1]);
                if (acc < next) continue;
                next = acc + rng.range(0.022f, 0.034f);
                vec3 tg = normalize(path[i] - path[i - 1]);
                float sideSign = (li++ & 1) ? 1.0f : -1.0f;
                vec3 lat = normalize(cross(tg, vec3(0, 0, 1)) + vec3(0.0001f, 0, 0));
                float len = rng.range(0.045f, 0.068f) * (vi.kind == 0 ? 1.0f : 0.9f);
                vec3 L, Nn;
                if (vi.kind == 0 || path[i].y > kTop[3] + 0.01f) {
                    // spread outwards and a little up, faces to the light
                    vec3 out = normalize(vec3(path[i].x - P.x, 0, path[i].z - P.z) + vec3(0.0001f, 0, 0));
                    L = normalize(out * 0.85f + vec3(0, 0.25f, 0) + lat * 0.3f * sideSign);
                    Nn = normalize(vec3(0, 1, 0) + out * 0.5f + vec3(0, 0, 0.4f));
                } else {
                    // hanging: tips down, blades facing the room
                    L = normalize(vec3(sideSign * rng.range(0.3f, 0.9f), -1.0f, rng.range(0.1f, 0.6f)));
                    Nn = normalize(vec3(sideSign * rng.range(0.2f, 0.9f), rng.range(0.1f, 0.6f), 1.0f));
                }
                vec3 base = path[i] + (L * 0.022f + lat * sideSign * 0.004f);
                std::vector<vec3> pet = {path[i], path[i] + L * 0.011f + vec3(0, 0.004f, 0), base};
                stems.tube(pet, 0.0009f, 4, false);
                leafBlade(leaves, base, L, Nn, len, rng.range(0.12f, 0.22f), rng.range(0.05f, 0.16f));
            }
        }
        // crown: leaves straight from the soil, arching over the rim (not towards the side panel)
        for (int k = 0; k < 12; ++k) {
            float a = (-125.0f + 250.0f * (float(k) + rng.range(0.1f, 0.9f)) / 12.0f) * kDegToRad;
            vec3 out(std::cos(a), 0, std::sin(a));
            float rr = rng.range(0.004f, 0.016f), lift = rng.range(0.03f, 0.07f);
            vec3 s0 = P + vec3(rr * out.x, 0.092f, rr * out.z);
            vec3 tip = s0 + out * rng.range(0.035f, 0.055f) + vec3(0, lift, 0);
            std::vector<vec3> pet = smoothPath({s0, s0 + vec3(0, lift * 0.7f, 0) + out * 0.01f, tip}, 3);
            stems.tube(pet, 0.0012f, 4, false);
            vec3 L = normalize(out * 0.9f + vec3(0, rng.range(-0.25f, 0.2f), 0));
            vec3 Nn = normalize(vec3(0, 1, 0) + out * 0.6f + vec3(0, 0, 0.3f));
            leafBlade(leaves, tip, L, Nn, rng.range(0.056f, 0.080f), rng.range(0.04f, 0.08f), rng.range(0.08f, 0.2f));
        }
        B[S_LEAF].append(leaves);
        B[S_LEAF].append(stems);
    }

    // ---- oak photo frame with an abstract print, on its easel (shelf 3) ----
    {
        const float FW = 0.150f, FH = 0.200f, mw = 0.018f, fd = 0.020f;
        mat4 fx = translate({-0.118f, kTop[3], 0.020f}) * rotateY(9.0f * kDegToRad) * rotX(-11.0f) * translate({0, 0, fd * 0.5f});
        woodBox(oak, oakE, {-FW / 2, 0, -fd / 2}, {-FW / 2 + mw, FH, fd / 2}, 0.0016f, 2, 1, {1.62f, 0.12f}, fx);
        woodBox(oak, oakE, {FW / 2 - mw, 0, -fd / 2}, {FW / 2, FH, fd / 2}, 0.0016f, 2, 1, {1.40f, 0.36f}, fx);
        woodBox(oak, oakE, {-FW / 2 + mw - 0.0005f, 0, -fd / 2}, {FW / 2 - mw + 0.0005f, mw, fd / 2}, 0.0016f, 2, 0, {1.55f, 0.27f}, fx);
        woodBox(oak, oakE, {-FW / 2 + mw - 0.0005f, FH - mw, -fd / 2}, {FW / 2 - mw + 0.0005f, FH, fd / 2}, 0.0016f, 2, 0, {1.70f, 0.05f}, fx);
        MeshBuilder t;
        t.quad({-kPhotoQW / 2, FH / 2 - kPhotoQH / 2, fd / 2 - 0.004f}, {kPhotoQW, 0, 0}, {0, kPhotoQH, 0});
        for (auto& v : t.vertices) {
            v.u = (v.u + kPhotoOff) * kK;
            v.v = (v.v + kPhotoOff) * kK;
        }
        appendXf(B[S_PHOTO], t, fx);
        t.roundedBox({-FW / 2 + 0.008f, 0.008f, -fd / 2 - 0.0025f}, {FW / 2 - 0.008f, FH - 0.008f, -fd / 2 + 0.0005f}, 0.0006f, 1);
        t.transform(fx);
        // easel strut, hinged near the top of the back, foot on the shelf
        vec3 hinge = transformPoint(fx, vec3(0, FH * 0.62f, -fd / 2 - 0.0025f));
        vec3 back = transformPoint(fx, vec3(0, 0, -1.0f)) - transformPoint(fx, vec3(0, 0, 0));
        back.y = 0;
        back = normalize(back);
        vec3 foot = vec3(hinge.x, kTop[3], hinge.z) + back * ((hinge.y - kTop[3]) * 0.42f);
        vec3 ax = normalize(foot - hinge), side = normalize(cross(ax, back)), nz = normalize(cross(side, ax));
        float sl = length(foot - hinge);
        MeshBuilder st;
        st.roundedBox({-0.010f, 0.0f, -0.0012f}, {0.010f, sl, 0.0012f}, 0.0008f, 1);
        st.transform(cols(side, ax, nz, hinge));
        t.append(st);
        B[S_BOARD].append(t);
    }

    // ---- stoneware bottle vase (shelf 4) ----
    {
        const vec3 P{0.075f, kTop[4], 0.005f};
        MeshBuilder t;
        t.lathe(P, {{0.0f, 0.0015f}, {0.026f, 0.0015f}, {0.030f, 0.0f}, {0.0338f, 0.0012f}, {0.0352f, 0.006f}, {0.0358f, 0.012f}}, 44, true, false);
        B[S_VASE_FOOT].append(t);
        t = MeshBuilder();
        t.lathe(P, {{0.0356f, 0.0115f}, {0.0368f, 0.0128f}, {0.0420f, 0.022f}, {0.0520f, 0.046f}, {0.0582f, 0.075f},
                    {0.0575f, 0.103f}, {0.0480f, 0.134f}, {0.0320f, 0.162f}, {0.0205f, 0.184f}, {0.0168f, 0.202f},
                    {0.0168f, 0.222f}, {0.0188f, 0.231f}, {0.0196f, 0.2355f}, {0.0180f, 0.2380f}, {0.0142f, 0.2365f},
                    {0.0132f, 0.2250f}},
                44, false, false);
        B[S_VASE].append(t);
    }


    // ---- small details: things a person used and put down ----
    {
        MeshBuilder t;
        // oak plugs over the shelf screws on the outer faces of the sides (end grain,
        // a hair proud, faintly domed)
        for (int sx = -1; sx <= 1; sx += 2)
            for (int s = 1; s < 5; ++s)
                for (float zp : {0.105f, -0.105f}) {
                    t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0050f, 0.0f}, {0.0050f, 0.0003f}, {0.0040f, 0.0006f}, {0.0f, 0.0007f}}, 14, false, true);
                    appendXf(oakE, t, translate({float(sx) * (kW / 2 + 0.0001f), kTop[s] - kShelfT * 0.5f, zp + 0.003f * float(s & 1)}) *
                                          rotZ(float(-sx) * 90.0f));
                }
        // bookend: two countersunk screws through the base plate
        for (float zz : {-0.010f, 0.080f}) {
            t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0026f, 0.0f}, {0.0022f, 0.0005f}, {0.0f, 0.0006f}}, 10, false, true);
            appendXf(B[S_STEEL], t, translate({0.090f, shelfY(1, 0.09f) + 0.0018f, zz}));
        }
        // coaster: cork-coloured hardboard disc with a bevel, on shelf 4 left of the vase
        {
            const vec3 C{0.072f, shelfY(4, 0.072f), 0.104f};
            t.lathe(C, {{0.0f, 0.0f}, {0.044f, 0.0f}, {0.0452f, 0.0012f}, {0.0445f, 0.0042f}, {0.0432f, 0.0048f}, {0.0f, 0.0048f}}, 36, true, false);
            B[S_BOARD].append(t);
            t = MeshBuilder();
            // three coins dropped on it, one leaning on another
            const float cr[3] = {0.0118f, 0.0128f, 0.0105f};
            const vec3 cp[3] = {{-0.010f, 0.0, 0.006f}, {0.012f, 0.0f, -0.004f}, {0.004f, 0.0f, 0.016f}};
            for (int k = 0; k < 3; ++k) {
                t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {cr[k] - 0.0004f, 0.0f}, {cr[k], 0.0004f}, {cr[k], 0.0015f}, {cr[k] - 0.0004f, 0.0019f},
                                    {cr[k] - 0.0012f, 0.0016f}, {0.0f, 0.0017f}}, 24, true, false);
                float tl = k == 2 ? 9.0f : 0.0f;
                appendXf(B[S_BRASS], t, translate(C + cp[k] + vec3(0, 0.0048f + (k == 2 ? 0.0016f : 0.0f), 0)) * rotX(tl) * rotateY(0.7f * float(k)));
            }
        }
        // a key on a split ring, put down next to the coaster
        {
            const vec3 K{0.008f, shelfY(4, 0.008f), 0.130f};
            mat4 kx = translate(K) * rotateY(0.6f);
            std::vector<vec3> ring;
            for (int i = 0; i <= 26; ++i) {
                float a = float(i) / 24.0f * 2.0f * kPi;
                ring.push_back({0.011f * std::cos(a), 0.0011f + 0.0004f * float(i) / 26.0f, 0.011f * std::sin(a)});
            }
            t.tube(ring, 0.0007f, 6, true);
            appendXf(B[S_STEEL], t, kx * translate({-0.011f, 0, 0}));
            t.roundedBox({0.0f, 0.0f, -0.009f}, {0.018f, 0.0022f, 0.009f}, 0.0009f, 2);   // bow
            t.roundedBox({0.017f, 0.0003f, -0.0035f}, {0.050f, 0.0019f, 0.0035f}, 0.0006f, 1);  // blade
            for (int k = 0; k < 4; ++k)
                t.roundedBox({0.024f + 0.006f * float(k), 0.0003f, -0.0058f - 0.0012f * float(k & 1)}, {0.0285f + 0.006f * float(k), 0.0019f, -0.0032f},
                             0.0004f, 1);
            appendXf(B[S_BRASS], t, kx);
            // a small hole in the bow is suggested by the ring passing through it
        }
        // hair tie dropped on the top of the eye-level stack
        if (stackTop4 > 0.0f) {
            std::vector<vec3> c;
            for (int i = 0; i <= 30; ++i) {
                float a = float(i) / 30.0f * 2.0f * kPi;
                float rr = 0.016f + 0.002f * std::sin(a * 3.0f + 0.4f);
                c.push_back({rr * std::cos(a) * 1.15f, 0.0019f + 0.0008f * std::sin(a * 2.0f) + 0.0004f, rr * std::sin(a)});
            }
            t.tube(c, 0.0019f, 8, true);
            appendXf(B[S_CLOTH0 + 6], t, translate({0.255f, stackTop4, 0.060f}) * rotateY(0.4f));
        }
        // pencil and its shavings on the floor-level stack
        {
            const vec3 Pp{0.150f, stackTop0, 0.070f};
            mat4 px = translate(Pp + vec3(0, 0.0036f, 0)) * rotateY(0.35f) * rotZ(-90.0f);
            t.lathe({0, -0.075f, 0}, {{0.0f, 0.0f}, {0.0036f, 0.0f}, {0.0036f, 0.128f}}, 6, true, false);  // hex body
            appendXf(B[S_PRINT0 + 6], t, px);
            t.lathe({0, 0.053f, 0}, {{0.0036f, 0.0f}, {0.0012f, 0.017f}, {0.0f, 0.0195f}}, 12, false, false);  // sharpened cone
            appendXf(B[S_PRINT0], t, px);
            t.lathe({0, -0.075f, 0}, {{0.0f, -0.012f}, {0.0036f, -0.011f}, {0.0038f, -0.008f}, {0.0038f, 0.001f}}, 12, true, false);  // ferrule
            appendXf(B[S_BRASS], t, px);
            t.lathe({0, -0.087f, 0}, {{0.0f, -0.007f}, {0.0030f, -0.0065f}, {0.0034f, -0.004f}, {0.0034f, 0.0f}}, 12, true, false);  // eraser
            appendXf(B[S_PRINT0 + 1], t, px);
            // two curled shavings next to it
            for (int k = 0; k < 2; ++k) {
                float rr = 0.0055f - 0.0012f * float(k);
                t.sheet(8, 2, [&](float s, float v) {
                    float a = s * 1.6f * kPi;
                    float rad = rr * (1.0f - 0.35f * s);
                    return vec3(rad * std::cos(a), 0.0005f + v * 0.0028f * (1.0f - 0.5f * s), rad * std::sin(a));
                });
                appendXf(B[S_PRINT0], t, translate(Pp + vec3(-0.050f + 0.014f * float(k), 0, 0.040f - 0.010f * float(k))) * rotateY(1.3f * float(k)));
            }
        }
        // a folded note on the shelf-2 stack, one corner lifted
        {
            t.sheet(6, 4, [&](float s, float v) {
                float x = (s - 0.5f) * 0.105f, z = (v - 0.5f) * 0.074f;
                float fold = 0.0012f * std::exp(-x * x / 0.00004f);
                float lift = 0.006f * std::pow(std::fmax(0.0f, s + v - 1.4f) / 0.6f, 2.0f);
                return vec3(x, 0.0006f + fold + lift, z);
            });
            appendXf(B[S_PAPER], t, translate({0.090f, stackTop2, 0.055f}) * rotateY(-0.25f));
        }
        // a fallen heart leaf and soil crumbs in front of the pot (shelf 3)
        {
            MeshBuilder lf;
            leafBlade(lf, {-0.185f, kTop[3] + 0.0012f, 0.105f}, normalize(vec3(0.6f, 0.0f, 0.8f)), {0, 1, 0}, 0.050f, 0.06f, -0.04f);
            B[S_LEAF].append(lf);
            for (int k = 0; k < 7; ++k) {
                float r0 = 0.0012f + 0.0012f * rng.uniform();
                t.sphere({-0.215f + rng.range(-0.02f, 0.02f), kTop[3] + r0 * 0.5f, 0.100f + rng.range(-0.012f, 0.022f)}, r0, 6, 4);
                B[S_SOIL].append(t);
                t = MeshBuilder();
            }
        }
        // the slate box carries a paper tag on a cotton string tied to its pull
        {
            const float cx = 0.280f, zf = kShelfFront - 0.013f;
            float py = kTop[1] + (0.170f - 0.046f) * 0.55f;
            std::vector<vec3> str = {{cx + 0.012f, py - 0.0005f, zf + 0.0075f}, {cx + 0.014f, py - 0.012f, zf + 0.0080f},
                                     {cx + 0.019f, py - 0.026f, zf + 0.0060f}, {cx + 0.022f, py - 0.034f, zf + 0.0050f}};
            t.tube(smoothPath(str, 4), 0.0005f, 5, false);
            B[S_PRINT7].append(t);
            t = MeshBuilder();
            t.roundedBox({-0.012f, -0.032f, 0.0f}, {0.012f, 0.0f, 0.0004f}, 0.0002f, 1);
            appendXf(B[S_PRINT0], t, translate({cx + 0.022f, py - 0.032f, zf + 0.0048f}) * rotZ(8.0f) * rotX(-6.0f));
        }
        // a ribbon bookmark tail hanging from the stack on shelf 2
        {
            t.sheet(2, 8, [&](float s, float v) {
                return vec3(-0.0015f + 0.003f * s, -v * 0.055f, 0.002f * std::sin(v * 2.2f) + 0.004f * v * v);
            });
            appendXf(B[S_CLOTH0 + 2], t, translate({0.070f, stackTop2 - 0.004f, kShelfFront - 0.004f}));
        }
        // phone charging cable: plug on shelf 4, cable dropping behind the books
        {
            std::vector<vec3> c = {{0.150f, kTop[4] + 0.0022f, 0.100f}, {0.160f, kTop[4] + 0.0022f, 0.070f}, {0.140f, kTop[4] + 0.0025f, 0.030f},
                                   {0.170f, kTop[4] + 0.0022f, -0.020f}, {0.165f, kTop[4] + 0.0022f, -0.090f}, {0.168f, kTop[4] - 0.004f, -0.138f},
                                   {0.170f, kTop[4] - 0.08f, -0.147f}};
            t.tube(smoothPath(c, 6), 0.0019f, 7, false);
            t.roundedBox({0.1458f, kTop[4], 0.100f}, {0.1542f, kTop[4] + 0.0045f, 0.125f}, 0.0015f, 2);  // plug housing
            t.roundedBox({0.1475f, kTop[4] + 0.0008f, 0.100f - 0.002f}, {0.1525f, kTop[4] + 0.0037f, 0.101f}, 0.0006f, 1);  // strain relief
            B[S_PRINT7].append(t);
            t = MeshBuilder();
            t.roundedBox({0.1475f, kTop[4] + 0.0008f, 0.125f}, {0.1525f, kTop[4] + 0.0037f, 0.133f}, 0.0005f, 1);  // connector shell
            B[S_STEEL].append(t);
            t = MeshBuilder();
        }
    }

    // ---- emit ----
    for (int s = 0; s < S_COUNT; ++s) {
        if (B[size_t(s)].indices.empty()) continue;
        m.b.append(B[size_t(s)]);
        m.emit(mat[size_t(s)], twoSided[size_t(s)]);
    }
}
