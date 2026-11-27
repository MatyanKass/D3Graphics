// Soft things on the owner's bunk bed (photos 03/05), in the SAME frame as bunk_bed (place
// it with the same transform). Lower bunk: a fitted white sheet with small dark dots, pulled
// over the mattress with tension wrinkles at the corners and where it tucks under, and a
// striped pillow lying a little askew with a head dent and a squashed corner. Upper bunk: a
// grey-blue pillow at the ladder end, a light blue floral duvet heaped on the ladder half and
// hanging over the front guard rails, and a thin blue blanket bunched at the far end.
// The duvet and the blanket are dropped onto the bed with a small position-based cloth
// simulation at load (gravity, growth buckling, self-collision, the bed's boards and rails
// as colliders), so their folds come from gravity and contact; the duvet then gets real
// thickness (top and bottom skins tapering to a seamed edge). Prints are own designs.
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

// ---- print 1: light blue floral duvet cover, 1.2 m tile -------------------------------------
// Cornflower ground clouded with paler and deeper washes, cream-white umbel flower heads
// (own design) and scattered small florets; the cotton weave is a soft noise, no stripes.
struct Floral {
    vec3 col;
    float mask;
};
Floral floral(float u, float v) {
    float w1 = tf(u, v, 3, 3, 901, 3);
    float g = tf(u + 0.12f * (w1 - 0.5f), v + 0.12f * (w1 - 0.5f), 5, 5, 902, 4);
    float frost = tf(u + 0.28f * (g - 0.5f), v - 0.28f * (g - 0.5f), 7, 7, 903, 4);
    vec3 deep = srgb(66, 100, 156), mid = srgb(104, 140, 192), pale = srgb(160, 186, 222);
    vec3 c = mix3(deep, mid, sstep(0.30f, 0.62f, g));
    c = mix3(c, pale, 0.55f * sstep(0.52f, 0.82f, frost));
    // pebble cells: paler blobs with a soft darker rim
    float cellN = tf(u + 0.05f * (g - 0.5f), v - 0.05f * (g - 0.5f), 12, 12, 906, 3);
    float cellIn = sstep(0.58f, 0.61f, cellN);
    float cellRim = std::exp(-std::pow((cellN - 0.585f) / 0.018f, 2.0f));
    c = mix3(c, pale, 0.50f * cellIn);
    c = c * (1.0f - 0.25f * cellRim);
    // soft white veins (wide enough to stay >= 3 texels)
    float wv = tn(u * 9.0f + 6.0f * g, v * 9.0f - 6.0f * g, 9, 9, 904);
    float vein = 1.0f - std::fabs(2.0f * wv - 1.0f);
    c = mix3(c, srgb(206, 220, 236), 0.55f * sstep(0.93f, 0.985f, vein));
    float mask = 0.0f;
    // umbel flower heads: stems from a hub to 11 floret clusters, one every ~30 cm
    const int N = 4;
    float px = u * float(N), py = v * float(N);
    int ci = int(std::floor(px)), cj = int(std::floor(py));
    vec3 cream = srgb(232, 230, 220);
    for (int dj = -1; dj <= 1; ++dj)
        for (int di = -1; di <= 1; ++di) {
            int i = ci + di, j = cj + dj;
            int mi = ((i % N) + N) % N, mj = ((j % N) + N) % N;
            if (hash01(mi, mj, 911) < 0.25f) continue;
            float cx = float(i) + 0.5f + 0.55f * (hash01(mi, mj, 912) - 0.5f);
            float cy = float(j) + 0.5f + 0.55f * (hash01(mi, mj, 913) - 0.5f);
            float R = 0.30f + 0.16f * hash01(mi, mj, 915);
            float dx = px - cx, dy = py - cy;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d > R * 1.25f) continue;
            float rot = 6.2831853f * hash01(mi, mj, 914);
            c = c * (1.0f - 0.12f * (1.0f - sstep(R * 0.7f, R * 1.25f, d)));
            const int arms = 11;
            float body = 0.0f, stem = 0.0f;
            for (int a = 0; a < arms; ++a) {
                float aa = 6.2831853f * (float(a) + 0.5f * hash01(mi * 16 + a, mj, 917)) / float(arms);
                float L = R * (0.78f + 0.22f * hash01(mi * 16 + a, mj, 918));
                float ax = std::cos(aa + rot), ay = std::sin(aa + rot);
                float tproj = clampf(dx * ax + dy * ay, 0.0f, L);
                float ex = dx - ax * tproj, ey = dy - ay * tproj;
                stem = std::max(stem, 1.0f - sstep(0.007f, 0.015f, std::sqrt(ex * ex + ey * ey)));
                float tx = ax * L, ty = ay * L;
                for (int f = 0; f < 5; ++f) {
                    float fa = 2.4f * float(f) + 3.0f * float(a);
                    float rr = f ? 0.045f * R : 0.0f;
                    float fx = tx + rr * std::cos(fa);
                    float fy = ty + rr * std::sin(fa);
                    float dd = (dx - fx) * (dx - fx) + (dy - fy) * (dy - fy);
                    body = std::max(body, 1.0f - sstep(0.00022f, 0.00060f, dd));
                }
            }
            float hub = 1.0f - sstep(R * 0.04f, R * 0.09f, d);
            body = std::max(body, hub);
            c = mix3(c, cream * 0.92f, 0.65f * stem);
            c = mix3(c, cream, 0.92f * body);
            mask = std::max(mask, std::max(body, 0.5f * stem));
        }
    // scattered small florets between the heads
    const int M = 20;
    float qx = u * float(M), qy = v * float(M);
    int bi = int(std::floor(qx)), bj = int(std::floor(qy));
    for (int dj = -1; dj <= 1; ++dj)
        for (int di = -1; di <= 1; ++di) {
            int i = bi + di, j = bj + dj;
            int mi = ((i % M) + M) % M, mj = ((j % M) + M) % M;
            if (hash01(mi, mj, 921) < 0.75f) continue;
            float cx = float(i) + 0.5f + 0.7f * (hash01(mi, mj, 922) - 0.5f);
            float cy = float(j) + 0.5f + 0.7f * (hash01(mi, mj, 923) - 0.5f);
            for (int k = 0; k < 4; ++k) {
                float ox = (hash01(mi * 5 + k, mj, 924) - 0.5f) * 0.7f, oy = (hash01(mi * 5 + k, mj, 925) - 0.5f) * 0.7f;
                float d2 = (qx - cx - ox) * (qx - cx - ox) + (qy - cy - oy) * (qy - cy - oy);
                float in = 1.0f - sstep(0.005f, 0.013f, d2);
                c = mix3(c, cream * 0.92f, 0.85f * in);
                mask = std::max(mask, in * 0.5f);
            }
        }
    float weave = 0.95f + 0.06f * tn(u * 200.0f, v * 200.0f, 200, 200, 930);
    return {c * weave, mask};
}
vec4 floralAlbedo(float u, float v) {
    Floral f = floral(u, v);
    // cotton: matte, a touch smoother on the printed (ink-filled) areas, pilled spots rougher
    float rough = 0.90f - 0.06f * f.mask + 0.06f * (tf(u, v, 24, 24, 931, 2) - 0.5f);
    return vec4(f.col.x, f.col.y, f.col.z, rough);
}
float floralHeight(float u, float v) {
    // weave grain plus soft crinkles of a cover that has been slept in
    float crinkle = 1.0f - std::fabs(2.0f * tf(u, v, 10, 10, 935, 3) - 1.0f);
    return 0.45f + 0.10f * floral(u, v).mask + 0.08f * tn(u * 200.0f, v * 200.0f, 200, 200, 930) + 0.20f * crinkle * crinkle;
}

