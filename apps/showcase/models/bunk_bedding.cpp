// Soft things on the owner's bunk bed (photos 03/05), in the SAME frame as bunk_bed (place
// it with the same transform): dotted white sheet and a striped pillow on the lower bunk,
// a crumpled blue floral duvet heaped on the ladder half of the upper bunk and hanging
// over the guard rail, a plain blue sheet and a big beige plush cushion at the far end.
// All fabric is cloth sheets with displacement folds (two-sided); the prints are drawn in
// code (own designs).
#include "model.h"

namespace {
using namespace showcase;

// ---- tileable noise ---------------------------------------------------------------------
float lat(int x, int y, int px, int py, uint32_t seed) {
    x = ((x % px) + px) % px;
    y = ((y % py) + py) % py;
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xffffu) / 65535.0f;
}
float tn(float x, float y, int px, int py, uint32_t seed) {
    int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    float fx = x - float(x0), fy = y - float(y0);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = lat(x0, y0, px, py, seed), b = lat(x0 + 1, y0, px, py, seed);
    float c = lat(x0, y0 + 1, px, py, seed), d = lat(x0 + 1, y0 + 1, px, py, seed);
    float top = a + (b - a) * fx, bot = c + (d - c) * fx;
    return top + (bot - top) * fy;
}
float tf(float u, float v, int cu, int cv, uint32_t seed, int oct) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int o = 0; o < oct; ++o) {
        int f = 1 << o;
        s += amp * tn(u * float(cu * f), v * float(cv * f), cu * f, cv * f, seed + uint32_t(o) * 17u);
        norm += amp;
        amp *= 0.5f;
    }
    return s / norm;
}
float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
float hash01(int x, int y, uint32_t seed) { return lat(x, y, 1 << 20, 1 << 20, seed); }
vec3 mix3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }

