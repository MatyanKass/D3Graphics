// Children's play rug, 2.30 x 1.60 m, 8 mm pile: green grass, black roads with white
// dashes and zebra crossings, a roundabout with a medallion, ponds with ducks, small
// houses with red roofs, cars, yellow trees. The whole artwork is drawn procedurally into
// ONE texture (own layout, no copied product); the pile is a fuzzy roughness/normal map
// and the outline is slightly wavy with a rolled-over edge.
#include "model.h"

#include <algorithm>
#include <mutex>

namespace {
using namespace showcase;

constexpr float RW = 2.30f, RH = 1.60f, kThick = 0.008f;

struct Img {
    std::vector<vec4> col;
    std::vector<float> h;
};

uint32_t ihash(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float f01(int x, int y, uint32_t s) { return float(ihash(x, y, s) & 0xFFFFFF) / 16777215.0f; }
float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
vec3 mix3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }
// coverage of a shape with signed distance d (negative inside), edge softness w
float cov(float d, float w = 0.0018f) { return 1.0f - sstep(-w, w, d); }

float sdBox(vec2 p, vec2 c, vec2 hs) {
    float dx = std::abs(p.x - c.x) - hs.x, dy = std::abs(p.y - c.y) - hs.y;
    return std::sqrt(std::max(dx, 0.0f) * std::max(dx, 0.0f) + std::max(dy, 0.0f) * std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f);
}
float sdRBox(vec2 p, vec2 c, vec2 hs, float r) { return sdBox(p, c, vec2(hs.x - r, hs.y - r)) - r; }
float sdCircle(vec2 p, vec2 c, float r) { return std::sqrt((p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y)) - r; }
float sdEllipse(vec2 p, vec2 c, float rx, float ry, float rot) {
    float cs = std::cos(rot), sn = std::sin(rot);
    float dx = p.x - c.x, dy = p.y - c.y;
    float x = (dx * cs + dy * sn) / rx, y = (-dx * sn + dy * cs) / ry;
    return (std::sqrt(x * x + y * y) - 1.0f) * std::min(rx, ry);
}

// ---- layout (rug-local metres, origin at a corner) -------------------------------
const vec2 kCenter{1.15f, 0.80f};
const vec2 kRingHalf{0.80f, 0.50f};
constexpr float kRingR = 0.26f, kRingW = 0.16f, kMainW = 0.18f, kRoundR = 0.215f, kIsland = 0.095f;

float ringSd(vec2 p) { return sdRBox(p, kCenter, kRingHalf, kRingR); }
// negative inside any road
float roadSd(vec2 p) {
    float d = std::abs(ringSd(p)) - kRingW * 0.5f;
    d = std::min(d, std::abs(p.x - kCenter.x) - kMainW * 0.5f);
    d = std::min(d, std::abs(p.y - kCenter.y) - kMainW * 0.5f);
    d = std::min(d, sdCircle(p, kCenter, kRoundR));
    return d;
}

struct Pond { vec2 c; float rx, ry, rot; };
const Pond kPonds[] = {{{0.74f, 1.04f}, 0.15f, 0.075f, 0.35f}, {{0.56f, 0.93f}, 0.085f, 0.06f, -0.5f},
                       {{1.62f, 0.50f}, 0.12f, 0.07f, 0.2f}};
float pondSd(vec2 p) {
    float d = 1e9f;
    for (const Pond& q : kPonds) {
        float warp = 0.012f * (noise2(p.x * 22.0f, p.y * 22.0f, 7) - 0.5f) * 2.0f;
        d = std::min(d, sdEllipse(p, q.c, q.rx, q.ry, q.rot) + warp);
    }
    return d;
}

struct House { vec2 c; float s; };   // c = base centre, s = scale
const House kHouses[] = {{{1.56f, 1.06f}, 1.25f}, {{1.74f, 0.96f}, 0.85f}, {{0.64f, 0.50f}, 1.05f}, {{0.88f, 0.44f}, 0.8f},
                         {{1.40f, 0.46f}, 0.95f}, {{0.18f, 1.34f}, 1.0f}, {{2.12f, 0.28f}, 1.1f}, {{0.20f, 0.52f}, 0.9f},
                         {{2.10f, 1.18f}, 1.0f}, {{0.95f, 1.40f}, 0.8f}};

struct Car { vec2 c; bool horiz; vec3 col; };
const Car kCars[] = {{{0.70f, 0.755f}, true, vec3(0.8f, 0.08f, 0.06f)}, {{0.50f, 0.845f}, true, vec3(0.85f, 0.85f, 0.82f)},
                     {{1.15f + 0.04f, 1.12f}, false, vec3(0.85f, 0.45f, 0.08f)}, {{1.15f - 0.04f, 0.46f}, false, vec3(0.12f, 0.25f, 0.7f)},
                     {{1.85f, 0.845f}, true, vec3(0.8f, 0.08f, 0.06f)}, {{0.35f + 0.0f, 0.66f}, false, vec3(0.9f, 0.8f, 0.1f)},
                     {{1.60f, 0.30f}, true, vec3(0.1f, 0.5f, 0.3f)}};

struct Tree { vec2 c; float s; uint32_t id; };
std::vector<Tree> makeTrees() {
    std::vector<Tree> t;
    const float cell = 0.125f;
    for (int j = 0; j * cell < RH; ++j)
        for (int i = 0; i * cell < RW; ++i) {
            uint32_t id = ihash(i, j, 303);
            if ((id & 0xFF) > 190) continue;
            vec2 p{(i + 0.15f + 0.7f * f01(i, j, 31)) * cell, (j + 0.15f + 0.7f * f01(i, j, 32)) * cell};
            float s = 0.8f + 0.5f * f01(i, j, 33);
            if (p.x < 0.12f || p.x > RW - 0.12f || p.y < 0.12f || p.y > RH - 0.12f) continue;
            if (roadSd(p) < 0.045f * s) continue;
            if (pondSd(p) < 0.03f) continue;
            bool bad = false;
            for (const House& h : kHouses)
                if (std::abs(p.x - h.c.x) < 0.14f * h.s * 1.3f + 0.04f && p.y > h.c.y - 0.05f && p.y < h.c.y + 0.16f * h.s * 1.3f + 0.04f) bad = true;
            if (bad) continue;
            t.push_back({p, s, id});
        }
    return t;
}

// Draws a lobed cloud-like tree; returns coverage, sets inner shade in `shade` (0..1).
float treeCov(vec2 p, const Tree& t, float& shade, float& outline) {
    float d = 1e9f;
    const int n = 7;
    float R = 0.034f * t.s;
    for (int k = 0; k < n; ++k) {
        float a = 6.28318f * k / n + float(t.id & 7);
        float rr = R * (0.85f + 0.3f * f01(int(t.id & 255), k, 5));
        d = std::min(d, sdCircle(p, {t.c.x + std::cos(a) * R * 1.05f, t.c.y + std::sin(a) * R * 1.05f}, rr));
    }
    d = std::min(d, sdCircle(p, t.c, R * 1.15f));
    float c = cov(d);
    outline = cov(d + 0.004f) - cov(d + 0.0001f) ;
    outline = (1 - sstep(0.0f, 0.0042f, -d)) * c;
    // highlight lobe offset up-left
    float dh = sdCircle(p, {t.c.x - R * 0.35f, t.c.y + R * 0.35f}, R * 0.75f);
    shade = cov(dh);
    return c;
}

float houseCov(vec2 p, const House& h, vec3& col) {
    // local coords, house scale
    float s = h.s * 1.3f;
    vec2 q{(p.x - h.c.x) / s, (p.y - h.c.y) / s};
    // walls
    float wall = sdBox(q, {0.0f, 0.045f}, {0.058f, 0.045f});
    // roof: trapezoid-ish triangle  y from 0.09 to 0.145
    float ry = (q.y - 0.09f) / 0.055f;
    float roof = std::max(std::abs(q.x) - 0.075f * (1.0f - 0.55f * ry), std::max(-ry, ry - 1.0f) * 0.02f);
    float cw = cov(wall * s), cr = cov(roof * s);
    col = srgb(235, 228, 205);
    if (cr > 0.01f) col = mix3(col, srgb(196, 36, 30), cr);
    // windows and door
    float win = std::min(sdBox(q, {-0.032f, 0.062f}, {0.014f, 0.014f}), sdBox(q, {0.032f, 0.062f}, {0.014f, 0.014f}));
    float win2 = std::min(sdBox(q, {-0.032f, 0.022f}, {0.014f, 0.014f}), sdBox(q, {0.032f, 0.022f}, {0.014f, 0.014f}));
    float door = sdBox(q, {0.0f, 0.020f}, {0.012f, 0.02f});
    if (cw > 0.5f) {
        col = mix3(col, srgb(96, 130, 170), cov(std::min(win, win2) * s, 0.001f));
        col = mix3(col, srgb(110, 70, 40), cov(door * s, 0.001f));
    }
    // dark outline
    float out = std::min(wall, roof);
    col = mix3(col, srgb(50, 30, 28), (1 - sstep(0.0f, 0.003f, -out * s)) * std::max(cw, cr));
    return std::max(cw, cr);
}

float roadDash(float s) { return (std::fmod(std::abs(s), 0.075f) < 0.040f) ? 1.0f : 0.0f; }

Img* buildImg() {
    static Img img;
    static std::once_flag once;
    std::call_once(once, [] {
        const int S = int(d3::gfx::kTextureSize);
        img.col.assign(size_t(S) * S, vec4(0, 0, 0, 0.9f));
        img.h.assign(size_t(S) * S, 0.5f);
        std::vector<Tree> trees = makeTrees();
        const vec3 grassA = srgb(104, 140, 66), grassB = srgb(78, 116, 52), road = srgb(26, 26, 28), white = srgb(224, 224, 214);
        const vec3 yellow = srgb(214, 178, 62), yellowD = srgb(96, 64, 22), yellowL = srgb(228, 198, 84);
        const vec3 water = srgb(112, 140, 168), waterL = srgb(160, 190, 214);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                float u = (x + 0.5f) / S, v = (y + 0.5f) / S;
                vec2 p{u * RW, v * RH};
                const vec2 p0 = p;
                // tufted-carpet look: boundaries between colours are ragged (yarn bleeds a few mm)
                p.x += 0.0065f * (fbm2(p0.x * 90.0f, p0.y * 90.0f, 801, 3) - 0.5f);
                p.y += 0.0065f * (fbm2(p0.x * 90.0f + 17.0f, p0.y * 90.0f + 5.0f, 802, 3) - 0.5f);
                // ---- grass
                float gn = fbm2(p.x * 18.0f, p.y * 18.0f, 101, 4);
                float streak = fbm2(p.x * 60.0f, p.y * 8.0f, 102, 3);
                vec3 c = mix3(grassA, grassB, sstep(0.35f, 0.7f, gn)) * (0.9f + 0.2f * streak);
                float hgt = 0.55f;
                float rough = 0.93f;
                // red flowers
                {
                    int ci = int(std::floor(p.x / 0.06f)), cj = int(std::floor(p.y / 0.06f));
                    if (f01(ci, cj, 404) < 0.12f) {
                        vec2 fc{(ci + 0.2f + 0.6f * f01(ci, cj, 405)) * 0.06f, (cj + 0.2f + 0.6f * f01(ci, cj, 406)) * 0.06f};
                        float fd = cov(sdCircle(p, fc, 0.006f), 0.001f);
                        c = mix3(c, srgb(190, 40, 40), fd);
                    }
                }
                // ---- ponds
                float pd = pondSd(p);
                if (pd < 0.01f) {
                    float pc = cov(pd);
                    vec3 wc = mix3(water, waterL, sstep(-0.05f, -0.005f, -pd) * 0.0f + 0.4f * fbm2(p.x * 30.0f, p.y * 30.0f, 111, 3));
                    wc = mix3(wc, srgb(60, 78, 104), (1 - sstep(0.0f, 0.005f, -pd)) * 0.9f);  // dark rim
                    c = mix3(c, wc, pc);
                    hgt = 0.55f - 0.15f * pc;
                    // ducks
                    for (int k = 0; k < 6; ++k) {
                        vec2 dc{kPonds[k % 3].c.x + (f01(k, 1, 55) - 0.5f) * kPonds[k % 3].rx, kPonds[k % 3].c.y + (f01(k, 2, 55) - 0.5f) * kPonds[k % 3].ry};
                        float dd = sdEllipse(p, dc, 0.012f, 0.007f, 0.4f * k);
                        c = mix3(c, srgb(240, 240, 230), cov(dd, 0.0012f) * pc);
                        c = mix3(c, srgb(240, 160, 40), cov(sdCircle(p, {dc.x + 0.012f, dc.y + 0.004f}, 0.003f), 0.001f) * pc);
                    }
                }
                // ---- roads
                float rd = roadSd(p);
                if (rd < 0.01f) {
                    float rc = cov(rd);
                    float rn = fbm2(p.x * 40.0f, p.y * 40.0f, 121, 3);
                    c = mix3(c, road * (0.85f + 0.4f * rn), rc);
                    hgt = 0.55f - 0.16f * rc;
                    if (rd < -0.004f) {
                        // markings
                        float mk = 0.0f;
                        float cx = kCenter.x, cy = kCenter.y;
                        float dr = std::sqrt((p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy));
                        float rsd = ringSd(p);
                        bool nearRing = std::abs(rsd) < 0.115f;
                        // horizontal main road
                        if (std::abs(p.y - cy) < 0.0045f && dr > kRoundR + 0.02f && !nearRing) mk = roadDash(p.x);
                        // vertical main road
                        if (std::abs(p.x - cx) < 0.0045f && dr > kRoundR + 0.02f && !nearRing) mk = std::max(mk, roadDash(p.y));
                        // ring road centre line
                        if (std::abs(rsd) < 0.0045f && std::abs(p.x - cx) > 0.12f && std::abs(p.y - cy) > 0.12f) {
                            float qx = std::abs(p.x - cx) - (kRingHalf.x - kRingR), qy = std::abs(p.y - cy) - (kRingHalf.y - kRingR);
                            float s;
                            if (qx > 0 && qy > 0) s = std::atan2(qy, qx) * kRingR + (p.x > cx ? 3.0f : 0.0f) + (p.y > cy ? 1.5f : 0.0f);
                            else if (qx > 0) s = p.y; else s = p.x;
                            mk = std::max(mk, roadDash(s));
                        }
                        // roundabout: ring outline instead of dashes
                        if (std::abs(dr - (kRoundR - 0.03f)) < 0.0028f) mk = 1.0f;
                        // zebra crossings
                        const float zx[2] = {cx - 0.60f, cx + 0.60f}, zy[2] = {cy - 0.34f, cy + 0.34f};
                        for (int k = 0; k < 2; ++k) {
                            if (std::abs(p.x - zx[k]) < 0.035f && std::abs(p.y - cy) < kMainW * 0.5f - 0.01f && !nearRing)
                                if (std::fmod(std::abs(p.y - cy) + 0.1f, 0.036f) < 0.020f) mk = 1.0f;
                            if (std::abs(p.y - zy[k]) < 0.035f && std::abs(p.x - cx) < kMainW * 0.5f - 0.01f && !nearRing)
                                if (std::fmod(std::abs(p.x - cx) + 0.1f, 0.036f) < 0.020f) mk = 1.0f;
                        }
                        // stop lines near the roundabout
                        c = mix3(c, white * (0.9f + 0.1f * rn), mk * cov(rd + 0.004f));
                        hgt += 0.03f * mk;
                    }
                }
                // ---- roundabout island and medallion
                {
                    float dr = std::sqrt((p.x - kCenter.x) * (p.x - kCenter.x) + (p.y - kCenter.y) * (p.y - kCenter.y));
                    float ic = cov(dr - kIsland);
                    c = mix3(c, mix3(grassA, grassB, 0.3f), ic);
                    float md = cov(dr - 0.06f);
                    c = mix3(c, srgb(236, 224, 190), md);
                    c = mix3(c, srgb(60, 40, 30), md * (1 - sstep(0.0f, 0.004f, 0.06f - dr)));
                    // little figure
                    c = mix3(c, srgb(220, 140, 40), cov(sdCircle(p, {kCenter.x, kCenter.y + 0.018f}, 0.014f), 0.0012f));
                    c = mix3(c, srgb(200, 90, 40), cov(sdEllipse(p, {kCenter.x, kCenter.y - 0.012f}, 0.026f, 0.014f, 0.0f), 0.0012f));
                    hgt = hgt + 0.1f * ic;
                }
                // ---- parking lot patch (top-right of the ring, outside)
                {
                    float pl = cov(sdBox(p, {1.95f, 1.40f}, {0.20f, 0.10f}));
                    c = mix3(c, road * 1.2f, pl);
                    if (pl > 0.5f) {
                        float lines = (std::fmod(p.x - 1.75f + 0.1f, 0.06f) < 0.004f && p.y > 1.31f && p.y < 1.49f) ? 1.0f : 0.0f;
                        c = mix3(c, white, lines);
                    }
                }
                // ---- houses
                for (const House& h : kHouses) {
                    if (std::abs(p.x - h.c.x) > 0.12f * h.s * 1.3f || p.y < h.c.y - 0.01f || p.y > h.c.y + 0.16f * h.s * 1.3f) continue;
                    vec3 hc;
                    float hcv = houseCov(p, h, hc);
                    if (hcv > 0.01f) { c = mix3(c, hc, hcv); hgt = 0.62f; rough = 0.85f; }
                }
                // ---- cars
                for (const Car& k : kCars) {
                    vec2 hs = k.horiz ? vec2(0.034f, 0.017f) : vec2(0.017f, 0.034f);
                    float d = sdRBox(p, k.c, hs, 0.006f);
                    if (d > 0.01f) continue;
                    c = mix3(c, k.col, cov(d, 0.0012f));
                    vec2 hw = k.horiz ? vec2(0.012f, 0.011f) : vec2(0.011f, 0.012f);
                    c = mix3(c, srgb(30, 36, 44), cov(sdRBox(p, k.c, hw, 0.004f), 0.001f) * 0.9f);
                    hgt = std::max(hgt, 0.62f * cov(d));
                }
                // ---- trees (raised, yellow)
                for (const Tree& t : trees) {
                    if (std::abs(p.x - t.c.x) > 0.095f || std::abs(p.y - t.c.y) > 0.095f) continue;
                    float shade, outl;
                    float tc = treeCov(p, t, shade, outl);
                    if (tc < 0.01f) continue;
                    vec3 tcol = mix3(yellow, yellowL, shade * 0.6f);
                    float fl = fbm2(p.x * 80.0f, p.y * 80.0f, 141, 2);
                    tcol = tcol * (0.92f + 0.14f * fl);
                    tcol = mix3(tcol, yellowD, outl * 0.9f);
                    c = mix3(c, tcol, tc);
                    hgt = 0.55f + 0.15f * tc * (1 - outl * 0.6f);
                }
                // ---- black border band
                float e = std::min(std::min(p.x, RW - p.x), std::min(p.y, RH - p.y));
                float bc = 1.0f - sstep(0.040f, 0.046f, e);
                c = mix3(c, road * 0.9f, bc);
                hgt = hgt * (1 - bc) + 0.46f * bc;
                // ---- pile: per-texel fuzz, brushed lie of the yarn, tuft tips and dark gaps between tufts
                float tuft = f01(x, y, 777);
                float tuft2 = f01(x / 2, y / 2, 778);
                float fuzz = 0.5f * tuft + 0.5f * tuft2;
                float lie = fbm2(p0.x * 260.0f, p0.y * 22.0f, 779, 2);                       // streaks along the pile direction
                c = c * (0.84f + 0.30f * fuzz) * (0.93f + 0.14f * lie);
                float tip = f01(x, y, 780);
                if (tip > 0.94f) c = c * 1.22f + vec3(0.006f);
                else if (tip < 0.05f) c = c * 0.70f;
                // soft large-scale tone: foot traffic and dust
                c = c * (0.93f + 0.14f * fbm2(p0.x * 2.5f, p0.y * 2.5f, 810, 3));
                float dust = sstep(0.68f, 0.82f, fbm2(p0.x * 7.0f, p0.y * 7.0f, 811, 4));
                c = mix3(c, mix3(c, vec3(0.20f, 0.17f, 0.12f), 0.4f), dust * 0.25f);
                hgt += 0.30f * (fuzz - 0.5f) + 0.08f * (lie - 0.5f);
                rough = 0.90f + 0.09f * tuft;
                size_t i = size_t(y) * S + x;
                img.col[i] = vec4(c.x, c.y, c.z, rough);
                img.h[i] = hgt;
            }
    });
    return &img;
}