// ---- print 2 (one tile, 2.4 m): left half = white sheet with small dark dots, right half =
// white/grey-blue striped pillow case with an inked branch-and-bird doodle (own design) ----
vec4 clothAlbedo(float u, float v) {
    float weave = 0.95f + 0.05f * tn(u * 256.0f, v * 256.0f, 256, 256, 941);
    if (u < 0.5f) {
        vec3 c = srgb(232, 230, 222);
        c = c * (0.97f + 0.05f * tf(u, v, 6, 6, 942, 3));
        const int N = 60;  // 4 cm cells
        float px = u * float(N), py = v * float(N);
        int ci = int(std::floor(px)), cj = int(std::floor(py));
        for (int dj = -1; dj <= 1; ++dj)
            for (int di = -1; di <= 1; ++di) {
                int i = ci + di, j = cj + dj;
                int mi = ((i % N) + N) % N, mj = ((j % N) + N) % N;
                if (hash01(mi, mj, 943) < 0.45f) continue;
                float cx = float(i) + 0.5f + 0.7f * (hash01(mi, mj, 944) - 0.5f);
                float cy = float(j) + 0.5f + 0.7f * (hash01(mi, mj, 945) - 0.5f);
                float R = 0.10f + 0.05f * hash01(mi, mj, 946);
                float d = std::sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy));
                float k = 1.0f - sstep(R * 0.7f, R * 1.25f, d);
                c = mix3(c, srgb(44, 56, 92), 0.85f * k);
            }
        c = c * weave;
        return vec4(c.x, c.y, c.z, 0.9f);
    }
    // stripes run along u (local x of the pillow), 1.2 cm period: fine grey-blue lines
    float sp = v * 200.0f;
    float pos = sp - std::floor(sp);
    vec3 cream = srgb(228, 226, 218), blue = srgb(128, 146, 172), light = srgb(184, 194, 208);
    vec3 c = cream;
    c = mix3(c, blue, sstep(0.08f, 0.16f, pos) * (1.0f - sstep(0.36f, 0.44f, pos)));
    c = mix3(c, light, sstep(0.62f, 0.68f, pos) * (1.0f - sstep(0.80f, 0.86f, pos)));
    {
        float x = u * 2.4f - 1.56f, y = v * 2.4f - 0.34f;   // metres from the doodle centre
        float by = 0.035f * std::sin(x * 17.0f) - 0.01f * x;
        float stroke = 1.0f - sstep(0.0022f, 0.0036f, std::fabs(y - by));
        stroke *= 1.0f - sstep(0.15f, 0.17f, std::fabs(x));
        float ink = stroke;
        for (int i = 0; i < 6; ++i) {
            float lx = -0.12f + 0.045f * float(i), ly = 0.035f * std::sin(lx * 17.0f) - 0.01f * lx;
            float sgn = (i & 1) ? 1.0f : -1.0f;
            float dx = x - lx - 0.012f, dy = y - ly - sgn * 0.016f;
            float d = (dx * dx) / (0.016f * 0.016f) + (dy * dy) / (0.007f * 0.007f);
            ink = std::max(ink, 1.0f - sstep(0.7f, 1.0f, d));
        }
        float bx = x - 0.045f, byy = y - by - 0.03f;
        float body = (bx * bx) / (0.030f * 0.030f) + (byy * byy) / (0.017f * 0.017f);
        float hx = bx - 0.028f, hy = byy - 0.010f;
        float head = (hx * hx + hy * hy) / (0.012f * 0.012f);
        float tx = bx + 0.04f, ty = byy + 0.006f;
        float tail = (tx * tx) / (0.026f * 0.026f) + (ty * ty) / (0.006f * 0.006f);
        ink = std::max(ink, 1.0f - sstep(0.8f, 1.0f, std::min(body, std::min(head, tail))));
        c = mix3(c, srgb(58, 68, 94), 0.85f * ink);
    }
    c = c * (0.96f + 0.06f * tf(u, v, 5, 5, 947, 3)) * weave;
    return vec4(c.x, c.y, c.z, 0.88f);
}
float clothHeight(float u, float v) {
    float crinkle = 1.0f - std::fabs(2.0f * tf(u, v, 16, 16, 948, 3) - 1.0f);
    return 0.5f + 0.05f * tn(u * 256.0f, v * 256.0f, 256, 256, 941) + 0.12f * crinkle * crinkle;
}