// ---- print 1: blue floral duvet cover, 1.2 m tile ------------------------------------------
struct Floral {
    vec3 col;
    float rough;
    float mask;
};
Floral floral(float u, float v) {
    // marbled slate-blue ground ("poured paint"): flowing darker and paler streams with pebble
    // cells and thin white veins, like the cover in the photos
    float w1 = tf(u, v, 3, 3, 901, 3);
    float g = tf(u + 0.12f * (w1 - 0.5f), v + 0.12f * (w1 - 0.5f), 5, 5, 902, 4);
    float frost = tf(u + 0.28f * (g - 0.5f), v - 0.28f * (g - 0.5f), 7, 7, 903, 4);
    vec3 deep = srgb(44, 62, 100), mid = srgb(86, 110, 152), pale = srgb(150, 172, 204);
    vec3 c = mix3(deep, mid, sstep(0.30f, 0.62f, g));
    c = mix3(c, pale, 0.55f * sstep(0.52f, 0.82f, frost));
    // pebble cells: pale blobs with a darker rim where a warped noise crosses a threshold
    float cellN = tf(u + 0.05f * (g - 0.5f), v - 0.05f * (g - 0.5f), 12, 12, 906, 3);
    float cellIn = sstep(0.585f, 0.60f, cellN);
    float cellRim = std::exp(-std::pow((cellN - 0.585f) / 0.011f, 2.0f));
    c = mix3(c, pale, 0.55f * cellIn);
    c = c * (1.0f - 0.38f * cellRim);
    float cellN2 = tf(u - 0.04f * g, v + 0.04f * g, 22, 22, 907, 2);
    c = mix3(c, srgb(168, 192, 222), 0.32f * sstep(0.64f, 0.67f, cellN2));
    // white veins: long thin streams
    float wv = tn(u * 9.0f + 6.0f * g, v * 9.0f - 6.0f * g, 9, 9, 904);
    float vein = 1.0f - std::fabs(2.0f * wv - 1.0f);
    c = mix3(c, srgb(196, 212, 232), 0.60f * sstep(0.955f, 0.992f, vein));
    float vein2 = 1.0f - std::fabs(2.0f * tn(u * 20.0f - 3.0f * g, v * 20.0f + 3.0f * g, 20, 20, 905) - 1.0f);
    c = mix3(c, srgb(30, 46, 82), 0.22f * sstep(0.92f, 0.99f, vein2));
    float mask = 0.0f;
    // flower heads (queen-anne's-lace umbels): stems from a centre to 11 florets clusters,
    // cream white, one every ~30 cm
    const int N = 4;
    float px = u * float(N), py = v * float(N);
    int ci = int(std::floor(px)), cj = int(std::floor(py));
    vec3 cream = srgb(222, 214, 192);
    for (int dj = -1; dj <= 1; ++dj)
        for (int di = -1; di <= 1; ++di) {
            int i = ci + di, j = cj + dj;
            int mi = ((i % N) + N) % N, mj = ((j % N) + N) % N;
            if (hash01(mi, mj, 911) < 0.30f) continue;  // empty cell
            float cx = float(i) + 0.5f + 0.55f * (hash01(mi, mj, 912) - 0.5f);
            float cy = float(j) + 0.5f + 0.55f * (hash01(mi, mj, 913) - 0.5f);
            float R = 0.30f + 0.16f * hash01(mi, mj, 915);
            float dx = px - cx, dy = py - cy;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d > R * 1.25f) continue;
            float rot = 6.2831853f * hash01(mi, mj, 914);
            float th = std::atan2(dy, dx) - rot;
            // soft shadow disc under the head
            c = c * (1.0f - 0.18f * (1.0f - sstep(R * 0.7f, R * 1.25f, d)));
            const int arms = 11;
            float body = 0.0f, stem = 0.0f;
            for (int a = 0; a < arms; ++a) {
                float aa = 6.2831853f * (float(a) + 0.5f * hash01(mi * 16 + a, mj, 917)) / float(arms);
                float L = R * (0.78f + 0.22f * hash01(mi * 16 + a, mj, 918));
                float ax = std::cos(aa + rot), ay = std::sin(aa + rot);
                // stem: distance of the pixel to the segment centre -> tip
                float tproj = clampf(dx * ax + dy * ay, 0.0f, L);
                float ex = dx - ax * tproj, ey = dy - ay * tproj;
                stem = std::max(stem, 1.0f - sstep(0.006f, 0.014f, std::sqrt(ex * ex + ey * ey)));
                // floret cluster at the tip: five tiny blobs
                float tx = ax * L, ty = ay * L;
                for (int f = 0; f < 7; ++f) {
                    float fa = 2.4f * float(f) + 3.0f * float(a);
                    float rr = f ? (f < 4 ? 0.030f : 0.058f) * R : 0.0f;
                    float fx = tx + rr * std::cos(fa);
                    float fy = ty + rr * std::sin(fa);
                    float dd = (dx - fx) * (dx - fx) + (dy - fy) * (dy - fy);
                    body = std::max(body, 1.0f - sstep(0.00018f, 0.00055f, dd));
                }
            }
            float hub = 1.0f - sstep(R * 0.04f, R * 0.09f, d);
            body = std::max(body, hub);
            vec3 fc = cream * (0.92f + 0.10f * tn(u * 160.0f, v * 160.0f, 160, 160, 919));
            c = mix3(c, fc * 0.90f, 0.70f * stem);
            c = mix3(c, fc, 0.92f * body);
            mask = std::max(mask, std::max(body, 0.5f * stem));
            (void)th;
        }
    // scattered tiny florets / seeds between the heads
    const int M = 20;
    float qx = u * float(M), qy = v * float(M);
    int bi = int(std::floor(qx)), bj = int(std::floor(qy));
    for (int dj = -1; dj <= 1; ++dj)
        for (int di = -1; di <= 1; ++di) {
            int i = bi + di, j = bj + dj;
            int mi = ((i % M) + M) % M, mj = ((j % M) + M) % M;
            if (hash01(mi, mj, 921) < 0.80f) continue;
            float cx = float(i) + 0.5f + 0.7f * (hash01(mi, mj, 922) - 0.5f);
            float cy = float(j) + 0.5f + 0.7f * (hash01(mi, mj, 923) - 0.5f);
            for (int k = 0; k < 4; ++k) {
                float ox = (hash01(mi * 5 + k, mj, 924) - 0.5f) * 0.7f, oy = (hash01(mi * 5 + k, mj, 925) - 0.5f) * 0.7f;
                float d2 = (qx - cx - ox) * (qx - cx - ox) + (qy - cy - oy) * (qy - cy - oy);
                float in = 1.0f - sstep(0.004f, 0.011f, d2);
                c = mix3(c, cream * 0.9f, 0.85f * in);
                mask = std::max(mask, in * 0.5f);
            }
        }
    float weave = 0.94f + 0.06f * tn(u * 260.0f, v * 260.0f, 260, 260, 930) + 0.02f * std::sin(u * 3.14159f * 260.0f) * std::sin(v * 3.14159f * 260.0f);
    return {c * weave, 0.97f, mask};
}
vec4 floralAlbedo(float u, float v) {
    Floral f = floral(u, v);
    return vec4(f.col.x, f.col.y, f.col.z, f.rough);
}
float floralHeight(float u, float v) {
    return 0.45f + 0.22f * floral(u, v).mask + 0.05f * tn(u * 260.0f, v * 260.0f, 260, 260, 930);
}