float waveEdge(float coord, uint32_t seed) { return 0.0055f * (noise2(coord * 5.5f, 3.0f, seed) - 0.5f) * 2.0f + 0.0025f * (noise2(coord * 17.0f, 8.0f, seed + 1) - 0.5f) * 2.0f; }
}  // namespace

D3_MODEL(play_rug, "Children's play rug with a town and roads", 2.30f, 0.012f, 1.60f) {
    using namespace showcase;
    Material rk;
    rk.name = "play_rug/art";
    rk.albedo = vec3(1.0f);
    rk.albedoTexture = m.texture(
        "play_rug/art",
        [](float u, float v) {
            Img* im = buildImg();
            int S = int(d3::gfx::kTextureSize);
            return im->col[size_t(std::min(S - 1, int(v * S))) * S + size_t(std::min(S - 1, int(u * S)))];
        },
        [](float u, float v) {
            Img* im = buildImg();
            int S = int(d3::gfx::kTextureSize);
            return im->h[size_t(std::min(S - 1, int(v * S))) * S + size_t(std::min(S - 1, int(u * S)))];
        },
        0.85f);
    rk.normalTexture = rk.albedoTexture;
    rk.uvScaleU = 1.0f / RW;
    rk.uvScaleV = 1.0f / RH;
    uint32_t art = m.material(rk);
    Material sk;
    sk.name = "play_rug/side";
    sk.albedo = srgb(20, 20, 20);
    sk.roughness = 0.95f;
    uint32_t side = m.material(sk);

    // top surface: x along the rug length, rows towards -Z so the normal points up
    const float hx = RW * 0.5f, hz = RH * 0.5f;
    const float roll = 0.012f;
    auto edgeInset = [&](float s, float t, float& x, float& z) {
        const float x0 = -hx + RW * s, z0 = hz - RH * t;
        // wavy outline: each edge's offset fades out towards the interior (no seam in the middle of the rug)
        auto fade = [](float d) { return 1.0f - sstep(0.0f, 0.05f, d); };
        x = x0 + waveEdge(z0, 11) * fade(RW * s) - waveEdge(z0, 13) * fade(RW * (1.0f - s));
        z = z0 - waveEdge(x0, 17) * fade(RH * t) + waveEdge(x0, 19) * fade(RH * (1.0f - t));
    };
    m.b.sheet(144, 100, [&](float s, float t) {
        float x, z;
        edgeInset(s, t, x, z);
        float de = std::min(std::min(x + hx, hx - x), std::min(z + hz, hz - z));
        float k = 1.0f - sstep(0.0f, roll, de);                       // 1 at the very edge
        float curl = 0.0035f * noise2(x * 2.0f + 5.0f, z * 2.0f, 29);   // pile is not perfectly flat
        float y = (kThick - 0.0028f * k * k) + curl * 0.6f;
        return vec3(x, y, z);
    });
    m.emit(art);
    // rolled side wall (perimeter ring), dark pile
    {
        const int N = 240;
        m.b.sheet(N, 3, [&](float s, float t) {
            // walk around the rectangle: bottom (z=+hz) left->right, right, top, left
            float per = 2 * (RW + RH), d = s * per;
            float sx, st;
            if (d < RW) { sx = d / RW; st = 1.0f; }
            else if (d < RW + RH) { sx = 1.0f; st = 1.0f - (d - RW) / RH; }
            else if (d < 2 * RW + RH) { sx = 1.0f - (d - RW - RH) / RW; st = 0.0f; }
            else { sx = 0.0f; st = (d - 2 * RW - RH) / RH; }
            float x, z;
            edgeInset(sx, st, x, z);
            float y = (kThick - 0.0028f) * (1.0f - t);
            return vec3(x, y, z);
        });
        m.emit(side, true);
    }
    // Real strands near the camera (detail radius): rooted just under the top surface,
    // coloured from the same art texture. Sheet UVs are metric: u = x + hx, v = hz - z.
    d3::gfx::PileSurface p;
    p.placement = translate({0.0f, kThick - 0.0035f, 0.0f});
    p.sizeX = RW - 0.03f;
    p.sizeZ = RH - 0.03f;
    p.material = art;
    p.uvU = vec3(1.0f, 0.0f, hx);
    p.uvV = vec3(0.0f, -1.0f, hz);
    p.height = 0.0065f;
    p.strandWidth = 0.0008f;
    p.density = 70000.0f;
    p.lean = 0.22f;
    m.pile(p);
}