// ---- grids ----------------------------------------------------------------------------------
using F2 = std::function<vec3(float, float)>;

struct Grid {
    int nu = 0, nv = 0;
    std::vector<vec3> p;
    Grid() = default;
    Grid(int u, int v) : nu(u), nv(v), p(size_t(u * v)) {}
    vec3& at(int i, int j) { return p[size_t(j * nu + i)]; }
    vec3 at(int i, int j) const {
        i = std::clamp(i, 0, nu - 1);
        j = std::clamp(j, 0, nv - 1);
        return p[size_t(j * nu + i)];
    }
    vec3 normal(int i, int j) const {
        vec3 ds = at(i + 1, j) - at(i - 1, j), dt = at(i, j + 1) - at(i, j - 1);
        return normalize(cross(ds, dt));
    }
};
// Catmull-Rom interpolation at fractional grid coordinates.
vec3 sampleGrid(const Grid& g, float fi, float fj) {
    int i1 = std::clamp(int(std::floor(fi)), 0, g.nu - 2), j1 = std::clamp(int(std::floor(fj)), 0, g.nv - 2);
    float a = fi - float(i1), b = fj - float(j1);
    auto w = [](float t, float* o) {
        float t2 = t * t, t3 = t2 * t;
        o[0] = 0.5f * (-t3 + 2 * t2 - t);
        o[1] = 0.5f * (3 * t3 - 5 * t2 + 2);
        o[2] = 0.5f * (-3 * t3 + 4 * t2 + t);
        o[3] = 0.5f * (t3 - t2);
    };
    float wa[4], wb[4];
    w(a, wa);
    w(b, wb);
    vec3 r(0.0f);
    for (int l = 0; l < 4; ++l)
        for (int k = 0; k < 4; ++k) r += g.at(i1 - 1 + k, j1 - 1 + l) * (wa[k] * wb[l]);
    return r;
}
Grid upsample(const Grid& g, int k) {
    Grid o((g.nu - 1) * k + 1, (g.nv - 1) * k + 1);
    for (int j = 0; j < o.nv; ++j)
        for (int i = 0; i < o.nu; ++i) o.at(i, j) = sampleGrid(g, float(i) / float(k), float(j) / float(k));
    return o;
}
// Emits a grid as triangles with normals from the grid; `flip` reverses the facing.
void emitGrid(MeshBuilder& b, const Grid& g, const std::function<vec2(int, int)>& uv, bool flip) {
    uint32_t b0 = uint32_t(b.vertices.size());
    for (int j = 0; j < g.nv; ++j)
        for (int i = 0; i < g.nu; ++i) {
            vec3 p = g.at(i, j), n = g.normal(i, j);
            if (flip) n = -n;
            vec2 t = uv(i, j);
            b.vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, t.x, t.y});
        }
    uint32_t w = uint32_t(g.nu);
    for (int j = 0; j + 1 < g.nv; ++j)
        for (int i = 0; i + 1 < g.nu; ++i) {
            uint32_t a = b0 + uint32_t(j) * w + uint32_t(i), c1 = a + 1, c = a + w, d = c + 1;
            if (!flip) b.indices.insert(b.indices.end(), {a, c1, d, a, d, c});
            else b.indices.insert(b.indices.end(), {a, d, c1, a, c, d});
        }
}
// Closed loop along the border of a grid (for hems and seams).
std::vector<vec3> borderLoop(const Grid& g, const std::function<vec3(int, int)>& pt) {
    std::vector<vec3> L;
    for (int i = 0; i < g.nu - 1; ++i) L.push_back(pt(i, 0));
    for (int j = 0; j < g.nv - 1; ++j) L.push_back(pt(g.nu - 1, j));
    for (int i = g.nu - 1; i > 0; --i) L.push_back(pt(i, g.nv - 1));
    for (int j = g.nv - 1; j > 0; --j) L.push_back(pt(0, j));
    L.push_back(L.front());
    return L;
}

// ---- position-based cloth -------------------------------------------------------------------
struct RBox {
    vec3 mn, mx;
    float r;
};
float sdRBox(const RBox& b, vec3 p, vec3& n) {
    vec3 c = (b.mn + b.mx) * 0.5f, h = (b.mx - b.mn) * 0.5f - vec3(b.r);
    vec3 d = p - c;
    vec3 q(std::fabs(d.x) - h.x, std::fabs(d.y) - h.y, std::fabs(d.z) - h.z);
    vec3 qo(std::max(q.x, 0.0f), std::max(q.y, 0.0f), std::max(q.z, 0.0f));
    float lo = length(qo);
    if (lo > 1e-7f) {
        n = vec3(d.x < 0 ? -qo.x : qo.x, d.y < 0 ? -qo.y : qo.y, d.z < 0 ? -qo.z : qo.z) / lo;
        return lo - b.r;
    }
    int ax = (q.x > q.y && q.x > q.z) ? 0 : (q.y > q.z ? 1 : 2);
    n = vec3(0.0f);
    n[ax] = d[ax] < 0 ? -1.0f : 1.0f;
    return q[ax] - b.r;
}

