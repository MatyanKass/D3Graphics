// Things on the floor in front of the clothes rack: a pair of white sneakers (one lying on
// its side), a crumpled dark T-shirt with a white brush-stroke print (cloth sheet), a
// white plastic bag and a few sheets of paper. Origin in the middle of the cluster.
#include "model.h"

#include <algorithm>

namespace {
using namespace showcase;

float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

uint32_t ihash(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float f01(int x, int y, uint32_t s) { return float(ihash(x, y, s) & 0xFFFFFF) / 16777215.0f; }

// Dark jersey with white calligraphic strokes (own pattern). One tile = 0.5 m, tileable.
struct Print { vec3 c; float rough; float h; };
Print printAt(float u, float v) {
    const int P = 4;
    float wx = fbm2(u * 3.0f, v * 3.0f, 1001, 3, 3);
    float wy = fbm2(u * 3.0f + 7.0f, v * 3.0f + 3.0f, 1002, 3, 3);
    float qx = u * P + (wx - 0.5f) * 1.2f, qy = v * P + (wy - 0.5f) * 1.2f;
    float a = fbm2(qx, qy, 1003, 3, P);
    float stroke = (1.0f - sstep(0.0f, 0.03f, std::abs(a - 0.5f))) * sstep(0.55f, 0.65f, fbm2(u * 2.0f, v * 2.0f, 1005, 2, 2));        // brush ridge lines
    float b = fbm2(qx * 2.0f + 11.0f, qy * 2.0f, 1004, 2, 2 * P);
    float blob = sstep(0.78f, 0.82f, b) * 0.9f;
    float m = std::max(stroke, blob);
    // knit grain
    float kn = noise2(u * 96.0f, v * 96.0f, 1006, 96);   // heather melange, tileable
    vec3 base = srgb(26, 30, 40) * (0.95f + 0.10f * kn);
    vec3 ink = srgb(188, 200, 214) * (0.95f + 0.08f * kn);
    vec3 c = base * (1 - m) + ink * m;
    return {c, 0.9f - 0.05f * m, 0.5f + 0.16f * kn - 0.1f * m};
}

// A4 sheet with printed text-like lines (own filler, no real words): one tile = one sheet (0.21 x 0.297 m).
float paperInk(float u, float v, float& fibre) {
    const float X = u * 0.21f, Y = (1.0f - v) * 0.297f;
    fibre = noise2(u * 220.0f, v * 300.0f, 1041, 220) * 0.6f + noise2(u * 60.0f, v * 80.0f, 1042, 60) * 0.4f;
    float ink = 0.0f;
    // title bar + subtitle
    if (X > 0.024f && X < 0.092f && Y > 0.026f && Y < 0.036f) ink = 0.95f;
    if (X > 0.024f && X < 0.140f && Y > 0.042f && Y < 0.0455f) ink = 0.55f;
    // body text rows
    const float y0 = 0.062f, pitch = 0.0064f;
    if (Y > y0 && Y < 0.262f) {
        int row = int((Y - y0) / pitch);
        float fy = (Y - y0) - float(row) * pitch;
        bool blank = (ihash(row, 0, 1102) & 15) < 2;
        if (!blank && fy > 0.0011f && fy < 0.0041f) {
            float x = 0.024f, end = 0.186f - ((ihash(row, 1, 1103) & 7) < 2 ? 0.07f * f01(row, 2, 1104) : 0.0f);
            for (int w = 0; w < 14 && x < end; ++w) {
                float len = 0.007f + 0.026f * f01(row, w + 5, 1101);
                if (X >= x && X < std::min(x + len, end)) { ink = 0.78f * (0.7f + 0.3f * f01(int(X * 900.0f), row, 1105)); break; }
                x += len + 0.0036f;
            }
        }
    }
    // a small table frame near the bottom
    if (Y > 0.215f && Y < 0.255f && X > 0.024f && X < 0.186f) {
        bool line = std::abs(Y - 0.215f) < 0.0007f || std::abs(Y - 0.255f) < 0.0007f || std::abs(Y - 0.235f) < 0.0005f ||
                    std::abs(X - 0.024f) < 0.0007f || std::abs(X - 0.186f) < 0.0007f || std::abs(X - 0.105f) < 0.0005f;
        ink = std::max(ink * 0.0f, line ? 0.6f : 0.0f);
    }
    return ink;
}
vec4 paperAlbedo(float u, float v) {
    float fibre, ink = paperInk(u, v, fibre);
    vec3 base = srgb(232, 231, 224) * (0.95f + 0.08f * fibre);
    float X = u * 0.21f, Y = (1.0f - v) * 0.297f;
    float hole = std::min(std::sqrt((X - 0.009f) * (X - 0.009f) + (Y - 0.1485f - 0.04f) * (Y - 0.1485f - 0.04f)),
                          std::sqrt((X - 0.009f) * (X - 0.009f) + (Y - 0.1485f + 0.04f) * (Y - 0.1485f + 0.04f)));
    if (hole < 0.0032f) base = srgb(90, 88, 84);
    vec3 c = base * (1.0f - ink) + srgb(46, 48, 58) * ink;
    return vec4(c.x, c.y, c.z, 0.82f - 0.2f * ink);
}
float paperHeight(float u, float v) {
    float fibre, ink = paperInk(u, v, fibre);
    return 0.5f + 0.25f * fibre + 0.08f * ink;
}

// ---- sneaker ---------------------------------------------------------------------------------
constexpr float kSL = 0.29f;    // shoe length
float endW(float t) {           // width closure at heel and toe
    return std::pow(std::sin(1.5708f * std::min(1.0f, t / 0.10f)), 0.5f) * std::pow(std::sin(1.5708f * std::min(1.0f, (1.0f - t) / 0.14f)), 0.45f);
}
float endH(float t) { return std::pow(std::sin(1.5708f * std::min(1.0f, (1.0f - t) / 0.22f)), 0.6f); }
float shoeHalfW(float t) {      // t: heel 0 -> toe 1
    return (0.036f + 0.019f * sstep(0.0f, 0.5f, t) - 0.006f * sstep(0.8f, 1.0f, t)) * endW(t);
}
float shoeTop(float t) { return 0.070f + 0.052f * (1.0f - sstep(0.0f, 0.85f, t)) - 0.012f * sstep(0.7f, 1.0f, t); }
vec3 shoePt(float t, float th, float inflate) {
    float w = (0.036f + 0.019f * sstep(0.0f, 0.5f, t) - 0.006f * sstep(0.8f, 1.0f, t)) * endW(t) * 0.96f + inflate;
    float y = 0.026f + (shoeTop(t) - 0.026f) * endH(t) * std::pow(std::sin(th), 0.5f);
    return vec3(-kSL * 0.5f + kSL * t, y + inflate, -w * std::cos(th));
}
void shoeUpper(MeshBuilder& b, float t0, float t1, float inflate, float sFrom = 0.0f, float sTo = 1.0f) {
    int nv = std::max(3, int((t1 - t0) * 40));
    b.sheet(20, nv, [=](float s, float t) {
        float tt = t0 + (t1 - t0) * t;
        return shoePt(tt, 3.14159f * (sFrom + (sTo - sFrom) * s), inflate);
    });
}
struct ShoeParts { MeshBuilder up, sole, accent, lace, inner, seam, tag; };
void shoe(ShoeParts& P) {
    MeshBuilder &whiteUp = P.up, &sole = P.sole, &accent = P.accent, &lace = P.lace, &inner = P.inner;
    // sole outline
    std::vector<vec2> poly;
    const int N = 28;
    for (int i = 1; i < N; ++i) { float t = float(i) / N; poly.push_back({-kSL * 0.5f + kSL * t, shoeHalfW(t) + 0.004f}); }
    poly.push_back({kSL * 0.5f, 0.0f});
    for (int i = N - 1; i >= 1; --i) { float t = float(i) / N; poly.push_back({-kSL * 0.5f + kSL * t, -(shoeHalfW(t) + 0.004f)}); }
    poly.push_back({-kSL * 0.5f, 0.0f});
    MeshBuilder s;
    s.extrude(poly, 0.0016f, 0.026f);
    sole.append(s);
    // tread: transverse lugs under the sole, heel block
    for (int k = 0; k < 15; ++k) {
        float t = 0.06f + 0.9f * float(k) / 15.0f;
        float w = shoeHalfW(t) * 0.82f + 0.002f;
        float x = -kSL * 0.5f + kSL * t;
        sole.roundedBox({x, 0.0f, -w}, {x + 0.0075f, 0.0022f, w}, 0.0008f, 1);
    }
    // welt stripe where the upper meets the midsole, and a toe-cap line
    {
        std::vector<vec3> loop;
        for (const vec2& q : poly) loop.push_back({q.x * 0.995f, 0.0262f, q.y * 0.995f});
        loop.push_back(loop.front());
        accent.tube(loop, 0.0016f, 5, false);
    }
    // vamp (closed) and quarters (open at the ankle)
    const float g = 0.30f, tc = 0.44f;
    shoeUpper(whiteUp, tc - 0.02f, 1.0f, 0.0f);
    shoeUpper(whiteUp, 0.0f, tc, 0.0f, 0.0f, 0.5f - g);
    shoeUpper(whiteUp, 0.0f, tc, 0.0f, 0.5f + g, 1.0f);
    shoeUpper(accent, 0.0f, 0.18f, 0.0012f, 0.0f, 0.5f - g);     // heel counter
    shoeUpper(accent, 0.0f, 0.18f, 0.0012f, 0.5f + g, 1.0f);
    shoeUpper(accent, 0.88f, 1.0f, 0.0012f);                       // toe bumper
    // padded collar around the opening
    {
        std::vector<vec3> edge;
        for (int i = 0; i <= 12; ++i) edge.push_back(shoePt(tc - 0.02f - (tc - 0.06f) * i / 12.0f, 3.14159f * (0.5f - g), 0.0f));
        for (int i = 0; i <= 6; ++i) { float th = 3.14159f * (0.5f - g + 2.0f * g * i / 6.0f); edge.push_back(shoePt(0.045f, th, 0.0f)); }
        for (int i = 12; i >= 0; --i) edge.push_back(shoePt(tc - 0.02f - (tc - 0.06f) * i / 12.0f, 3.14159f * (0.5f + g), 0.0f));
        whiteUp.tube(edge, 0.0058f, 6, false);
    }
    // lining floor inside the opening, tongue, laces over the instep
    inner.sheet(8, 8, [](float s, float t) {
        float tt = 0.05f + 0.36f * t;
        float w = (0.036f + 0.019f * sstep(0.0f, 0.5f, tt)) * endW(tt) * 0.8f;
        return vec3(-kSL * 0.5f + kSL * tt, 0.040f + 0.012f * t, (s - 0.5f) * 2.0f * w);
    });
    whiteUp.sheet(6, 6, [](float s, float t) {
        float x = -kSL * 0.5f + kSL * (0.41f - 0.03f * t);
        float y = shoeTop(0.42f) + 0.012f + 0.032f * t;
        return vec3(x, y, (s - 0.5f) * 0.06f * (1.0f - 0.1f * t));
    });
    for (int k = 0; k < 5; ++k) {
        float tt = 0.50f + 0.075f * k;
        std::vector<vec3> pth;
        for (int i = 0; i <= 8; ++i) {
            float th = 3.14159f * (0.2f + 0.6f * i / 8.0f);
            vec3 pt = shoePt(tt, th, 0.0028f);
            pt.x += 0.012f * std::sin(float(i) * 0.9f);
            pth.push_back(pt);
        }
        lace.tube(pth, 0.0024f, 5, false);
        // eyelets on both sides of the lacing row
        accent.sphere(shoePt(tt, 3.14159f * 0.17f, 0.0010f), 0.0034f, 8, 5);
        accent.sphere(shoePt(tt, 3.14159f * 0.83f, 0.0010f), 0.0034f, 8, 5);
    }
    // bow loops at the top of the lacing
    {
        vec3 c = shoePt(0.44f, 3.14159f * 0.5f, 0.0034f);
        lace.tube({c, c + vec3(0.016f, 0.010f, 0.016f), c + vec3(0.030f, 0.002f, 0.012f), c + vec3(0.016f, 0.001f, 0.002f)}, 0.0022f, 5);
        lace.tube({c, c + vec3(0.014f, 0.010f, -0.016f), c + vec3(0.026f, 0.001f, -0.014f), c + vec3(0.014f, 0.001f, -0.002f)}, 0.0022f, 5);
        // cardboard price tag tied to the lace
        P.tag.quad(c + vec3(0.012f, 0.0035f, 0.004f), vec3(0.040f, 0.0f, 0.0f), vec3(0.0f, 0.0f, 0.026f));
        lace.tube({c, c + vec3(0.010f, 0.003f, 0.006f), c + vec3(0.014f, 0.0036f, 0.010f)}, 0.0007f, 4);
    }
    // toe perforations (small dark dots) and stitch lines on the seams
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 6; ++k) {
            float th = 3.14159f * (0.36f + 0.056f * float(k));
            inner.sphere(shoePt(0.85f + 0.028f * float(r), th, 0.0004f), 0.0016f, 6, 4);
        }
    for (int side = 0; side < 2; ++side) {
        float a0 = side ? 0.5f + g : 0.0f, a1 = side ? 1.0f : 0.5f - g;
        std::vector<vec3> st;
        for (int i = 0; i <= 10; ++i) st.push_back(shoePt(0.185f, 3.14159f * (a0 + (a1 - a0) * i / 10.0f), 0.0020f));
        P.seam.tube(st, 0.0009f, 4, false);
        std::vector<vec3> st2;
        for (int i = 0; i <= 12; ++i) st2.push_back(shoePt(0.89f, 3.14159f * (0.05f + 0.9f * i / 12.0f), 0.0022f));
        if (!side) P.seam.tube(st2, 0.0009f, 4, false);
    }
    // heel pull tab
    accent.roundedBox({-kSL * 0.5f - 0.002f, shoeTop(0.02f) - 0.002f, -0.008f}, {-kSL * 0.5f + 0.003f, shoeTop(0.02f) + 0.014f, 0.008f}, 0.0015f, 1);
}

// ---- soft heap (plastic bag) -----------------------------------------------------------------
void heap(MeshBuilder& b, vec3 base, float w, float h, float d, float crumple, uint32_t seed) {
    b.sheet(34, 24, [=](float s, float t) {
        float a = s * 6.28318f;
        float ca = std::cos(a), sa = std::sin(a);
        float px = std::copysign(std::pow(std::abs(ca), 0.7f), ca);
        float pz = std::copysign(std::pow(std::abs(sa), 0.7f), sa);
        float tt = t;   // closed at both ends: the bag rests on a flat-ish base, no hole underneath
        float prof = std::pow(std::max(0.0f, 1.0f - (2 * tt - 1) * (2 * tt - 1)), 0.32f);
        float n = fbm2(s * 11.0f + float(seed), t * 7.0f, seed, 4, 11);
        float n2 = noise2(s * 23.0f, t * 14.0f, seed + 9, 23);
        prof *= 1.0f + crumple * (n - 0.5f) * 2.0f + 0.3f * crumple * (n2 - 0.5f);
        return vec3(base.x + 0.5f * w * px * prof, base.y + tt * h * (0.8f + 0.4f * n), base.z + 0.5f * d * pz * prof);
    });
}
}  // namespace