// ---- print 2 (one tile, 2.4 m): left half = white sheet with small dark dots, right half =
// cream/blue ticking of the pillow case -------------------------------------------------------
vec4 clothAlbedo(float u, float v) {
    float weave = 0.95f + 0.05f * tn(u * 400.0f, v * 400.0f, 400, 400, 941);
    if (u < 0.5f) {
        vec3 c = srgb(232, 228, 216);
        c = c * (0.97f + 0.05f * tf(u, v, 6, 6, 942, 3));
        const int N = 60;  // 4 cm cells
        float px = u * float(N), py = v * float(N);
        int ci = int(std::floor(px)), cj = int(std::floor(py));
        for (int dj = -1; dj <= 1; ++dj)
            for (int di = -1; di <= 1; ++di) {
                int i = ci + di, j = cj + dj;
                int mi = ((i % N) + N) % N, mj = ((j % N) + N) % N;
                if (hash01(mi, mj, 943) < 0.50f) continue;
                float cx = float(i) + 0.5f + 0.7f * (hash01(mi, mj, 944) - 0.5f);
                float cy = float(j) + 0.5f + 0.7f * (hash01(mi, mj, 945) - 0.5f);
                float R = 0.11f + 0.07f * hash01(mi, mj, 946);
                float d = std::sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy));
                float k = 1.0f - sstep(R * 0.7f, R * 1.15f, d);
                c = mix3(c, srgb(52, 62, 92), 0.85f * k);
            }
        c = c * weave;
        return vec4(c.x, c.y, c.z, 0.9f);
    }
    // ticking: stripes run along u (local x of the pillow), 1.2 cm period
    float sp = v * 120.0f;
    float pos = sp - std::floor(sp);
    vec3 cream = srgb(226, 222, 210), blue = srgb(112, 134, 166), light = srgb(168, 182, 200);
    vec3 c = cream;
    c = mix3(c, blue, sstep(0.08f, 0.14f, pos) * (1.0f - sstep(0.46f, 0.52f, pos)));
    c = mix3(c, light, sstep(0.66f, 0.70f, pos) * (1.0f - sstep(0.78f, 0.82f, pos)));
    // hand-drawn branch with a small bird, dark blue-grey ink (own doodle) around u 1.56 m, v 0.34 m
    {
        float x = u * 2.4f - 1.56f, y = v * 2.4f - 0.34f;   // metres from the doodle centre
        float by = 0.035f * std::sin(x * 17.0f) - 0.01f * x;
        float stroke = 1.0f - sstep(0.0016f, 0.0030f, std::fabs(y - by));
        stroke *= 1.0f - sstep(0.15f, 0.17f, std::fabs(x));
        float ink = stroke;
        for (int i = 0; i < 6; ++i) {                         // leaves on both sides
            float lx = -0.12f + 0.045f * float(i), ly = 0.035f * std::sin(lx * 17.0f) - 0.01f * lx;
            float sgn = (i & 1) ? 1.0f : -1.0f;
            float dx = x - lx - 0.012f, dy = y - ly - sgn * 0.016f;
            float d = (dx * dx) / (0.016f * 0.016f) + (dy * dy) / (0.007f * 0.007f);
            ink = std::max(ink, 1.0f - sstep(0.7f, 1.0f, d));
        }
        float bx = x - 0.045f, byy = y - by - 0.03f;          // bird body, head, tail
        float body = (bx * bx) / (0.030f * 0.030f) + (byy * byy) / (0.017f * 0.017f);
        float hx = bx - 0.028f, hy = byy - 0.010f;
        float head = (hx * hx + hy * hy) / (0.012f * 0.012f);
        float tx = bx + 0.04f, ty = byy + 0.006f;
        float tail = (tx * tx) / (0.026f * 0.026f) + (ty * ty) / (0.006f * 0.006f);
        ink = std::max(ink, 1.0f - sstep(0.8f, 1.0f, std::min(body, std::min(head, tail))));
        c = mix3(c, srgb(66, 78, 104), 0.82f * ink);
    }
    c = c * (0.96f + 0.06f * tf(u, v, 5, 5, 947, 3)) * weave;
    return vec4(c.x, c.y, c.z, 0.88f);
}
float clothHeight(float u, float v) {
    if (u < 0.5f) return 0.5f + 0.05f * tn(u * 400.0f, v * 400.0f, 400, 400, 941);
    float sp = v * 120.0f;
    float pos = sp - std::floor(sp);
    return 0.5f + 0.12f * std::sin(pos * 6.2831853f) + 0.04f * tn(u * 400.0f, v * 400.0f, 400, 400, 941);
}