struct ClothCfg {
    int nu = 30, nv = 42;
    float Lu = 1.4f, Lv = 2.0f;     // rest size, m
    float g0 = 0.75f;               // initial rest-length scale (grows to 1: buckling)
    int growSteps = 260, steps = 620, iters = 10;
    float rad = 0.018f;             // collision radius against the bed (half thickness)
    float dmin = 0.034f;            // min distance between non-adjacent particles
    float shearK = 0.5f, bendK = 0.10f, mu = 0.55f, damp = 0.985f;
    std::vector<RBox> col;
    std::vector<vec3> obstacles;    // static spheres (another cloth already settled)
    float obstR = 0.03f;
};

Grid simulate(const ClothCfg& c, const F2& init) {
    const int N = c.nu * c.nv;
    Grid g(c.nu, c.nv);
    for (int j = 0; j < c.nv; ++j)
        for (int i = 0; i < c.nu; ++i) g.at(i, j) = init(float(i) / float(c.nu - 1), float(j) / float(c.nv - 1));
    std::vector<vec3>& x = g.p;
    std::vector<vec3> prev = x;
    struct Con {
        int a, b;
        float rest, k;
    };
    std::vector<Con> cons;
    const float du = c.Lu / float(c.nu - 1), dv = c.Lv / float(c.nv - 1), dd = std::sqrt(du * du + dv * dv);
    auto id = [&](int i, int j) { return j * c.nu + i; };
    for (int j = 0; j < c.nv; ++j)
        for (int i = 0; i < c.nu; ++i) {
            if (i + 1 < c.nu) cons.push_back({id(i, j), id(i + 1, j), du, 1.0f});
            if (j + 1 < c.nv) cons.push_back({id(i, j), id(i, j + 1), dv, 1.0f});
            if (i + 1 < c.nu && j + 1 < c.nv) {
                cons.push_back({id(i, j), id(i + 1, j + 1), dd, c.shearK});
                cons.push_back({id(i + 1, j), id(i, j + 1), dd, c.shearK});
            }
            if (i + 2 < c.nu) cons.push_back({id(i, j), id(i + 2, j), 2 * du, c.bendK});
            if (j + 2 < c.nv) cons.push_back({id(i, j), id(i, j + 2), 2 * dv, c.bendK});
        }
    // static obstacle hash
    const int T = 1 << 13;
    auto key = [&](int a, int b, int d) {
        uint32_t h = uint32_t(a) * 73856093u ^ uint32_t(b) * 19349663u ^ uint32_t(d) * 83492791u;
        return int(h & uint32_t(T - 1));
    };
    std::vector<int> oHead(T, -1), oNext(c.obstacles.size(), -1);
    const float ocs = c.obstR + c.rad;
    for (size_t k = 0; k < c.obstacles.size(); ++k) {
        vec3 p = c.obstacles[k];
        int kk = key(int(std::floor(p.x / ocs)), int(std::floor(p.y / ocs)), int(std::floor(p.z / ocs)));
        oNext[k] = oHead[size_t(kk)];
        oHead[size_t(kk)] = int(k);
    }
    std::vector<int> head(T), next(size_t(N));
    const float dt = 1.0f / 150.0f;
    const vec3 grav(0.0f, -9.81f * dt * dt, 0.0f);
    const float cs = c.dmin;
    for (int step = 0; step < c.steps; ++step) {
        float gr = step < c.growSteps ? c.g0 + (1.0f - c.g0) * sstep(0.0f, 1.0f, float(step) / float(c.growSteps)) : 1.0f;
        for (int i = 0; i < N; ++i) {
            vec3 v = (x[size_t(i)] - prev[size_t(i)]) * c.damp;
            prev[size_t(i)] = x[size_t(i)];
            x[size_t(i)] += v + grav;
        }
        for (int it = 0; it < c.iters; ++it)
            for (const Con& k : cons) {
                vec3 d = x[size_t(k.b)] - x[size_t(k.a)];
                float L = length(d);
                if (L < 1e-7f) continue;
                vec3 corr = d * (0.5f * k.k * (L - k.rest * gr) / L);
                x[size_t(k.a)] += corr;
                x[size_t(k.b)] -= corr;
            }
        // self-collision (non-adjacent particles keep the cloth thickness apart)
        std::fill(head.begin(), head.end(), -1);
        for (int i = 0; i < N; ++i) {
            vec3 p = x[size_t(i)];
            int kk = key(int(std::floor(p.x / cs)), int(std::floor(p.y / cs)), int(std::floor(p.z / cs)));
            next[size_t(i)] = head[size_t(kk)];
            head[size_t(kk)] = i;
        }
        for (int i = 0; i < N; ++i) {
            vec3 p = x[size_t(i)];
            int cx = int(std::floor(p.x / cs)), cy = int(std::floor(p.y / cs)), cz = int(std::floor(p.z / cs));
            int iu = i % c.nu, iv = i / c.nu;
            for (int a = -1; a <= 1; ++a)
                for (int b = -1; b <= 1; ++b)
                    for (int e = -1; e <= 1; ++e)
                        for (int j = head[size_t(key(cx + a, cy + b, cz + e))]; j >= 0; j = next[size_t(j)]) {
                            if (j <= i) continue;
                            int ju = j % c.nu, jv = j / c.nu;
                            if (std::abs(iu - ju) <= 1 && std::abs(iv - jv) <= 1) continue;
                            vec3 d = x[size_t(j)] - x[size_t(i)];
                            float d2 = dot(d, d);
                            if (d2 >= cs * cs || d2 < 1e-12f) continue;
                            float L = std::sqrt(d2);
                            vec3 corr = d * (0.5f * (cs - L) / L);
                            x[size_t(i)] -= corr;
                            x[size_t(j)] += corr;
                        }
        }
        // colliders with friction
        for (int i = 0; i < N; ++i) {
            vec3& p = x[size_t(i)];
            bool hit = false;
            vec3 hn(0.0f);
            for (const RBox& bx : c.col) {
                vec3 n;
                float d = sdRBox(bx, p, n);
                if (d < c.rad) {
                    p += n * (c.rad - d);
                    hit = true;
                    hn = n;
                }
            }
            if (!c.obstacles.empty()) {
                int cx = int(std::floor(p.x / ocs)), cy = int(std::floor(p.y / ocs)), cz = int(std::floor(p.z / ocs));
                for (int a = -1; a <= 1; ++a)
                    for (int b = -1; b <= 1; ++b)
                        for (int e = -1; e <= 1; ++e)
                            for (int k = oHead[size_t(key(cx + a, cy + b, cz + e))]; k >= 0; k = oNext[size_t(k)]) {
                                vec3 d = p - c.obstacles[size_t(k)];
                                float L = length(d);
                                if (L < ocs && L > 1e-7f) {
                                    hn = d / L;
                                    p += hn * (ocs - L);
                                    hit = true;
                                }
                            }
            }
            if (p.y < c.rad) {
                p.y = c.rad;
                hit = true;
                hn = vec3(0, 1, 0);
            }
            if (hit) {
                vec3 mv = p - prev[size_t(i)];
                vec3 tang = mv - hn * dot(mv, hn);
                p -= tang * c.mu;
            }
        }
    }
    // relax the particle jitter a little (keeps the folds)
    for (int pass = 0; pass < 2; ++pass) {
        Grid s = g;
        for (int j = 0; j < c.nv; ++j)
            for (int i = 0; i < c.nu; ++i) {
                vec3 avg = (g.at(i - 1, j) + g.at(i + 1, j) + g.at(i, j - 1) + g.at(i, j + 1)) * 0.25f;
                s.at(i, j) = g.at(i, j) * 0.7f + avg * 0.3f;
            }
        g = s;
    }
    return g;
}

