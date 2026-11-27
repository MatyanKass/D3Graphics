// Laminated political-style world map poster, 1.90 x 1.25 m, glued to the door wall.
// The artwork is generated procedurally (noise continents, Voronoi countries, no real
// text, no copied geography): white margin, ocean with shelf shading, flag strip and
// legend box along the bottom, title block top-left. Glossy laminate: low roughness on
// the printed ocean, slightly higher on land and ink.
#include "model.h"

#include <algorithm>
#include <mutex>

namespace {
using namespace showcase;

constexpr float PW = 1.90f, PH = 1.25f;

struct Img {
    std::vector<vec4> col;   // linear rgb + roughness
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

struct Vor { float d1, d2; int ix, iy, jx, jy; vec2 p1; };
Vor voronoi(float x, float y, float cs, uint32_t seed) {
    float px = x / cs, py = y / cs;
    int cx = int(std::floor(px)), cy = int(std::floor(py));
    Vor r{1e9f, 1e9f, 0, 0, 0, 0, {0, 0}};
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            int gx = cx + i, gy = cy + j;
            float fx = gx + 0.1f + 0.8f * f01(gx, gy, seed), fy = gy + 0.1f + 0.8f * f01(gx, gy, seed + 7);
            float d = std::sqrt((fx - px) * (fx - px) + (fy - py) * (fy - py)) * cs;
            if (d < r.d1) {
                r.d2 = r.d1; r.jx = r.ix; r.jy = r.iy;
                r.d1 = d; r.ix = gx; r.iy = gy; r.p1 = {fx * cs, fy * cs};
            } else if (d < r.d2) {
                r.d2 = d; r.jx = gx; r.jy = gy;
            }
        }
    return r;
}

// Country id of a fine cell: most fine cells are merged into a larger coarse cell.
uint32_t regionOf(int gx, int gy) {
    const float cs = 0.075f;
    if (f01(gx, gy, 91) < 0.42f) return ihash(gx, gy, 5);   // small country of its own
    float fx = (gx + 0.5f) * cs, fy = (gy + 0.5f) * cs;
    Vor c = voronoi(fx, fy, 0.165f, 33);
    return ihash(c.ix, c.iy, 17) | 1u;
}

// Land field in [0,1]: > kThr is land. (nx, ny) normalised map coordinates 0..1, ny down.
constexpr float kThr = 0.405f;
float landField(float mx, float my) {
    float nx = mx / (PW - 0.06f), ny = my / (PH - 0.06f);
    // domain warp for ragged coastlines
    float wx = nx + 0.045f * (fbm2(nx * 6.0f, ny * 6.0f, 11, 4) - 0.5f) * 2.0f;
    float wy = ny + 0.045f * (fbm2(nx * 6.0f + 9.0f, ny * 6.0f + 4.0f, 12, 4) - 0.5f) * 2.0f;
    struct B { float x, y, rx, ry, a; };
    static const B bl[] = {
        {0.21f, 0.30f, 0.13f, 0.17f, 1.00f},  // northern west continent
        {0.17f, 0.17f, 0.10f, 0.07f, 0.80f},
        {0.25f, 0.46f, 0.045f, 0.08f, 0.95f},  // isthmus
        {0.31f, 0.69f, 0.065f, 0.19f, 1.00f},  // southern west continent
        {0.50f, 0.28f, 0.07f, 0.09f, 0.95f},   // small western peninsula group
        {0.53f, 0.58f, 0.085f, 0.20f, 1.00f},  // southern middle continent
        {0.70f, 0.27f, 0.30f, 0.21f, 1.00f},   // big eastern mass
        {0.62f, 0.33f, 0.12f, 0.12f, 1.00f},
        {0.88f, 0.20f, 0.07f, 0.10f, 0.95f},
        {0.76f, 0.43f, 0.08f, 0.10f, 0.9f},
        {0.85f, 0.74f, 0.075f, 0.075f, 1.00f}, // southern island continent
        {0.50f, 0.07f, 0.10f, 0.04f, 0.9f},    // northern island
        {0.5f, 0.935f, 0.62f, 0.032f, 1.00f},  // polar strip
    };
    float best = 0;
    for (const B& b : bl) {
        float dx = (wx - b.x) / b.rx, dy = (wy - b.y) / b.ry;
        float g = b.a * std::exp(-(dx * dx + dy * dy) * 1.1f);
        best = std::max(best, g);
    }
    float det = fbm2(nx * 14.0f, ny * 14.0f, 21, 5) - 0.5f;
    float isl = fbm2(nx * 9.0f, ny * 9.0f, 25, 3);
    float det2 = fbm2(nx * 38.0f, ny * 38.0f, 23, 4) - 0.5f;
    float f = best * 1.0f + det * 0.38f + det2 * 0.12f;
    f = std::max(f, (isl - 0.70f) * 2.2f + 0.2f);  // scattered islands
    return f;
}

Img* buildImg() {
    static Img img;
    static std::once_flag once;
    std::call_once(once, [] {
        const int S = int(d3::gfx::kTextureSize);
        img.col.assign(size_t(S) * S, vec4(0, 0, 0, 0.5f));
        img.h.assign(size_t(S) * S, 0.5f);
        const vec3 marginC = srgb(236, 238, 238), frameC = srgb(40, 85, 150);
        const vec3 pal[] = {srgb(240, 160, 110), srgb(242, 214, 104), srgb(150, 198, 112), srgb(228, 140, 168),
                            srgb(190, 156, 212), srgb(216, 186, 134), srgb(108, 184, 152), srgb(246, 178, 92)};
        const float M = 0.0105f;    // outer blue band + white keyline end here
        const float FR = 0.0020f;   // thin blue keyline around the map area
        auto flagColor = [&](uint32_t h, int k) {
            const vec3 fc[] = {srgb(200, 40, 40), srgb(240, 240, 240), srgb(30, 70, 160), srgb(240, 200, 40),
                               srgb(40, 140, 70), srgb(20, 20, 30), srgb(240, 130, 30)};
            return fc[(h >> (k * 4)) % 7];
        };
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                float u = (x + 0.5f) / S, v = (y + 0.5f) / S;
                float mx = u * PW, my = (1.0f - v) * PH;   // metres from left/top
                float px = 1.0f / S * PW;                   // pixel size, x
                vec3 c = marginC; float rough = 0.22f; float hh = 0.5f;
                float ex = std::min(mx, PW - mx), ey = std::min(my, PH - my);
                float e = std::min(ex, ey);
                if (e < M + FR) {
                    float band = 1 - sstep(0.0065f - px, 0.0065f, e);           // outer blue band
                    float line = sstep(M - px, M, e) * (1 - sstep(M + FR - px, M + FR, e));   // inner keyline
                    c = mix3(marginC, frameC, std::max(band, line));
                    c = c * (0.97f + 0.05f * fbm2(mx * 40, my * 40, 3, 2));
                } else {
                    float lx = mx - (M + FR), ly = my - (M + FR);  // map-local metres
                    float ah = PH - 2 * (M + FR);
                    float L = landField(lx, ly);
                    float land = sstep(kThr - 0.006f, kThr + 0.006f, L);
                    // ocean
                    float depth = clampf((kThr - L) * 2.4f, 0.0f, 1.0f);
                    float sw = fbm2(lx * 9.0f, ly * 9.0f, 41, 4);
                    vec3 shelf = srgb(196, 230, 246), mid = srgb(150, 204, 238), deep = srgb(104, 166, 222);
                    vec3 oc = mix3(shelf, mid, sstep(0.02f, 0.28f, depth));
                    oc = mix3(oc, deep, sstep(0.25f, 0.8f, depth));
                    oc = oc * (0.96f + 0.08f * sw);
                    // pale swells / haze streaks and darker trenches, like printed bathymetry
                    float haze = sstep(0.60f, 0.82f, fbm2(lx * 5.0f + 2.0f * sw, ly * 11.0f, 44, 4));
                    oc = mix3(oc, srgb(206, 232, 246), haze * 0.38f * (1.0f - 0.5f * depth));
                    float trench = 1 - sstep(0.0f, 0.02f, std::abs(fbm2(lx * 4.0f, ly * 4.0f, 45, 3) - 0.52f));
                    oc = oc * (1.0f - 0.16f * trench * depth);
                    float ridge = std::abs(fbm2(lx * 3.0f, ly * 3.0f, 43, 3) - 0.5f);
                    oc = oc * (1.0f + 0.10f * (1 - sstep(0.0f, 0.05f, ridge)) * depth);
                    // land with countries
                    Vor vo = voronoi(lx, ly, 0.075f, 29);
                    uint32_t r1 = regionOf(vo.ix, vo.iy), r2 = regionOf(vo.jx, vo.jy);
                    vec3 lc = pal[r1 % 8];
                    float lv = f01(int(r1 & 0xFFFF), 3, 4);
                    lc = lc * (0.95f + 0.2f * lv);
                    lc = lc * (0.97f + 0.05f * fbm2(lx * 30, ly * 30, 51, 3));
                    // altitude tint: darker green-brown in the interior of masses
                    float alt = clampf((L - kThr) * 3.0f, 0.0f, 1.0f);
                    float rel = fbm2(lx * 22.0f, ly * 22.0f, 61, 4);
                    lc = mix3(lc, lc * vec3(0.78f, 0.72f, 0.6f), sstep(0.55f, 0.95f, rel * alt * 1.6f) * 0.12f);
                    // hill shading (light from the upper left) on the relief field
                    float relx = fbm2((lx + 0.003f) * 22.0f, (ly + 0.003f) * 22.0f, 61, 4);
                    float shade = clampf((rel - relx) * 5.0f, -0.06f, 0.06f) * (0.4f + alt);
                    lc = lc * (1.0f + shade);
                    {   // printed inks are more saturated than the muddy shaded result
                        float g = (lc.x + lc.y + lc.z) * (1.0f / 3.0f);
                        lc = mix3(vec3(g, g, g), lc, 1.22f);
                    }
                    // minor (provincial) boundaries inside a country, fainter than the borders
                    if (r1 == r2) {
                        Vor v2 = voronoi(lx + 0.31f, ly + 0.17f, 0.032f, 83);
                        float sub = 1 - sstep(0.0004f, 0.0012f, v2.d2 - v2.d1);
                        lc = mix3(lc, lc * 0.62f, sub * 0.5f);
                    }
                    // text-like label dashes (no real lettering)
                    {
                        float dx = lx - (vo.p1.x - 0.010f), dy = ly - (vo.p1.y + 0.0065f);
                        float len = 0.010f + 0.020f * f01(vo.ix, vo.iy, 78);
                        if (f01(vo.ix, vo.iy, 79) < 0.62f && std::abs(dx) < len && std::abs(dy) < 0.0011f)
                            lc = mix3(lc, srgb(62, 46, 52), 0.55f);
                    }
                    // polar ice
                    float polar = sstep(0.855f, 0.875f, ly / ah);
                    lc = mix3(lc, srgb(240, 244, 246), polar);
                    float border = (r1 != r2) ? (1 - sstep(0.0011f, 0.0030f, vo.d2 - vo.d1)) : 0.0f;
                    lc = mix3(lc, srgb(96, 52, 72), border * 0.95f * (1 - polar));
                    // city dots
                    float dot = (f01(vo.ix, vo.iy, 77) < 0.55f) ? (1 - sstep(0.0011f, 0.0019f, vo.d1)) : 0.0f;
                    lc = mix3(lc, srgb(60, 30, 40), dot * land);
                    // coast line: dark thin edge on land side, white surf on water side
                    float coast = 1 - sstep(0.0f, 0.010f, std::abs(L - kThr));
                    lc = mix3(lc, srgb(90, 80, 70), coast * 0.55f);
                    oc = mix3(oc, srgb(210, 236, 246), (1 - sstep(0.0f, 0.016f, kThr - L)) * (1 - land) * 0.55f);
                    c = mix3(oc, lc, land);
                    // graticule
                    float gx = std::abs(std::fmod(lx, 0.19f) - 0.095f), gy = std::abs(std::fmod(ly, 0.1388f) - 0.0694f);
                    float gl = std::max(1 - sstep(0.0004f, 0.0012f, 0.095f - gx), 1 - sstep(0.0004f, 0.0012f, 0.0694f - gy));
                    c = mix3(c, srgb(240, 248, 252), gl * (land > 0.5f ? 0.14f : 0.22f));
                    rough = 0.17f + 0.10f * land + 0.05f * border * land;
                    hh = 0.45f + 0.25f * land + 0.25f * alt * rel + 0.05f * sw - 0.06f * (1 - land) * depth
                         + 0.15f * border * land + 0.08f * coast;
                    // ---- bottom band: legend box + flag strip
                    float bandTop = ah - 0.105f;
                    if (ly > bandTop) {
                        float by = ly - bandTop;
                        vec3 bg = srgb(232, 232, 226);
                        c = bg; rough = 0.2f; hh = 0.45f;
                        // legend box (left)
                        if (lx < 0.36f) {
                            c = srgb(244, 242, 232);
                            if (by < 0.003f || lx < 0.003f || lx > 0.357f) c = frameC;
                            // text-like bars
                            if (lx > 0.12f && lx < 0.35f && by > 0.014f && by < 0.095f) {
                                int row = int((by - 0.014f) / 0.0125f);
                                float inRow = std::fmod(by - 0.014f, 0.0125f);
                                float len = 0.07f + 0.15f * f01(row, 2, 301);
                                if (inRow < 0.0042f && (lx - 0.12f) < len) c = srgb(70, 70, 80);
                            }
                            // swatches
                            if (lx > 0.015f && lx < 0.105f && by > 0.014f && by < 0.095f) {
                                int row = int((by - 0.014f) / 0.0125f);
                                float inRow = std::fmod(by - 0.014f, 0.0125f);
                                if (inRow < 0.0075f && lx < 0.03f) c = pal[row % 8];
                                else if (inRow < 0.0042f && lx > 0.034f && (lx - 0.034f) < 0.03f + 0.03f * f01(row, 3, 302)) c = srgb(85, 85, 95);
                            }
                        } else {
                            // flags
                            float fl = lx - 0.368f;
                            const float fw = 0.0295f, fh = 0.0215f, gap = 0.0040f;
                            int idx = int(fl / (fw + gap));
                            float fxl = fl - idx * (fw + gap);
                            float fyl = by - 0.02f;
                            int rows = 3;
                            float rowPitch = fh + 0.0045f;
                            int rr = int(fyl / rowPitch);
                            float fyy = fyl - rr * rowPitch;
                            if (fl > 0 && fyl > 0 && rr >= 0 && rr < rows && fxl < fw && fyy < fh) {
                                uint32_t hf = ihash(idx, rr, 401);
                                vec3 f1 = flagColor(hf, 0), f2 = flagColor(hf, 1), f3 = flagColor(hf, 2);
                                float fu = fxl / fw, fv = fyy / fh;
                                int kind = (hf >> 16) % 4;
                                vec3 fc;
                                if (kind == 0) fc = fv < 0.33f ? f1 : (fv < 0.66f ? f2 : f3);
                                else if (kind == 1) fc = fu < 0.33f ? f1 : (fu < 0.66f ? f2 : f3);
                                else if (kind == 2) {
                                    fc = f1;
                                    float dx = fu - 0.5f, dy = (fv - 0.5f) * 0.73f;
                                    if (dx * dx + dy * dy < 0.035f) fc = f2;
                                    if (std::abs(fu - 0.35f) < 0.08f) fc = f3;
                                } else {
                                    fc = (fu + fv < 1.0f) ? f1 : f2;
                                    if (std::abs(fv - 0.5f) < 0.1f) fc = f3;
                                }
                                if (fxl < 0.0005f || fyy < 0.0005f || fxl > fw - 0.0005f || fyy > fh - 0.0005f) fc = srgb(90, 90, 95);
                                c = fc;
                            }
                        }
                    }
                    // ---- title block top-left
                    if (lx > 0.02f && lx < 0.30f && ly > 0.02f && ly < 0.115f) {
                        c = srgb(34, 74, 140); rough = 0.2f; hh = 0.45f;
                        float tx = lx - 0.02f, ty = ly - 0.02f;
                        if (tx < 0.002f || ty < 0.002f || tx > 0.278f || ty > 0.093f) c = srgb(232, 236, 240);
                        if (tx > 0.02f && tx < 0.17f && ty > 0.014f && ty < 0.040f) c = srgb(236, 238, 232);
                        if (tx > 0.02f && tx < 0.26f && ty > 0.052f && ty < 0.058f) c = srgb(190, 205, 225);
                        if (tx > 0.02f && tx < 0.20f && ty > 0.068f && ty < 0.073f) c = srgb(190, 205, 225);
                    }
                }
                size_t i = size_t(y) * S + x;
                img.col[i] = vec4(c.x, c.y, c.z, rough);
                img.h[i] = hh;
            }
    });
    return &img;
}
}  // namespace