// ---- cloth helpers --------------------------------------------------------------------------
using F2 = std::function<vec3(float, float)>;

vec3 unitOr(vec3 v, vec3 fb) {
    float l = length(v);
    return l > 1e-9f ? v * (1.0f / l) : fb;
}
float ridge(float x, float y, uint32_t seed, int oct = 3) {
    float s = 0, a = 0.5f, n = 0, f = 1.0f;
    for (int o = 0; o < oct; ++o) {
        float v = noise2(x * f, y * f, seed + uint32_t(o) * 7u);
        s += a * (1.0f - std::fabs(2.0f * v - 1.0f));
        n += a;
        a *= 0.5f;
        f *= 2.0f;
    }
    return s / n;
}
// Displaces `base` along its own surface normal, always away from `centre` (so folds only
// push outwards and cannot sink into what the cloth lies on).
F2 displaced(F2 base, std::function<float(float, float)> amp, vec3 centre) {
    return [=](float s, float t) {
        vec3 p = base(s, t);
        const float e = 2e-3f;
        vec3 ds = base(std::fmin(s + e, 1.0f), t) - base(std::fmax(s - e, 0.0f), t);
        vec3 dt = base(s, std::fmin(t + e, 1.0f)) - base(s, std::fmax(t - e, 0.0f));
        vec3 n = unitOr(cross(ds, dt), vec3(0, 1, 0));
        if (dot(n, p - centre) < 0) n = n * -1.0f;
        return p + n * amp(s, t);
    };
}
// Replaces the UVs of a sheet just built from `from` on with metric UVs measured on the
// UNDISPLACED surface `base` (sheet() measures the displaced one, which shears the print
// wherever folds change the arc length from row to row).
void metricUV(MeshBuilder& dst, size_t from, int nu, int nv, const F2& base) {
    int w = nu + 1;
    std::vector<vec3> P(size_t((nu + 1) * (nv + 1)));
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) P[size_t(j * w + i)] = base(float(i) / float(nu), float(j) / float(nv));
    std::vector<float> U(P.size(), 0.0f), V(P.size(), 0.0f);
    // u: along s on the middle row; v: along t on the middle column (a consistent frame)
    int jm = nv / 2, im = nu / 2;
    for (int i = 1; i <= nu; ++i) U[size_t(jm * w + i)] = U[size_t(jm * w + i - 1)] + length(P[size_t(jm * w + i)] - P[size_t(jm * w + i - 1)]);
    for (int j = 1; j <= nv; ++j) V[size_t(j * w + im)] = V[size_t((j - 1) * w + im)] + length(P[size_t(j * w + im)] - P[size_t((j - 1) * w + im)]);
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            size_t k = size_t(j * w + i);
            dst.vertices[from + k].u = U[size_t(jm * w + i)];
            dst.vertices[from + k].v = V[size_t(j * w + im)];
        }
}
vec2 catmull(const std::vector<vec2>& P, float t) {
    int n = int(P.size());
    float f = clampf(t, 0.0f, 1.0f) * float(n - 1);
    int i = std::min(int(f), n - 2);
    float u = f - float(i), u2 = u * u, u3 = u2 * u;
    const vec2 &p0 = P[size_t(std::max(i - 1, 0))], &p1 = P[size_t(i)], &p2 = P[size_t(i + 1)],
               &p3 = P[size_t(std::min(i + 2, n - 1))];
    auto cr = [&](float a, float b, float c, float d) {
        return 0.5f * ((2 * b) + (-a + c) * u + (2 * a - 5 * b + 4 * c - d) * u2 + (-a + 3 * b - 3 * c + d) * u3);
    };
    return vec2{cr(p0.x, p1.x, p2.x, p3.x), cr(p0.y, p1.y, p2.y, p3.y)};
}