// The bunk bed's boards, rails, posts, ladder and the upper mattress (bunk_bed frame).
std::vector<RBox> upperBunkColliders() {
    std::vector<RBox> c;
    c.push_back({{-0.92f, 1.165f, -0.431f}, {0.92f, 1.305f, 0.431f}, 0.036f});        // mattress
    c.push_back({{-0.95f, 1.06f, 0.435f}, {0.95f, 1.24f, 0.47f}, 0.004f});             // boards
    c.push_back({{-0.95f, 1.06f, -0.47f}, {0.95f, 1.24f, -0.435f}, 0.004f});
    c.push_back({{0.92f, 1.06f, -0.435f}, {0.95f, 1.24f, 0.435f}, 0.004f});
    c.push_back({{-0.95f, 1.06f, -0.435f}, {-0.92f, 1.24f, 0.435f}, 0.004f});
    const float rails[2][2] = {{1.40f, 1.47f}, {1.555f, 1.635f}};
    for (const auto& r : rails) {
        c.push_back({{-0.615f, r[0], 0.433f}, {0.95f, r[1], 0.465f}, 0.004f});
        c.push_back({{-0.95f, r[0], -0.465f}, {0.95f, r[1], -0.433f}, 0.004f});
        c.push_back({{0.92f, r[0], -0.385f}, {0.95f, r[1], 0.385f}, 0.004f});
        c.push_back({{-0.95f, r[0], -0.385f}, {-0.92f, r[1], 0.385f}, 0.004f});
    }
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        float x0 = sx > 0 ? 0.95f : -1.02f, z0 = sz > 0 ? 0.40f : -0.47f;
        c.push_back({{x0, 0.0f, z0}, {x0 + 0.07f, 1.70f, z0 + 0.07f}, 0.009f});
    }
    c.push_back({{-0.665f, 1.24f, 0.431f}, {-0.615f, 1.635f, 0.466f}, 0.005f});          // rail end post
    c.push_back({{-0.665f, 0.28f, 0.47f}, {-0.615f, 1.305f, 0.496f}, 0.005f});           // ladder stile
    for (int k = 0; k < 4; ++k) {
        float y = 0.50f + 0.22f * float(k);
        c.push_back({{-0.95f, y - 0.027f, 0.47f}, {-0.665f, y + 0.027f, 0.494f}, 0.004f});
    }
    c.push_back({{-0.95f, 0.28f, 0.435f}, {0.95f, 0.44f, 0.47f}, 0.004f});              // lower front board
    return c;
}