D3_MODEL(world_map_poster, "Laminated world map poster on the door wall", 1.90f, 1.25f, 0.002f) {
    using namespace showcase;
    Material art;
    art.name = "world_map_poster/print";
    art.albedo = vec3(1.0f);
    art.albedoTexture = m.texture(
        "world_map_poster/print",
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
        0.5f);
    art.normalTexture = art.albedoTexture;
    art.uvScaleU = 1.0f / (PW * 1.0012f);
    art.uvScaleV = 1.0f / (PH * 1.0012f);
    uint32_t print = m.material(art);

    Material back; back.name = "world_map_poster/edge"; back.albedo = srgb(225, 228, 230); back.roughness = 0.3f;
    uint32_t edge = m.material(back);

    // Printed face (laminate over paper): a very slightly wavy sheet (glued paper never lies perfectly
    // flat), with the lower corners and the edges lifting a fraction of a millimetre.
    const float kLift = 0.0f;
    m.b.sheet(120, 80, [&](float s, float t) {
        float x = -PW / 2 + PW * s, y = -PH / 2 + kLift + PH * t;
        float w = 0.0007f * (fbm2(s * 7.0f, t * 5.0f, 201, 3) - 0.5f) * 2.0f
                  + 0.0004f * std::sin(s * 31.0f + 2.0f * fbm2(s * 4.0f, t * 4.0f, 202, 2));
        float e = std::min(std::min(s * PW, (1 - s) * PW), std::min(t * PH, (1 - t) * PH));
        float lift = 0.0009f * (1.0f - sstep(0.0f, 0.05f, e)) * (fbm2(s * 20.0f, t * 20.0f, 203, 2));
        return vec3(x, y, 0.0012f + w + lift);
    });
    m.emit(print);
    m.b.box({-PW / 2, -PH / 2 + kLift, -0.001f}, {PW / 2, PH / 2 + kLift, 0.0f});
    m.emit(edge);
    // clear tape strips over the four corners (slightly rotated, a bit of lift), and a pin dent
    Material tp; tp.name = "world_map_poster/tape"; tp.albedo = srgb(236, 232, 214); tp.roughness = 0.35f;
    uint32_t tape = m.material(tp);
    for (int k = 0; k < 4; ++k) {
        float sx = (k & 1) ? 1.0f : -1.0f, sy = (k & 2) ? 1.0f : -1.0f;
        float ang = 0.6f + 0.25f * float(k) - 0.4f * sx * sy;
        float ca = std::cos(ang) * sx, sa = std::sin(ang) * sy;
        vec3 c(sx * (PW / 2 - 0.004f), sy * (PH / 2 - 0.004f), 0.0f);
        vec3 a1(ca, sa, 0), a2(-sa, ca, 0);
        m.b.sheet(6, 2, [&](float s, float t) {
            float l = (s - 0.5f) * 0.075f, w = (t - 0.5f) * 0.019f;
            vec3 p = c + a1 * l + a2 * w;
            float zz = 0.0026f + 0.0003f * std::abs(l) / 0.04f;
            return vec3(p.x, p.y, zz);
        });
    }
    m.emit(tape, false, false);
}