// Cross-section (z, y) of cloth lying on a mattress with top at `top`, tucked down the
// long sides, parametrised by arc length.
struct Section {
    std::vector<vec2> p;
    std::vector<float> acc;
    explicit Section(float top) {
        const float W = 0.4365f, rc = 0.0415f, cz = 0.395f, cy = top - 0.036f;
        p.push_back({-W, top - 0.055f});
        for (int k = 0; k <= 8; ++k) {
            float a = (180.0f - 90.0f * float(k) / 8.0f) * kDegToRad;
            p.push_back({-cz + rc * std::cos(a), cy + rc * std::sin(a)});
        }
        for (int k = 0; k <= 8; ++k) {
            float a = (90.0f - 90.0f * float(k) / 8.0f) * kDegToRad;
            p.push_back({cz + rc * std::cos(a), cy + rc * std::sin(a)});
        }
        p.push_back({W, top - 0.055f});
        acc.assign(p.size(), 0.0f);
        for (size_t i = 1; i < p.size(); ++i)
            acc[i] = acc[i - 1] + std::sqrt((p[i].x - p[i - 1].x) * (p[i].x - p[i - 1].x) + (p[i].y - p[i - 1].y) * (p[i].y - p[i - 1].y));
    }
    vec2 at(float t) const {
        float d = clampf(t, 0.0f, 1.0f) * acc.back();
        size_t i = 1;
        while (i + 1 < p.size() && acc[i] < d) ++i;
        float k = (d - acc[i - 1]) / std::max(acc[i] - acc[i - 1], 1e-6f);
        return vec2{p[i - 1].x + (p[i].x - p[i - 1].x) * k, p[i - 1].y + (p[i].y - p[i - 1].y) * k};
    }
};

// Sheet lying on a mattress between x0 and x1 (tucked under the long sides, free at the ends).
void sheetOnMattress(MeshBuilder& dst, float top, float x0, float x1, float amp, uint32_t seed, float uOff, int nu, int nv) {
    Section sec(top);
    F2 base = [=](float s, float t) {
        vec2 q = sec.at(s);
        return vec3(x0 + (x1 - x0) * t, q.y, q.x);
    };
    auto a = [=](float s, float t) {
        float x = x0 + (x1 - x0) * t;
        float fold = ridge(x * 5.0f + 2.0f * tf(s, t, 3, 3, seed, 2), s * 7.0f, seed + 3u, 3);
        float bunch = noise2(x * 2.2f, s * 2.0f, seed + 9u);
        float fade = sstep(0.0f, 0.12f, s) * (1.0f - sstep(0.88f, 1.0f, s));
        float endFade = sstep(0.0f, 0.04f, t) * (1.0f - sstep(0.96f, 1.0f, t));
        return (0.0035f + amp * (0.35f * fold + 0.9f * bunch * bunch)) * fade * (0.35f + 0.65f * endFade);
    };
    F2 f = displaced(base, a, vec3(0.5f * (x0 + x1), top - 0.07f, 0.0f));
    F2 clamped = [=](float s, float t) {
        vec3 p = f(s, t);
        p.z = clampf(p.z, -0.4365f, 0.4365f);
        p.x = clampf(p.x, -0.915f, 0.915f);
        return p;
    };
    size_t from = dst.vertices.size();
    dst.sheet(nu, nv, clamped);
    metricUV(dst, from, nu, nv, base);
    for (size_t i = from; i < dst.vertices.size(); ++i) dst.vertices[i].u += uOff;
}