// ---- fitted sheet on a mattress (procedural: taut, tension wrinkles at corners and edges) ----
// The flat sheet domain (X, Z) wraps over the mattress's rounded rim and down its sides, so
// the print stays metric while the corners gather.
void fittedSheet(MeshBuilder& dst, float top, uint32_t seed, int nu, int nv) {
    const float hx = 0.92f, hz = 0.431f, rc = 0.036f, cl = 0.0025f, rcs = rc + cl, drop = 0.075f;
    const float A = hx - rc, B = hz - rc, arc = rcs * 0.5f * kPi;
    const float Xh = A + arc + drop, Zh = B + arc + drop;
    Grid g(nu + 1, nv + 1);
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            float X = -Xh + 2 * Xh * float(i) / float(nu), Z = -Zh + 2 * Zh * float(j) / float(nv);
            float qx = std::max(std::fabs(X) - A, 0.0f), qz = std::max(std::fabs(Z) - B, 0.0f);
            float e = std::sqrt(qx * qx + qz * qz);
            vec3 p, n;
            if (e < 1e-6f) {
                p = vec3(X, top + cl, Z);
                n = vec3(0, 1, 0);
            } else {
                float sx = X < 0 ? -1.0f : 1.0f, sz = Z < 0 ? -1.0f : 1.0f;
                float dx = qx / e, dz = qz / e;
                float off, y;
                if (e < arc) {
                    float th = e / rcs;
                    off = rcs * std::sin(th);
                    y = top - rc + rcs * std::cos(th);
                    n = vec3(sx * dx * std::sin(th), std::cos(th), sz * dz * std::sin(th));
                } else {
                    off = rcs;
                    y = top - rc - (e - arc);
                    n = vec3(sx * dx, 0, sz * dz);
                }
                p = vec3(qx > 0 ? sx * (A + dx * off) : X, y, qz > 0 ? sz * (B + dz * off) : Z);
            }
            // displacement (outwards only): broad soft rumple, a few slept-in creases,
            // diagonal tension wrinkles from the corners, pull wrinkles across the long edges
            float onTop = 1.0f - sstep(0.0f, arc, e);
            float rumple = fbm2(X * 2.6f, Z * 2.6f, seed, 3);
            float a = 0.004f * rumple * rumple * 2.0f;
            float cr = 1.0f - std::fabs(2.0f * fbm2(X * 1.6f + 0.7f * rumple, Z * 3.4f, seed + 5u, 3) - 1.0f);
            a += 0.007f * std::pow(cr, 6.0f) * onTop;
            float cr2 = 1.0f - std::fabs(2.0f * fbm2(X * 4.5f - 1.3f, Z * 2.2f + 0.8f * rumple, seed + 9u, 2) - 1.0f);
            a += 0.004f * std::pow(cr2, 8.0f) * onTop;
            for (int k = 0; k < 4; ++k) {
                float cx = (k & 1) ? A : -A, cz = (k & 2) ? B : -B;
                float rx = X - cx, rz = Z - cz;
                float d = std::sqrt(rx * rx + rz * rz);
                float ph = std::atan2(rz, rx);
                float w = std::cos(ph * 9.0f + 3.0f * noise2(d * 6.0f, float(k), seed + 13u) + float(k));
                w = std::pow(std::max(w, 0.0f), 3.0f);
                a += 0.006f * w * std::exp(-d / 0.16f) * sstep(0.01f, 0.06f, d);
            }
            {
                float ex = std::fabs(X) - A, ez = std::fabs(Z) - B;
                float ed = e > 0.0f ? e : std::max(ex, ez);
                float edgeBand = sstep(-0.07f, 0.0f, ed) * (1.0f - sstep(arc, arc + 0.04f, ed));
                float along = ez > ex ? X : Z;
                float w = std::cos(along * 62.0f + 4.0f * noise2(along * 5.0f, Z, seed + 17u));
                a += 0.0035f * std::pow(std::max(w, 0.0f), 4.0f) * edgeBand * (0.5f + noise2(along * 3.0f, 1.0f, seed + 19u));
            }
            g.at(i, j) = p + n * a;
        }
    emitGrid(dst, g, [&](int i, int j) { return vec2{float(i) / float(nu) * 2 * Xh, float(j) / float(nv) * 2 * Zh}; }, true);
}

// ---- pillow: two puffy skins joined at a seam, casually lived-in ------------------------------
// Local frame: centred, plan a (x) by c (z) half sizes, bottom resting on y = 0.
struct PillowCfg {
    float a = 0.25f, c = 0.35f, H = 0.085f, Hb = 0.03f;
    vec2 dent{0.04f, -0.05f};
    float dentDepth = 0.035f;
    vec2 squash{1.0f, 1.0f};    // corner (sign x, sign z) that is squashed and curled
    uint32_t seed = 1;
    int nu = 24, nv = 32;
    float uOff = 0.0f;
};
void pillow(MeshBuilder& dst, const PillowCfg& P) {
    auto shape = [&](float s, float t, float side) {
        float u = 2 * s - 1, v = 2 * t - 1;
        float f = std::max(0.0f, (1.0f - std::pow(std::fabs(u), 3.2f)) * (1.0f - std::pow(std::fabs(v), 3.2f)));
        // stuffed: the edges pull in at their middles
        float x = u * P.a * (1.0f - 0.07f * (1.0f - v * v)), z = v * P.c * (1.0f - 0.05f * (1.0f - u * u));
        // squashed corner: flattened, the tip curls up and folds in a little
        float cu = u * P.squash.x, cv = v * P.squash.y;
        float k = std::exp(-((1 - cu) * (1 - cu) + (1 - cv) * (1 - cv)) / 0.18f);
        float h;
        if (side > 0) {
            h = P.H * std::pow(f, 0.55f);
            float dx = x - P.dent.x, dz = z - P.dent.y;
            h -= P.dentDepth * std::exp(-(dx * dx / 0.016f + dz * dz / 0.024f)) * f;
            h = h * (1.0f - 0.55f * k);
        } else {
            h = -P.Hb * std::pow(f, 0.25f) * (1.0f - 0.4f * k);
        }
        float curl = 0.05f * k * k;
        x -= P.squash.x * 0.03f * k * k;
        z -= P.squash.y * 0.02f * k * k;
        // wrinkles radiating from the four corners and a crease across the top
        float wr = 0.0f;
        for (int q = 0; q < 4; ++q) {
            float sx = (q & 1) ? 1.0f : -1.0f, sz = (q & 2) ? 1.0f : -1.0f;
            float rx = x - sx * P.a, rz = z - sz * P.c;
            float d = std::sqrt(rx * rx + rz * rz);
            float ph = std::atan2(rz, rx);
            float w = std::cos(ph * 11.0f + 2.5f * noise2(d * 9.0f, float(q) + side, P.seed + 3u));
            wr += std::pow(std::max(w, 0.0f), 3.0f) * std::exp(-d / 0.09f) * sstep(0.01f, 0.05f, d);
        }
        float cr = 1.0f - std::fabs(2.0f * fbm2(x * 6.0f + 1.0f, z * 2.5f, P.seed + uint32_t(side > 0 ? 7 : 11), 2) - 1.0f);
        h += side * (0.006f * wr + 0.006f * std::pow(cr, 5.0f) * f);
        return vec3(x, h + P.Hb + curl, z);
    };
    for (int side = 0; side < 2; ++side) {
        float sg = side ? -1.0f : 1.0f;
        Grid g(P.nu + 1, P.nv + 1);
        for (int j = 0; j <= P.nv; ++j)
            for (int i = 0; i <= P.nu; ++i) g.at(i, j) = shape(float(i) / float(P.nu), float(j) / float(P.nv), sg);
        emitGrid(dst, g, [&](int i, int j) { return vec2{P.uOff + float(i) / float(P.nu) * 2 * P.a, float(j) / float(P.nv) * 2 * P.c}; }, side == 0);
        if (side == 0) {
            // seam bead around the rim
            std::vector<vec3> L = borderLoop(g, [&](int i, int j) { return g.at(i, j); });
            MeshBuilder t;
            t.tube(L, 0.0035f, 6, false);
            for (auto& v : t.vertices) { v.u = P.uOff + 0.01f; v.v = v.v * 0.3f; }
            dst.append(t);
        }
    }
}