D3_MODEL(floor_clutter, "Sneakers, crumpled T-shirt, plastic bag and paper on the floor", 1.00f, 0.14f, 0.80f) {
    using namespace showcase;
    auto mat = [&](const char* name, vec3 albedo, float rough) {
        Material k; k.name = name; k.albedo = albedo; k.roughness = rough; return k;
    };
    int printTex = m.texture(
        "floor_clutter/print",
        [](float u, float v) { Print p = printAt(u, v); return vec4(p.c.x, p.c.y, p.c.z, p.rough); },
        [](float u, float v) { return printAt(u, v).h; }, 0.5f);
    int paperTex = m.texture("floor_clutter/paper", paperAlbedo, paperHeight, 0.25f);
    Material tk = mat("floor_clutter/shirt", vec3(1.0f), 0.9f);
    tk.albedoTexture = printTex; tk.normalTexture = printTex;
    tk.uvScaleU = tk.uvScaleV = 1.0f / 0.5f;
    uint32_t shirtM = m.material(tk);
    Material pk = mat("floor_clutter/paper", vec3(1.0f), 0.82f);
    pk.albedoTexture = paperTex; pk.normalTexture = paperTex;
    pk.uvScaleU = 1.0f / 0.21f; pk.uvScaleV = 1.0f / 0.297f;
    uint32_t paper = m.material(pk);
    uint32_t leather = m.material(mat("floor_clutter/upper", srgb(220, 220, 216), 0.46f));
    uint32_t rubber = m.material(mat("floor_clutter/rubber", srgb(232, 230, 222), 0.55f));
    uint32_t accent = m.material(mat("floor_clutter/accent", srgb(116, 120, 128), 0.55f));
    uint32_t innerM = m.material(mat("floor_clutter/inner", srgb(52, 54, 60), 0.9f));
    uint32_t lacesM = m.material(mat("floor_clutter/laces", srgb(236, 236, 234), 0.8f));
    uint32_t stitchM = m.material(mat("floor_clutter/stitch", srgb(176, 176, 172), 0.8f));
    uint32_t tagM = m.material(mat("floor_clutter/tag", srgb(168, 128, 88), 0.85f));
    uint32_t bagM = m.material(mat("floor_clutter/bag", srgb(232, 234, 238), 0.26f));

    // ---- sneakers (one standing, one lying on its side) ----
    {
        ShoeParts P;
        shoe(P);
        const mat4 poses[2] = {translate({0.46f, 0.0f, 0.02f}) * rotateY(0.55f),
                               translate({0.40f, 0.062f, -0.20f}) * rotateY(2.4f) * rotX(80.0f)};
        for (const mat4& pose : poses) {
            auto put = [&](const MeshBuilder& src, uint32_t mt, bool two) {
                MeshBuilder c = src;
                c.transform(pose);
                m.b.append(c);
                m.emit(mt, two);
            };
            put(P.up, leather, true);
            put(P.sole, rubber, false);
            put(P.accent, accent, true);
            put(P.lace, lacesM, false);
            put(P.inner, innerM, true);
            put(P.seam, stitchM, false);
            put(P.tag, tagM, true);
        }
    }

    // ---- crumpled T-shirt: a real T outline (body, sleeves, neckline) laid down and crumpled ----
    {
        const float cx = 0.02f, cz = 0.10f, ang = 0.45f;
        const float ca = std::cos(ang), sa = std::sin(ang);
        const float L = 0.66f, SX = 0.42f;
        auto outline = [=](float x, float& y0, float& y1) {
            float ax = std::abs(x);
            y0 = 0.47f * sstep(0.215f, 0.238f, ax) + 0.55f * sstep(0.30f, 0.42f, ax) * 0.0f + 0.30f * std::max(0.0f, ax - 0.238f) / 0.2f;
            y1 = L - 0.035f * sstep(0.10f, 0.42f, ax) - 0.065f * std::pow(std::max(0.0f, 1.0f - ax / 0.085f), 1.4f);
            if (y0 > y1 - 0.06f) y0 = y1 - 0.06f;
        };
        auto pos = [=](float s, float t) {
            float x = (s - 0.5f) * 2.0f * SX, y0, y1;
            outline(x, y0, y1);
            float yl = y0 + (y1 - y0) * t;
            float nx = fbm2(s * 4.5f, t * 4.5f, 1011, 4), ny = fbm2(s * 4.5f + 9.0f, t * 4.5f + 4.0f, 1012, 4);
            float xx = x + 0.040f * (nx - 0.5f) * 2.0f, yy = yl - 0.33f + 0.040f * (ny - 0.5f) * 2.0f;
            float h = fbm2(s * 6.0f, t * 6.0f, 1013, 4);
            float ridge = 1.0f - std::abs(2.0f * fbm2(s * 9.0f, t * 9.0f, 1015, 3) - 1.0f);
            float h2 = fbm2(s * 16.0f, t * 16.0f, 1014, 3);
            float y = 0.006f + 0.050f * std::pow(h, 2.0f) + 0.022f * ridge * ridge + 0.008f * h2;
            float edge = std::min(std::min(s, 1.0f - s), std::min(t, 1.0f - t));
            y *= 0.30f + 0.70f * sstep(0.0f, 0.10f, edge);
            return vec3(cx + xx * ca - yy * sa, y, cz + xx * sa + yy * ca);
        };
        m.b.sheet(64, 54, pos);
        m.emit(shirtM, true);
        // ribbed neckband following the neckline, shoulder seams and a hem stitch line
        std::vector<vec3> neck;
        for (int i = 0; i <= 16; ++i) {
            float x = -0.088f + 0.176f * float(i) / 16.0f;
            float s = x / (2.0f * SX) + 0.5f;
            neck.push_back(pos(s, 1.0f) + vec3(0, 0.003f, 0));
        }
        m.b.tube(neck, 0.0055f, 6, false);
        m.emit(shirtM, true);
    }

    // ---- plastic bag (crumpled heap with two handle loops and a knot) ----
    {
        heap(m.b, {-0.36f, 0.0f, -0.10f}, 0.34f, 0.13f, 0.26f, 0.18f, 1021);
        heap(m.b, {-0.30f, 0.0f, -0.06f}, 0.15f, 0.07f, 0.12f, 0.2f, 1022);
        for (int k = 0; k < 2; ++k) {
            float o = k ? 1.0f : -1.0f;
            m.b.tube({{-0.36f + o * 0.06f, 0.12f, -0.10f}, {-0.36f + o * 0.12f, 0.145f, -0.07f}, {-0.36f + o * 0.19f, 0.10f, -0.01f},
                      {-0.36f + o * 0.19f, 0.045f, 0.03f}},
                     0.0045f, 5, false);
        }
        m.b.sphere({-0.36f, 0.150f, -0.09f}, 0.012f, 8, 6);
        m.emit(bagM, true);
    }

    // ---- sheets of printed paper (curled, one with a dog-eared corner) ----
    {
        struct Sheet { float x, z, ang, curl; };
        const Sheet sh[] = {{-0.08f, -0.26f, 0.5f, 0.012f}, {0.05f, -0.30f, 1.9f, 0.02f}, {-0.20f, 0.20f, 2.7f, 0.006f},
                            {0.30f, 0.30f, 0.15f, 0.015f}};
        for (int i = 0; i < 4; ++i) {
            const Sheet q = sh[i];
            float ca = std::cos(q.ang), sa = std::sin(q.ang);
            m.b.sheet(14, 20, [=](float s, float t) {
                float xl = (s - 0.5f) * 0.21f, zl = (t - 0.5f) * 0.297f;
                float y = 0.0012f + float(i) * 0.0005f + q.curl * std::sin(3.14159f * s) * (0.4f + t) +
                          0.004f * (noise2(s * 3.0f + float(i), t * 3.0f, 1031 + uint32_t(i)) - 0.5f);
                // dog-ear: the far corner folds up
                float cd = std::max(0.0f, s + t - 1.78f);
                y += 0.18f * cd * cd * (i == 1 ? 1.0f : 0.25f);
                return vec3(q.x + xl * ca - zl * sa, y, q.z + xl * sa + zl * ca);
            });
        }
        m.emit(paper, true);
    }
}