// Plump cushion: a top and a bottom sheet joined at the rim. `disk` = round plan, otherwise a
// rectangle with pinched corners (pillow). Local frame: y up, centred, plan a x b.
void cushion(MeshBuilder& dst, float a, float b, float hTop, float hBot, float pw, bool disk, float wr, uint32_t seed, float uOff,
             int nu, int nv) {
    for (int side = 0; side < 2; ++side) {
        float h = side ? -hBot : hTop;
        auto prof = [=](float s, float t) {
            float u = 2 * s - 1, v = 2 * t - 1;
            if (disk) {
                float x = u * std::sqrt(1 - v * v * 0.5f), z = v * std::sqrt(1 - u * u * 0.5f);
                return std::pow(std::max(0.0f, 1.0f - x * x - z * z), pw);
            }
            return std::pow(std::sin(kPi * s) * std::sin(kPi * t), pw);
        };
        F2 base = [=](float s, float t) {
            float u = 2 * s - 1, v = 2 * t - 1;
            float x = u, z = v;
            if (disk) {
                x = u * std::sqrt(1 - v * v * 0.5f);
                z = v * std::sqrt(1 - u * u * 0.5f);
            }
            return vec3(x * a, h * prof(s, t), z * b);
        };
        auto amp = [=](float s, float t) {
            float pf = prof(s, t);
            float edge = 1.0f - pf;
            float fold = ridge(s * 6.0f + 4.0f, t * 6.0f, seed + uint32_t(side) * 31u, 3);
            return wr * (0.25f + 0.9f * edge * edge) * fold * sstep(0.0f, 0.18f, pf);
        };
        F2 f = displaced(base, amp, vec3(0, 0, 0));
        size_t from = dst.vertices.size();
        dst.sheet(nu, nv, f);
        metricUV(dst, from, nu, nv, base);
        for (size_t i = from; i < dst.vertices.size(); ++i) dst.vertices[i].u += uOff;
    }
}

}  // namespace