// Thick cloth from a simulated mid-surface: top and bottom skins `H` apart that taper to a
// seamed edge, plus fine creases. UVs metric on the rest shape.
void thickCloth(MeshBuilder& dst, const Grid& mid, float Lu, float Lv, float H, float hem, uint32_t seed, float uOff) {
    Grid q = upsample(mid, 2);
    Grid top(q.nu, q.nv), bot(q.nu, q.nv);
    for (int j = 0; j < q.nv; ++j)
        for (int i = 0; i < q.nu; ++i) {
            float s = float(i) / float(q.nu - 1), t = float(j) / float(q.nv - 1);
            float de = std::min(std::min(s * Lu, (1 - s) * Lu), std::min(t * Lv, (1 - t) * Lv));
            float h = H * (0.8f + 0.45f * fbm2(s * Lu * 3.0f, t * Lv * 3.0f, seed, 2));
            h = std::max(hem, h * std::pow(sstep(0.0f, 0.09f, de), 0.6f));
            vec3 n = q.normal(i, j);
            float cr = 1.0f - std::fabs(2.0f * fbm2(s * Lu * 5.0f, t * Lv * 3.5f, seed + 3u, 2) - 1.0f);
            vec3 m = q.at(i, j) + n * (0.006f * std::pow(cr, 4.0f) * sstep(0.0f, 0.05f, de));
            top.at(i, j) = m + n * (0.5f * h);
            bot.at(i, j) = m - n * (0.5f * h);
        }
    auto uv = [&](int i, int j) { return vec2{uOff + float(i) / float(q.nu - 1) * Lu, float(j) / float(q.nv - 1) * Lv}; };
    emitGrid(dst, top, uv, false);
    emitGrid(dst, bot, uv, true);
    std::vector<vec3> L = borderLoop(q, [&](int i, int j) { return (top.at(i, j) + bot.at(i, j)) * 0.5f; });
    MeshBuilder t;
    t.tube(L, hem, 6, false);
    for (auto& v : t.vertices) { v.u = uOff + v.v; v.v = 0.02f; }
    dst.append(t);
}

}  // namespace

D3_MODEL(bunk_bedding, "Bedding on the bunk bed: dotted fitted sheet, two pillows, blue floral duvet, blanket", 2.04f, 1.85f, 1.06f) {
    using namespace showcase;

    Material fm;
    fm.name = "bunk_bedding/floral";
    fm.albedo = vec3(1.0f);
    fm.albedoTexture = m.texture("bunk_bedding/floral", floralAlbedo, floralHeight, 0.08f);
    fm.normalTexture = fm.albedoTexture;
    fm.uvScaleU = 1.0f / 1.2f;
    fm.uvScaleV = 1.0f / 1.2f;
    fm.transmission = 0.08f;
    uint32_t floralMat = m.material(fm);

    Material cm;
    cm.name = "bunk_bedding/cloth";
    cm.albedo = vec3(1.0f);
    cm.albedoTexture = m.texture("bunk_bedding/cloth", clothAlbedo, clothHeight, 0.10f);
    cm.normalTexture = cm.albedoTexture;
    cm.uvScaleU = 1.0f / 2.4f;
    cm.uvScaleV = 1.0f / 2.4f;
    uint32_t clothMat = m.material(cm);

    Material bm;   // thin cotton blanket, washed-out blue
    bm.name = "bunk_bedding/blanket";
    bm.albedo = srgb(118, 150, 196);
    bm.roughness = 0.93f;
    bm.pattern = Pattern::Fabric;
    bm.patternScale = 140.0f;
    bm.tint = srgb(100, 132, 180);
    bm.variation = 0.12f;
    bm.transmission = 0.25f;
    uint32_t blanketMat = m.material(bm);

    Material gm;   // plain grey-blue pillow case on the upper bunk
    gm.name = "bunk_bedding/greyblue";
    gm.albedo = srgb(150, 166, 184);
    gm.roughness = 0.9f;
    gm.pattern = Pattern::Fabric;
    gm.patternScale = 160.0f;
    gm.tint = srgb(132, 148, 168);
    gm.variation = 0.15f;
    uint32_t greyMat = m.material(gm);

    const float lowTop = 0.525f, upTop = 1.305f;

    // ---- lower bunk: fitted dotted sheet ----
    {
        MeshBuilder s;
        fittedSheet(s, lowTop, 301, 96, 52);
        m.b.append(s);
        m.emit(clothMat, true);
    }
    // ---- striped pillow at the ladder end: askew, off-centre, head dent, one corner squashed ----
    {
        PillowCfg P;
        P.a = 0.25f;
        P.c = 0.35f;
        P.H = 0.090f;
        P.Hb = 0.028f;
        P.dent = {0.03f, 0.06f};
        P.squash = {1.0f, 1.0f};
        P.seed = 311;
        P.uOff = 1.40f;
        MeshBuilder pl;
        pillow(pl, P);
        pl.transform(translate({-0.62f, lowTop + 0.002f, -0.03f}) * rotateY(0.21f) * rotZ(-3.0f) * rotX(2.0f));
        m.b.append(pl);
        m.emit(clothMat, true);
    }

    // ---- upper bunk: grey-blue pillow at the ladder end, partly under the duvet ----
    {
        PillowCfg P;
        P.a = 0.24f;
        P.c = 0.34f;
        P.H = 0.080f;
        P.Hb = 0.026f;
        P.dent = {-0.02f, -0.07f};
        P.dentDepth = 0.03f;
        P.squash = {-1.0f, 1.0f};
        P.seed = 321;
        MeshBuilder pl;
        pillow(pl, P);
        pl.transform(translate({-0.66f, upTop + 0.002f, -0.10f}) * rotateY(-0.12f) * rotX(-2.0f));
        m.b.append(pl);
        m.emit(greyMat, true);
    }

    std::vector<RBox> col = upperBunkColliders();
    col.push_back({{-0.92f, upTop - 0.01f, -0.46f}, {-0.40f, upTop + 0.105f, 0.25f}, 0.045f});   // that pillow

    // ---- blue floral duvet (1.45 x 2.0 m, ~3.5 cm thick): heaped on the ladder half, spilling
    // over the front guard rails and the ladder opening ----
    Grid duvet;
    {
        ClothCfg c;
        c.nu = 30;
        c.nv = 42;
        c.Lu = 1.45f;
        c.Lv = 2.0f;
        c.col = col;
        // initial: a shortened duvet hung over the front rail, the rest lying back over the bed
        const std::vector<vec2> path = {{0.52f, 1.26f}, {0.52f, 1.68f}, {0.40f, 1.72f}, {0.12f, 1.56f}, {-0.18f, 1.50f}, {-0.30f, 1.62f}};
        std::vector<float> acc(path.size(), 0.0f);
        for (size_t i = 1; i < path.size(); ++i) acc[i] = acc[i - 1] + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y);
        c.g0 = acc.back() / c.Lv;
        const float g0 = c.g0;
        auto init = [&](float s, float t) {
            float d = t * acc.back();
            size_t i = 1;
            while (i + 1 < path.size() && acc[i] < d) ++i;
            float k = (d - acc[i - 1]) / std::max(acc[i] - acc[i - 1], 1e-6f);
            vec2 q{path[i - 1].x + (path[i].x - path[i - 1].x) * k, path[i - 1].y + (path[i].y - path[i - 1].y) * k};
            // skewed (yawed) and gently undulating so the buckling has a direction
            float x = -0.90f + 0.10f * (1.0f - t) + s * c.Lu * g0 * (0.95f + 0.05f * t);
            float n1 = fbm2(s * 4.0f, t * 5.0f, 371, 3) - 0.5f, n2 = fbm2(s * 3.0f + 7.0f, t * 4.0f, 372, 3) - 0.5f;
            float vert = q.y > 1.66f || q.x < 0.45f ? 1.0f : 0.0f;
            return vec3(x + 0.03f * n2, q.y + 0.05f * n1 * vert, q.x + 0.05f * n1 * (1.0f - vert));
        };
        duvet = simulate(c, init);
        MeshBuilder d;
        thickCloth(d, duvet, c.Lu, c.Lv, 0.034f, 0.0035f, 381, 0.0f);
        m.b.append(d);
        m.emit(floralMat, false);
    }

    // ---- thin blue blanket bunched at the far end of the upper bunk ----
    {
        ClothCfg c;
        c.nu = 22;
        c.nv = 30;
        c.Lu = 1.0f;
        c.Lv = 1.4f;
        c.g0 = 0.58f;
        c.rad = 0.006f;
        c.dmin = 0.014f;
        c.bendK = 0.03f;
        c.steps = 520;
        c.growSteps = 240;
        c.col = col;
        c.obstacles = duvet.p;
        c.obstR = 0.022f;
        const float g0 = c.g0;
        auto init = [&](float s, float t) {
            float x = 0.30f + s * c.Lu * g0;
            float z = -0.40f + t * c.Lv * g0;
            float n1 = fbm2(s * 3.0f, t * 4.0f, 391, 3) - 0.5f;
            return vec3(x + 0.02f * (t - 0.5f), upTop + 0.07f + 0.08f * n1 + 0.04f * s, z);
        };
        Grid bl = simulate(c, init);
        Grid q = upsample(bl, 2);
        MeshBuilder d;
        emitGrid(d, q, [&](int i, int j) { return vec2{float(i) / float(q.nu - 1) * c.Lu, float(j) / float(q.nv - 1) * c.Lv}; }, false);
        std::vector<vec3> L = borderLoop(q, [&](int i, int j) { return q.at(i, j); });
        d.tube(L, 0.003f, 5, false);
        m.b.append(d);
        m.emit(blanketMat, true);
    }
}