D3_MODEL(bunk_bedding, "Bedding on the bunk bed: dotted sheet, striped pillow, blue floral duvet, plush cushion", 2.04f, 1.92f, 1.06f) {
    using namespace showcase;

    Material fm;
    fm.name = "bunk_bedding/floral";
    fm.albedo = vec3(1.0f);
    fm.albedoTexture = m.texture("bunk_bedding/floral", floralAlbedo, floralHeight, 0.05f);
    fm.normalTexture = fm.albedoTexture;
    fm.uvScaleU = 1.0f / 1.2f;
    fm.uvScaleV = 1.0f / 1.2f;
    uint32_t floralMat = m.material(fm);

    Material cm;
    cm.name = "bunk_bedding/cloth";
    cm.albedo = vec3(1.0f);
    cm.albedoTexture = m.texture("bunk_bedding/cloth", clothAlbedo, clothHeight, 0.12f);
    cm.normalTexture = cm.albedoTexture;
    cm.uvScaleU = 1.0f / 2.4f;
    cm.uvScaleV = 1.0f / 2.4f;
    uint32_t clothMat = m.material(cm);

    Material bm;
    bm.name = "bunk_bedding/bluesheet";
    bm.albedo = srgb(96, 132, 190);
    bm.roughness = 0.92f;
    bm.pattern = Pattern::Fabric;
    bm.patternScale = 110.0f;
    bm.tint = srgb(80, 114, 172);
    bm.variation = 0.15f;
    uint32_t blueMat = m.material(bm);

    Material pm;
    pm.name = "bunk_bedding/plush";
    pm.albedo = srgb(222, 202, 160);
    pm.roughness = 1.0f;
    pm.pattern = Pattern::Fabric;
    pm.patternScale = 90.0f;
    pm.tint = srgb(196, 172, 136);
    pm.variation = 0.35f;
    uint32_t plushMat = m.material(pm);

    const float lowTop = 0.525f, upTop = 1.305f;

    // ---- lower bunk: rumpled dotted sheet over the whole mattress ----
    {
        MeshBuilder s;
        sheetOnMattress(s, lowTop, -0.915f, 0.915f, 0.050f, 301, 0.05f, 32, 72);
        m.b.append(s);
        m.emit(clothMat, true);
    }
    // ---- striped pillow at the ladder end, yawed and slightly propped up ----
    {
        MeshBuilder pl;
        cushion(pl, 0.26f, 0.355f, 0.100f, 0.05f, 0.34f, false, 0.012f, 311, 1.30f, 28, 36);
        pl.transform(translate({-0.60f, lowTop + 0.056f, 0.04f}) * rotateY(0.28f) * rotZ(-5.0f) * rotX(3.0f));
        m.b.append(pl);
        m.emit(clothMat, true);
    }

    // ---- upper bunk ----
    // plain blue sheet at the far end
    {
        MeshBuilder s;
        sheetOnMattress(s, upTop, 0.12f, 0.915f, 0.034f, 331, 0.0f, 32, 44);
        m.b.append(s);
        m.emit(blueMat, true);
    }
    // plush cushion leaning on the end rail
    {
        MeshBuilder c;
        cushion(c, 0.30f, 0.23f, 0.15f, 0.10f, 0.5f, true, 0.010f, 341, 0.0f, 32, 32);
        c.transform(translate({0.66f, upTop + 0.095f, -0.07f}) * rotateY(-0.35f) * rotZ(9.0f) * rotX(-4.0f));
        m.b.append(c);
        m.emit(plushMat, true);
    }
    // blue floral duvet: heaped on the ladder half, over the front rails and hanging on the front
    {
        const float xa = -0.93f, xb = 0.36f;
        F2 base = [=](float s, float t) {
            float x = xa + (xb - xa) * s;
            float env = std::pow(std::sin(kPi * s), 0.5f);
            float hf = sstep(0.16f, 0.40f, s);          // no drape over the ladder
            float n1 = tf(s, 0.2f, 9, 1, 351, 3), n2 = tf(s, 0.5f, 7, 1, 352, 3), n3 = tf(s, 0.8f, 10, 1, 353, 3);
            float n4 = tf(s, 0.35f, 8, 1, 355, 3);
            float n5 = tf(s, 0.6f, 4, 1, 356, 2);
            float yb = 0.96f + 0.30f * tf(s, 0.4f, 11, 1, 354, 3);
            std::vector<vec2> M = {
                {0.510f, yb},
                {0.506f + 0.02f * n4, yb + 0.15f},
                {0.497f + 0.04f * n1, 1.48f + 0.12f * n1},
                {0.468f, 1.725f},
                {0.33f + 0.16f * (n2 - 0.5f), 1.74f + 0.30f * (n5 - 0.35f) + 0.12f * n1},
                {0.10f + 0.18f * (n3 - 0.5f), 1.66f + 0.30f * (n5 - 0.3f) + 0.14f * n2},
                {-0.14f + 0.16f * (n1 - 0.5f), 1.50f + 0.26f * n3},
                {-0.36f, 1.38f + 0.06f * n2},
                {-0.43f, 1.318f},
            };
            std::vector<vec2> Fl;
            for (size_t i = 0; i < M.size(); ++i) {
                float k = float(i) / float(M.size() - 1);
                Fl.push_back({0.43f - 0.86f * k, 1.318f});
            }
            std::vector<vec2> C;
            for (size_t i = 0; i < M.size(); ++i) {
                float e = env * (i < 3 ? hf : (i == 3 ? 0.5f + 0.5f * hf : 1.0f));
                C.push_back({Fl[i].x + (M[i].x - Fl[i].x) * e, Fl[i].y + (M[i].y - Fl[i].y) * e});
            }
            vec2 q = catmull(C, t);
            return vec3(x + 0.05f * (1.0f - env) * (t - 0.5f), q.y, q.x);
        };
        auto amp = [=](float s, float t) {
            float x = s * 1.29f;
            float hang = 1.0f - sstep(0.0f, 0.40f, t);   // the hanging part: vertical folds
            float f1 = ridge(x * 11.0f + 1.8f * std::sin(t * 9.0f), t * 3.0f, 361, 3);
            float f2 = ridge(x * 5.0f + 3.0f * tf(s, t, 4, 4, 362, 2), t * 6.5f + 1.5f * s, 363, 3);
            float f3 = ridge(x * 2.4f + 1.5f * tf(s, t, 3, 3, 364, 2), t * 3.0f, 365, 2);
            float env = std::pow(std::sin(kPi * s), 0.5f);
            float crease = ridge(x * 7.0f + 2.5f * f3, t * 9.0f - 2.0f * s, 366, 3);
            return 0.012f + env * (0.070f * f2 * f2 + 0.050f * f3 + 0.030f * hang * f1 + 0.010f * f1 + 0.018f * crease * crease * crease);
        };
        F2 f0 = displaced(base, amp, vec3(0.0f, 1.45f, 0.0f));
        F2 f = [=](float s, float t) {
            vec3 p = f0(s, t);
            if (p.y < 1.66f && p.z > 0.425f && p.z < 0.482f) p.z = p.z < 0.452f ? 0.424f : 0.482f;
            if (p.z > -0.43f && p.z < 0.43f) p.y = std::max(p.y, 1.318f);
            return p;
        };
        m.b.sheet(80, 80, f);
        metricUV(m.b, 0, 80, 80, base);
        m.emit(floralMat, true);
    }
}
