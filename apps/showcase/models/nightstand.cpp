// Bedside table in lacquered oak, 0.45 x 0.55 x 0.38 m (with the lamp ~0.97 m high):
// carcass on four splayed, turned legs with brass ferrules; one inset drawer with
// 2.5 mm reveals and a brass bar pull; an open shelf below with a stack of hardbacks
// and three paperbacks. On the top: a table lamp (glazed stoneware base, unglazed foot
// ring, brass fittings, harp and spider, linen drum shade with rolled hems, textile
// cable running over the back edge to the floor), a cloth-bound hardback lying askew
// with a ribbon bookmark, folded reading glasses on it and a tumbler of water.
// Front +Z. The bed is on the model's -X side in the room (glass and book there).
#include "model.h"

#include <algorithm>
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
// fbm over a tile: x in [0, px), y in [0, py) repeats.
float fbmT(float x, float y, int px, int py, uint32_t s, int oct) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        sum += amp * vn(x, y, px, py, s + uint32_t(i) * 131u);
        norm += amp;
        x *= 2; y *= 2; px *= 2; py *= 2;
        amp *= 0.5f;
    }
    return sum / norm;
}
inline float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline vec3 mix3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }

// ---------------------------------------------------------------------------
// Oak: one texture 1.5 m along the grain (u) x 0.6 m across (v), not tiled: every part
// maps into its own window of it. The wood is modelled as it is cut: edge-glued staves
// (0.11-0.2 m wide), each sawn from its own log at its own distance from the pith, so
// the growth rings (cylinders around a wandering, tapering axis) cut by the board plane
// give real flat-sawn cathedral figure next to straighter grain. Earlywood: a narrow,
// darker, porous band at the start of each ring; pores as short dashes along the grain.
// The top and the drawer front own u < 0.6 (where their wear and dust are painted),
// all other parts use u >= 0.6.
constexpr float kOakU = 1.5f, kOakV = 0.6f;
constexpr float kTopU0 = 0.01f, kTopV0 = 0.02f;            // top: x -> u, z -> v
constexpr float kDrawerU0 = 0.34f, kDrawerV0 = 0.70f;      // drawer front: x -> u, y -> v
constexpr float kFreeU = 0.92f;                            // metres: start of the free part
constexpr float kTopW = 0.45f, kTopD = 0.38f;
constexpr float kDrawerW = 0.389f, kDrawerH = 0.160f;
constexpr float kStaveY[] = {0.0f, 0.125f, 0.262f, 0.40f, 0.60f};  // glue lines across v (m)

struct OakSample { float early, pore, stave, glue, ray, streak; };
OakSample oakSample(float u, float v) {
    float x = u * kOakU, y = v * kOakV;
    int s = 0;
    while (s < 3 && y >= kStaveY[s + 1]) ++s;
    float y0 = kStaveY[s], y1 = kStaveY[s + 1], w = y1 - y0;
    uint32_t sd = 1000u + uint32_t(s) * 77u;
    float h1 = h01(s, 1, sd), h2 = h01(s, 2, sd), h3 = h01(s, 3, sd), h4 = h01(s, 4, sd);
    float xs = x + 3.7f * h4;  // each stave from another part of its log
    // log axis relative to the board: lateral wander and distance from the board plane
    float yc = y0 + w * (0.25f + 0.5f * h1) + 0.05f * (vn(xs * 1.6f, 0.5f, 0, 0, sd + 5) - 0.5f);
    float dist = 0.012f + 0.03f * h2 + (h3 - 0.5f) * 0.04f * xs + 0.075f * (vn(xs * 2.2f, 1.5f, 0, 0, sd + 6) - 0.5f);
    dist = std::sqrt(dist * dist + 0.003f * 0.003f);
    float dy = y - yc + 0.0022f * (vn(xs * 6.0f, y * 25.0f, 0, 0, sd + 12) - 0.5f);
    float r = std::sqrt(dy * dy + dist * dist);
    // rings are not perfect circles: angular and axial wobble
    float ang = std::atan2(dy, dist);
    r *= 1.0f + 0.05f * (vn(ang * 2.0f + 11.0f * float(s), xs * 2.5f, 0, 0, sd + 7) - 0.5f);
    float phase = r * 230.0f + 9.0f * vn(r * 9.0f, float(s), 0, 0, sd + 8) + 3.0f * vn(r * 30.0f, float(s) + 0.5f, 0, 0, sd + 11) + 0.25f * vn(xs * 4.0f, y * 90.0f, 0, 0, sd + 9);
    int ring = int(std::floor(phase));
    float f = phase - float(ring);
    float hr = h01(ring, s, sd + 10);
    float ew = 0.17f + 0.14f * hr;
    float early = sstep(0.0f, 0.05f, f) * (1.0f - sstep(ew, ew + 0.14f, f));
    early = std::fmax(early * (0.75f + 0.25f * hr), 0.22f * sstep(0.55f, 1.0f, f));
    // pores: short dashes along the grain, mostly in the earlywood
    float pn = vn(x * 110.0f, y * 640.0f, 0, 0, 921);
    float pore = sstep(0.70f, 0.90f, pn) * (0.15f + 0.85f * early);
    float glue = std::fmin(y - y0, y1 - y);
    // medullary rays: where the board cuts the rings steeply (|dy| >> dist, rift/quartered
    // grain) oak shows lighter, satiny flecks a few mm long along the grain
    float quarter = sstep(0.4f, 0.85f, std::fabs(dy) / (r + 1e-4f));
    float rn = vn(x * 55.0f, y * 420.0f, 0, 0, sd + 13);
    float ray = quarter * sstep(0.74f, 0.88f, rn) * (0.5f + 0.5f * vn(x * 9.0f, y * 60.0f, 0, 0, sd + 14));
    // mineral / colour streaks running with the grain
    float streak = vn(x * 1.3f, y * 70.0f, 0, 0, sd + 15) - 0.5f;
    return {early, pore, float(s), glue, ray, streak};
}

vec4 oakAlbedo(float u, float v) {
    OakSample o = oakSample(u, v);
    float x = u * kOakU, y = v * kOakV;
    float tone = vn(x * 4.0f, y * 2.0f, 0, 0, 923) * 0.6f + 0.4f * vn(x * 11.0f, y * 30.0f, 0, 0, 924);
    float staveTone = h01(int(o.stave), 9, 925) - 0.5f;
    // oiled white oak: warm honey latewood, darker brown earlywood (sRGB ~0.35-0.55 linear)
    vec3 light = srgb(206, 176, 136), dark = srgb(164, 128, 90), poreC = srgb(108, 82, 58);
    float k = clampf(0.52f * o.early + 0.30f * (tone - 0.5f) + 0.35f * o.streak + 0.10f, 0.0f, 1.0f);
    vec3 c = mix3(light, dark, k) * (1.0f + 0.10f * staveTone);
    c = mix3(c, poreC, o.pore * 0.38f);
    c = mix3(c, srgb(224, 200, 160), 0.45f * o.ray);
    // fine hairline scratches across the lacquer (a few, short, random direction)
    float sc = 0.0f;
    for (int q = 0; q < 2; ++q) {
        float a = 6.2832f * vn(x * 3.0f + q * 7.0f, y * 3.0f, 0, 0, 960 + q);
        float lx = std::cos(a) * x + std::sin(a) * y, ly = -std::sin(a) * x + std::cos(a) * y;
        float line = sstep(0.03f, 0.0f, std::fabs(vn(lx * 3.0f, ly * 60.0f, 0, 0, 962 + q) - 0.5f));
        sc = std::fmax(sc, line * sstep(0.72f, 0.9f, vn(lx * 18.0f, ly * 6.0f, 0, 0, 964 + q)));
    }
    c = c * (1.0f + 0.06f * sc);
    // glue line: barely visible
    c = c * (1.0f - 0.10f * sstep(0.0012f, 0.0f, o.glue));
    float rough = 0.36f + 0.08f * o.early + 0.14f * o.pore + 0.03f * (tone - 0.5f) - 0.08f * o.ray + 0.12f * sc;
    // satin finish is uneven at hand scale: rubbed-out and slightly hazy patches
    rough += 0.06f * (fbmT(u * 18.0f, v * 7.0f, 18, 7, 966, 3) - 0.5f);

    // --- wear and dust in the regions of the top and of the drawer front ---
    float tu = (u - kTopU0) * kOakU, tv = (v - kTopV0) * kOakV;   // metres on the top
    if (tu > -0.01f && tu < kTopW + 0.01f && tv > -0.01f && tv < kTopD + 0.01f) {
        float x = tu - kTopW * 0.5f, z = tv - kTopD * 0.5f;   // top coordinates
        // dust: a faint grey film towards the back edge and the back corners
        float dn = fbmT(u * 100.0f, v * 40.0f, 100, 40, 931, 3);
        float dust = sstep(-0.12f, -0.185f, z) * (0.55f + 0.45f * dn);
        dust = std::fmax(dust, sstep(0.17f, 0.215f, std::fabs(x)) * sstep(-0.05f, -0.17f, z) * 0.7f * dn);
        c = mix3(c, srgb(170, 162, 150), 0.22f * dust);
        rough += 0.25f * dust;
        // worn lacquer along the front edge, mostly on the bed side (-x)
        float edge = sstep(0.12f, 0.188f, z) * (0.35f + 0.65f * sstep(0.12f, -0.15f, x));
        float en = fbmT(u * 45.0f, v * 18.0f, 45, 18, 932, 3);
        float worn = clampf(edge * (0.6f + 0.6f * (en - 0.5f)), 0.0f, 1.0f);
        c = c * (1.0f + 0.07f * worn);
        rough += 0.10f * worn;
        // a faint old ring mark from a mug, front, in front of the lamp
        float rr = std::sqrt((x - 0.050f) * (x - 0.050f) + (z - 0.122f) * (z - 0.122f));
        float ring = sstep(0.0035f, 0.0f, std::fabs(rr - 0.039f)) * (0.5f + 0.5f * vn(std::atan2(z - 0.122f, x - 0.050f) * 3.0f, 0.5f, 0, 0, 933));
        c = c * (1.0f + 0.05f * ring);
        rough += 0.12f * ring;
    }
    float du = (u - kDrawerU0) * kOakU, dv = (v - kDrawerV0) * kOakV;  // metres on the drawer front
    if (du > -0.02f && du < kDrawerW + 0.02f && dv > -0.02f && dv < kDrawerH + 0.02f) {
        // hand polish and a little grime around the pull (centre of the front)
        float px = (du - kDrawerW * 0.5f) / 0.075f, py = (dv - kDrawerH * 0.5f + 0.008f) / 0.035f;
        float halo = std::exp(-(px * px + py * py));
        float hn = fbmT(u * 75.0f, v * 30.0f, 75, 30, 934, 3);
        halo *= 0.7f + 0.6f * (hn - 0.5f);
        c = c * (1.0f - 0.12f * halo);
        rough -= 0.10f * halo;
    }
    return vec4(c.x, c.y, c.z, clampf(rough, 0.2f, 0.85f));
}

float oakHeight(float u, float v) {
    OakSample o = oakSample(u, v);
    return 0.6f - 0.5f * o.pore - 0.10f * o.early + 0.06f * o.ray - 0.3f * sstep(0.0008f, 0.0f, o.glue);
}

// ---------------------------------------------------------------------------
// Linen / book cloth: plain weave, 160 x 160 threads per tile, slubby threads with
// per-thread tone, gaps between threads darker. Neutral (multiplied by the material).
float threadProfile(float f, float w) {
    float d = (f - 0.5f) / (0.5f * w);
    return d * d < 1.0f ? std::sqrt(1.0f - d * d) : 0.0f;
}
void weave(float u, float v, float& h, float& tone) {
    const int N = 160;
    float fu = u * N, fv = v * N;
    int i = int(std::floor(fu)), j = int(std::floor(fv));
    float lu = fu - float(i), lv = fv - float(j);
    i = wrapi(i, N);
    j = wrapi(j, N);
    // slubs: thickness varies slowly along each thread
    float sw = vn(float(i) * 1.0f, v * 14.0f, N, 14, 941);
    float sf = vn(u * 14.0f, float(j) * 1.0f, 14, N, 942);
    float ww = 0.62f + 0.42f * sw * sw + 0.12f * h01(i, 0, 943);
    float wf = 0.62f + 0.42f * sf * sf + 0.12f * h01(0, j, 944);
    bool warpUp = ((i + j) & 1) == 0;
    float hw = threadProfile(lu, std::fmin(ww, 1.0f)) * (warpUp ? 1.0f : 0.5f);
    float hf = threadProfile(lv, std::fmin(wf, 1.0f)) * (warpUp ? 0.5f : 1.0f);
    h = std::fmax(hw, hf);
    float tw = 0.90f + 0.16f * (h01(i, 1, 945) - 0.5f) + 0.10f * (sw - 0.5f);
    float tf = 0.90f + 0.16f * (h01(1, j, 946) - 0.5f) + 0.10f * (sf - 0.5f);
    tone = hw >= hf ? tw : tf;
}
// A 20-texel patch in the middle of the linen tile is reserved for clear things (the
// tumbler, the water surface, the lenses): black, glossy, flat and mostly transparent
// (alpha-masked), opacity ramping along u. Those meshes sample only inside it via
// per-vertex UVs (clearUV); the cloth never notices 0.6 mm of it.
// (The renderer's DrawKind::Glass reflects the outdoor sky whenever the view points
// away from the window wall, which made a tumbler on a bedside table glow white.)
constexpr float kClearU = 0.51f;
inline bool inClear(float u, float v) { return std::fabs(u - kClearU) < 0.01f && std::fabs(v - kClearU) < 0.01f; }
inline float clearT(float u) { return clampf((u - (kClearU - 0.009f)) / 0.018f, 0.0f, 1.0f); }
float clearOpacity(float u, float v) { return inClear(u, v) ? 0.08f + 0.6f * clearT(u) : 1.0f; }
inline float clearUV(float opacity) { return kClearU - 0.009f + 0.018f * clampf((opacity - 0.08f) / 0.6f, 0.0f, 1.0f); }
vec4 linenAlbedo(float u, float v) {
    if (inClear(u, v)) return vec4(0.80f, 0.82f, 0.82f, 0.04f);
    float h, tone;
    weave(u, v, h, tone);
    float big = fbmT(u * 4.0f, v * 4.0f, 4, 4, 947, 3);
    // pilling / loose fibre fuzz: small light bobbles a few threads wide, sparse
    float pill = sstep(0.80f, 0.93f, vn(u * 48.0f, v * 48.0f, 48, 48, 948)) * sstep(0.55f, 0.8f, vn(u * 9.0f, v * 9.0f, 9, 9, 949));
    float mott = fbmT(u * 16.0f, v * 16.0f, 16, 16, 950, 2);
    float c = tone * (0.62f + 0.38f * sstep(0.0f, 0.55f, h)) * (0.96f + 0.08f * (big - 0.5f)) * (0.97f + 0.06f * (mott - 0.5f));
    c = clampf(c * (1.0f + 0.10f * pill), 0.0f, 1.0f);
    return vec4(c * 0.985f, c * 0.975f, c * 0.95f, clampf(0.86f + 0.08f * (1.0f - h) + 0.05f * pill, 0.0f, 1.0f));
}
float linenHeight(float u, float v) {
    if (inClear(u, v)) return 0.5f;
    float h, tone;
    weave(u, v, h, tone);
    return h;
}

// ---------------------------------------------------------------------------
// Geometry helpers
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
            uint32_t i = src.indices[t + k];
            if (map[i] < 0) {
                map[i] = int(dst.vertices.size());
                dst.vertices.push_back(src.vertices[i]);
            }
            dst.indices.push_back(uint32_t(map[i]));
        }
    }
}

// A solid-wood part: rounded box whose UVs follow the grain (grain along `g`,
// 0 = x, 1 = y, 2 = z), offset by `off` (metres) so every panel shows a different
// part of the tile. Long-grain faces go to `face`, end-grain faces to `end`.
void woodBox(MeshBuilder& face, MeshBuilder& end, vec3 mn, vec3 mx, float r, int g, vec2 off, int seg = 3,
             const mat4& xf = mat4::identity()) {
    MeshBuilder t;
    t.roundedBox(mn, mx, r, seg);
    size_t nt = t.indices.size() / 3;
    std::vector<int> triAxis(nt), vAxis(t.vertices.size(), 0);
    for (size_t k = 0; k < nt; ++k) {
        vec3 n(0, 0, 0);
        for (int q = 0; q < 3; ++q) {
            const auto& v = t.vertices[t.indices[k * 3 + q]];
            n += vec3(v.nx, v.ny, v.nz);
        }
        int a = std::fabs(n.x) > std::fabs(n.y) ? (std::fabs(n.x) > std::fabs(n.z) ? 0 : 2) : (std::fabs(n.y) > std::fabs(n.z) ? 1 : 2);
        triAxis[k] = a;
        for (int q = 0; q < 3; ++q) vAxis[t.indices[k * 3 + q]] = a;
    }
    vec3 ext = mx - mn;
    for (size_t i = 0; i < t.vertices.size(); ++i) {
        auto& v = t.vertices[i];
        vec3 p(v.px, v.py, v.pz);
        int f = vAxis[i];
        if (f != g) {
            int o = 3 - f - g;
            v.u = p[g] - mn[g] + off.x;
            v.v = p[o] - mn[o] + off.y;
        } else {
            int a = (g + 1) % 3, b = (g + 2) % 3;
            int thin = ext[a] < ext[b] ? a : b, wide = thin == a ? b : a;
            float fo = off.x * 7.3f;
            v.u = (p[wide] - mn[wide]) + kFreeU + 0.12f * (fo - std::floor(fo));
            v.v = (p[thin] - mn[thin]) * 0.8f + off.y + 0.31f;
        }
    }
    t.transform(xf);
    appendIf(face, t, [&](size_t k) { return triAxis[k] != g; });
    appendIf(end, t, [&](size_t k) { return triAxis[k] == g; });
}

// Swaps u and v of the vertices from index `from` on (lathe/tube parts whose grain
// should run along the length).
void swapUV(MeshBuilder& b, size_t from) {
    for (size_t i = from; i < b.vertices.size(); ++i) std::swap(b.vertices[i].u, b.vertices[i].v);
}

// Closed circle path (for rings and hems) around the y axis.
std::vector<vec3> circle(vec3 c, float r, int n) {
    std::vector<vec3> p;
    for (int i = 0; i <= n; ++i) {
        float a = 2.0f * kPi * float(i) / float(n);
        p.push_back(c + vec3(r * std::cos(a), 0, r * std::sin(a)));
    }
    return p;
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

// Flat fan (lens, disc) from a closed outline in the xy plane at z, normal +z.
void fan(MeshBuilder& b, const std::vector<vec3>& outline, vec3 centre) {
    uint32_t c0 = uint32_t(b.vertices.size());
    b.vertices.push_back({centre.x, centre.y, centre.z, 0, 0, 1, 0, 0});
    for (const vec3& p : outline) b.vertices.push_back({p.x, p.y, p.z, 0, 0, 1, p.x, p.y});
    for (uint32_t i = 0; i + 1 < uint32_t(outline.size()); ++i) b.indices.insert(b.indices.end(), {c0, c0 + 1 + i, c0 + 2 + i});
}

// ---------------------------------------------------------------------------
// Books. Built lying flat: spine at -x, fore-edge at +x, head at -z, bottom on y = 0.
// Hardback: cloth boards overhanging the page block, rounded spine, joint grooves.
void hardback(MeshBuilder& cloth, MeshBuilder& paper, MeshBuilder& gilt, float W, float L, float T, const mat4& xf) {
    const float bd = 0.0024f, sq = 0.003f, jt = 0.0075f;
    MeshBuilder c, p, g;
    // blind-stamped gilt rules across the spine near head and tail (no lettering)
    auto spineX = [&](float a, float out) { return -W / 2 + 0.0035f - (0.0045f + out) * std::cos(a) + 0.0008f; };
    const float rules[4][2] = {{0.010f, 0.0115f}, {0.0135f, 0.0142f}, {L - 0.0142f, L - 0.0135f}, {L - 0.0115f, L - 0.010f}};
    for (const auto& rz : rules)
        g.sheet(1, 10, [&](float s, float t) {
            float a = kPi * (t - 0.5f) * 0.92f;
            return vec3(spineX(a, 0.00025f), T * 0.5f + (T * 0.5f) * std::sin(a), -L / 2 + rz[0] + s * (rz[1] - rz[0]));
        });
    c.roundedBox({-W / 2 + jt, 0, -L / 2}, {W / 2, bd, L / 2}, 0.0009f, 2);
    c.roundedBox({-W / 2 + jt, T - bd, -L / 2}, {W / 2, T, L / 2}, 0.0009f, 2);
    // rounded spine: a half-round shell from the bottom board to the top board
    c.sheet(10, 12, [&](float s, float t) {
        float a = kPi * (t - 0.5f);
        float bulge = 0.0045f;
        float x = -W / 2 + 0.0035f - bulge * std::cos(a) + 0.0008f;
        float y = T * 0.5f + (T * 0.5f) * std::sin(a);
        return vec3(x, y, -L / 2 + s * L);
    });
    // joint: the cloth dips into a groove between the board and the spine
    for (int k = 0; k < 2; ++k) {
        float y0 = k ? T - bd : 0.0f;
        c.roundedBox({-W / 2 + 0.0025f, y0 + (k ? 0.0004f : 0.0f), -L / 2 + 0.0004f},
                     {-W / 2 + jt + 0.0006f, y0 + bd - (k ? 0.0f : 0.0004f), L / 2 - 0.0004f}, 0.0007f, 2);
    }
    // page block, slightly concave fore-edge
    p.roundedBox({-W / 2 + 0.003f, bd, -L / 2 + sq}, {W / 2 - sq, T - bd, L / 2 - sq}, 0.0008f, 2);
    // headbands
    for (int e = 0; e < 2; ++e) {
        float z = e ? L / 2 - sq + 0.0004f : -L / 2 + sq - 0.0004f;
        c.tube({{-W / 2 + 0.0035f, bd + 0.0012f, z}, {-W / 2 + 0.0035f, T - bd - 0.0012f, z}}, 0.0011f, 6);
    }
    c.transform(xf);
    p.transform(xf);
    g.transform(xf);
    cloth.append(c);
    paper.append(p);
    gilt.append(g);
}
// Paperback: card cover wrapped flush around the block.
// `band`: a printed colour block across the spine (and round onto the covers) near the head.
void paperback(MeshBuilder& cover, MeshBuilder& paper, MeshBuilder& band, float W, float L, float T, const mat4& xf,
               float bandZ0 = 0.022f, float bandZ1 = 0.048f) {
    MeshBuilder c, p, bnd;
    const float ct = 0.0006f;
    bnd.roundedBox({-W / 2 - 0.0002f, -0.0001f, -L / 2 + bandZ0}, {-W / 2 + 0.006f, T + 0.0001f, -L / 2 + bandZ1}, 0.0002f, 1);
    bnd.transform(xf);
    band.append(bnd);
    p.roundedBox({-W / 2 + ct, ct, -L / 2}, {W / 2 - 0.0003f, T - ct, L / 2}, 0.0005f, 2);
    c.roundedBox({-W / 2 + 0.0015f, 0, -L / 2}, {W / 2, ct, L / 2}, 0.00028f, 1);
    c.roundedBox({-W / 2 + 0.0015f, T - ct, -L / 2}, {W / 2, T, L / 2}, 0.00028f, 1);
    c.roundedBox({-W / 2, 0, -L / 2}, {-W / 2 + ct * 2.5f, T, L / 2}, 0.0009f, 2);
    c.transform(xf);
    p.transform(xf);
    cover.append(c);
    paper.append(p);
}
// Book frame -> standing on a shelf with the spine to +Z, base at y = 0, thickness along x.
mat4 standing(vec3 at, float L, float leanDeg = 0.0f) {
    mat4 m = cols({0, 0, -1}, {1, 0, 0}, {0, -1, 0}, {0, L / 2, 0});
    return translate(at) * rotZ(leanDeg) * m;
}

}  // namespace

D3_MODEL(nightstand, "Oak bedside table with drawer, open shelf, table lamp, books, glass and glasses", 0.45f, 0.97f, 0.38f) {
    using namespace showcase;
    // ---- textures and materials ----
    int oakTex = m.texture("nightstand/oak", oakAlbedo, oakHeight, 0.16f);
    int linTex = m.texture("nightstand/linen", linenAlbedo, linenHeight, 0.7f, clearOpacity);
    auto oakMat = [&](const char* name, vec3 tint) {
        Material o;
        o.name = name;
        o.albedo = tint;
        o.albedoTexture = oakTex;
        o.normalTexture = oakTex;
        o.uvScaleU = 1.0f / kOakU;
        o.uvScaleV = 1.0f / kOakV;
        return m.material(o);
    };
    uint32_t oakA = oakMat("nightstand/oak-a", vec3(1.0f));
    uint32_t oakB = oakMat("nightstand/oak-b", vec3(0.97f, 0.95f, 0.93f));
    uint32_t oakIn = oakMat("nightstand/oak-inside", vec3(0.90f, 0.86f, 0.82f));
    uint32_t oakEnd = oakMat("nightstand/oak-end", vec3(0.80f, 0.74f, 0.70f));
    auto plain = [&](const char* name, vec3 albedo, float rough, float metal = 0.0f) {
        Material o;
        o.name = name;
        o.albedo = albedo;
        o.roughness = rough;
        o.metallic = metal;
        return m.material(o);
    };
    auto cloth = [&](const char* name, vec3 albedo, float repeatM, float transmission = 0.0f) {
        Material o;
        o.name = name;
        o.albedo = albedo;
        o.albedoTexture = linTex;
        o.normalTexture = linTex;
        o.uvScaleU = o.uvScaleV = 1.0f / repeatM;
        o.transmission = transmission;
        return m.material(o);
    };
    uint32_t voidM = plain("nightstand/void", vec3(0.025f, 0.022f, 0.02f), 0.95f);
    uint32_t brass = plain("nightstand/brass", vec3(0.86f, 0.66f, 0.30f), 0.30f, 1.0f);
    Material gl;
    gl.name = "nightstand/glaze";
    gl.albedo = srgb(106, 122, 112);
    gl.roughness = 0.14f;
    uint32_t glaze = m.material(gl);
    uint32_t bisque = plain("nightstand/bisque", srgb(196, 182, 160), 0.88f);
    uint32_t shadeM = cloth("nightstand/shade", srgb(236, 226, 204), 0.08f, 0.45f);
    uint32_t bulbM = plain("nightstand/bulb", srgb(236, 234, 228), 0.35f);
    uint32_t cableM = cloth("nightstand/cable", srgb(206, 196, 178), 0.05f);
    uint32_t paperM = plain("nightstand/paper", srgb(232, 224, 204), 0.78f);
    uint32_t bookGreen = cloth("nightstand/book-green", srgb(58, 84, 66), 0.05f);
    uint32_t bookSlate = cloth("nightstand/book-slate", srgb(78, 94, 116), 0.05f);
    uint32_t bookRust = cloth("nightstand/book-rust", srgb(152, 84, 58), 0.05f);
    uint32_t pbCream = plain("nightstand/pb-cream", srgb(224, 214, 192), 0.42f);
    uint32_t pbTeal = plain("nightstand/pb-teal", srgb(62, 88, 90), 0.38f);
    uint32_t pbOchre = plain("nightstand/pb-ochre", srgb(188, 154, 92), 0.45f);
    uint32_t ribbonM = plain("nightstand/ribbon", srgb(128, 30, 38), 0.42f);
    uint32_t steel = plain("nightstand/gunmetal", vec3(0.36f, 0.35f, 0.34f), 0.28f, 1.0f);
    uint32_t acetate = plain("nightstand/acetate", srgb(52, 34, 26), 0.30f);
    Material cl;  // lenses, nose pads, water surface: glossy and mostly see-through
    cl.name = "nightstand/clear";
    cl.albedo = vec3(1.0f);
    cl.albedoTexture = linTex;
    cl.normalTexture = linTex;
    cl.alphaMask = true;
    cl.metallic = 1.0f;  // a sparse mirror: at 10-15 % coverage it reflects about as much as glass
    uint32_t clearM = m.material(cl);
    uint32_t corkM = plain("nightstand/cork", srgb(166, 136, 104), 0.92f);
    uint32_t plasticM = plain("nightstand/plastic", srgb(226, 223, 216), 0.42f);
    uint32_t nickelM = plain("nightstand/nickel", vec3(0.66f, 0.64f, 0.60f), 0.32f, 1.0f);
    uint32_t feltM = cloth("nightstand/felt", srgb(46, 40, 44), 0.03f);
    uint32_t pencilM = plain("nightstand/pencil", srgb(46, 68, 60), 0.36f);

    // ---- carcass ----
    const float W = 0.45f, D = 0.38f, H = 0.55f;
    const float topT = 0.022f, legH = 0.12f, st = 0.018f;  // top, leg height, panel thickness
    const float cw = 0.43f, cd = 0.356f;                    // carcass width/depth
    const float xs = cw / 2, zf = cd / 2, zb = -cd / 2;
    const float yBot = legH, yDiv = 0.345f, yTopU = H - topT;
    MeshBuilder fA, fB, fIn, endG;
    // top (grain along x); its UV region carries the wear (see oakAlbedo)
    woodBox(fA, endG, {-W / 2, yTopU, -D / 2}, {W / 2, H, D / 2}, 0.005f, 0,
            {kTopU0 * kOakU, kTopV0 * kOakV}, 4);
    // sides (grain vertical)
    woodBox(fB, endG, {-xs, yBot, zb}, {-xs + st, yTopU, zf}, 0.003f, 1, {kFreeU + 0.00f, 0.11f});
    woodBox(fB, endG, {xs - st, yBot, zb}, {xs, yTopU, zf}, 0.003f, 1, {kFreeU + 0.14f, 0.20f});
    // bottom, divider (grain along x), back panel
    woodBox(fIn, endG, {-xs + st, yBot, zb + 0.006f}, {xs - st, yBot + st, zf}, 0.002f, 0, {kFreeU + 0.03f, 0.02f});
    woodBox(fIn, endG, {-xs + st, yDiv, zb + 0.006f}, {xs - st, yDiv + st, zf - 0.002f}, 0.002f, 0, {kFreeU + 0.16f, 0.23f});
    // back panel housed in rebates 8 mm in from the back edges of the sides (a real reveal from behind)
    woodBox(fIn, endG, {-xs + st - 0.004f, yBot + st, zb + 0.008f}, {xs - st + 0.004f, yTopU, zb + 0.014f}, 0.0015f, 0, {kFreeU + 0.09f, 0.18f});
    // front apron rail under the bottom, set back 6 mm, with a corner block at each leg
    woodBox(fB, endG, {-xs + st, yBot - 0.028f, zf - 0.024f}, {xs - st, yBot + 0.0005f, zf - 0.006f}, 0.002f, 0, {kFreeU + 0.27f, 0.31f}, 2);
    woodBox(fB, endG, {-xs + st, yBot - 0.028f, zb + 0.010f}, {xs - st, yBot + 0.0005f, zb + 0.026f}, 0.002f, 0, {kFreeU + 0.31f, 0.06f}, 2);
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        vec3 c(sx * (xs - 0.045f), yBot, sz * (cd / 2 - 0.045f));
        woodBox(fIn, endG, c + vec3(-0.026f, -0.010f, -0.026f), c + vec3(0.026f, 0.0005f, 0.026f), 0.003f, 0,
                {kFreeU + 0.05f * float(i), 0.5f + 0.07f * float(i)}, 2);
    }
    // book-stop lip along the shelf front and a slim lipping strip under the divider
    woodBox(fIn, endG, {-xs + st, yBot + st - 0.0005f, zf - 0.012f}, {xs - st, yBot + st + 0.004f, zf - 0.0015f}, 0.0015f, 0, {kFreeU + 0.22f, 0.27f}, 2);
    // front edges of bottom and divider show as long grain on the front: already part of the boxes
    // drawer front, inset with 2.5 mm reveals, flush with the carcass front
    const float gap = 0.0025f;
    const float dx0 = -xs + st + gap, dx1 = xs - st - gap;
    const float dy0 = yDiv + st + gap - 0.0006f, dy1 = yTopU - gap - 0.0006f;
    const float dzf = zf + 0.0008f;
    woodBox(fA, endG, {dx0, dy0, dzf - 0.018f}, {dx1, dy1, dzf}, 0.0022f, 0,
            {kDrawerU0 * kOakU, kDrawerV0 * kOakV}, 3);
    // UV note: woodBox measures from mn, so the drawer front's u starts at kDrawerU0 and v
    // (along y) at kDrawerV0, matching the wear region.
    // drawer box behind the front (sides visible in the reveal) and the dark cavity
    woodBox(fIn, endG, {dx0 + 0.006f, dy0 + 0.004f, zb + 0.02f}, {dx0 + 0.018f, dy1 - 0.02f, dzf - 0.018f}, 0.0015f, 2, {kFreeU + 0.20f, 0.1f}, 2);
    woodBox(fIn, endG, {dx1 - 0.018f, dy0 + 0.004f, zb + 0.02f}, {dx1 - 0.006f, dy1 - 0.02f, dzf - 0.018f}, 0.0015f, 2, {kFreeU + 0.05f, 0.4f}, 2);
    MeshBuilder dark;
    dark.box({-xs + st + 0.0005f, yDiv + st + 0.0005f, dzf - 0.030f}, {xs - st - 0.0005f, yTopU - 0.0005f, dzf - 0.0185f});

    // legs: turned, tapered, splayed 5 degrees outwards along the diagonal, brass ferrules
    MeshBuilder ferr;
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        vec3 top(sx * (xs - 0.045f), yBot, sz * (cd / 2 - 0.045f));
        MeshBuilder leg;
        const float sa = 5.0f * kDegToRad;
        const float L = (yBot + 0.0012f - 0.0108f * std::sin(sa) - 0.0003f) / std::cos(sa);
        std::vector<vec2> prof = {{0.0f, -L}, {0.0108f, -L}, {0.0112f, -L + 0.0006f}, {0.0114f, -L + 0.016f},
                                  {0.0121f, -L + 0.0175f}, {0.0124f, -L + 0.030f}, {0.0150f, -0.040f},
                                  {0.0168f, -0.010f}, {0.0172f, -0.004f}, {0.0170f, -0.001f}, {0.0160f, 0.0f}};
        // wood part (above the ferrule)
        std::vector<vec2> wood(prof.begin() + 4, prof.end());
        wood.insert(wood.begin(), {0.0f, -L + 0.0175f});
        size_t v0 = leg.vertices.size();
        leg.lathe({0, 0, 0}, wood, 20, true, false);
        swapUV(leg, v0);
        for (size_t k = v0; k < leg.vertices.size(); ++k) leg.vertices[k].u += kFreeU + 0.1f * float(i), leg.vertices[k].v += 0.13f * float(i);
        MeshBuilder fe;
        std::vector<vec2> fp(prof.begin(), prof.begin() + 5);
        fp.push_back({0.0f, -L + 0.0175f});
        fe.lathe({0, 0, 0}, fp, 20, false, false);
        // splay: tilt the leg axis outwards about the horizontal axis perpendicular to the diagonal
        vec3 axis = normalize(vec3(-sz, 0, sx));
        float c = std::cos(sa), s = std::sin(sa);
        // Rodrigues rotation matrix
        auto rot = [&](vec3 v) { return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1 - c)); };
        mat4 R = cols(rot({1, 0, 0}), rot({0, 1, 0}), rot({0, 0, 1}), top + vec3(0, 0.0012f, 0));
        leg.transform(R);
        fe.transform(R);
        fB.append(leg);
        ferr.append(fe);
    }

    // drawer pull: brass bar on two posts with roses, 96 mm centres
    MeshBuilder br;
    {
        const float yc = (dy0 + dy1) * 0.5f, z0 = dzf, so = 0.026f, hc = 0.048f, rb = 0.0042f;
        std::vector<vec3> ctrl;
        // post, rounded bend, bar, bend, post
        auto arc = [&](vec3 c, float a0, float a1, float xsgn) {
            for (int k = 0; k <= 6; ++k) {
                float a = a0 + (a1 - a0) * float(k) / 6.0f;
                ctrl.push_back(c + vec3(xsgn * std::cos(a) * 0.008f, 0, std::sin(a) * 0.008f));
            }
        };
        ctrl.push_back({-hc, yc, z0 - 0.002f});
        ctrl.push_back({-hc, yc, z0 + so - 0.012f});
        arc({-hc + 0.008f, yc, z0 + so - 0.008f}, kPi, kPi * 0.5f, 1.0f);
        ctrl.push_back({0, yc, z0 + so});
        arc({hc - 0.008f, yc, z0 + so - 0.008f}, kPi * 0.5f, 0.0f, 1.0f);
        ctrl.push_back({hc, yc, z0 + so - 0.012f});
        ctrl.push_back({hc, yc, z0 - 0.002f});
        // drop duplicates that would upset the frames
        std::vector<vec3> path;
        for (const vec3& p : ctrl)
            if (path.empty() || length(p - path.back()) > 1e-4f) path.push_back(p);
        br.tube(path, rb, 14, true);
        for (int e = 0; e < 2; ++e) {
            MeshBuilder rose;
            rose.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0068f, 0.0f}, {0.0069f, 0.0005f}, {0.0064f, 0.0013f}, {0.0054f, 0.0021f},
                                   {0.0045f, 0.0026f}, {0.0041f, 0.0027f}}, 24, true, false);
            rose.transform(translate({e ? hc : -hc, yc, z0}) * rotX(90.0f));
            br.append(rose);
        }
    }

    // ---- shelf books ----
    MeshBuilder pages, cGreen, cSlate, cRust, cCream, cTeal, cOchre;
    {
        const float y0 = yBot + st;
        // stack of two hardbacks lying flat, spines to the front
        mat4 s1 = translate({-0.068f, y0, 0.078f}) * rotateY(88.0f * kDegToRad);
        hardback(cSlate, pages, br, 0.172f, 0.245f, 0.031f, s1);
        mat4 s2 = translate({-0.074f, y0 + 0.031f, 0.090f}) * rotateY(83.0f * kDegToRad);
        hardback(cRust, pages, br, 0.150f, 0.212f, 0.024f, s2);
        // three paperbacks standing against the right side, spines out
        float x = xs - st - 0.0005f;
        struct PB { float W, L, T; uint32_t which; };
        const PB pb[3] = {{0.122f, 0.186f, 0.021f, 0}, {0.118f, 0.180f, 0.027f, 1}, {0.128f, 0.196f, 0.016f, 2}};
        for (int i = 0; i < 3; ++i) {
            x -= pb[i].T;
            MeshBuilder& dst = pb[i].which == 0 ? cCream : (pb[i].which == 1 ? cTeal : cOchre);
            MeshBuilder& bnd = pb[i].which == 0 ? cTeal : (pb[i].which == 1 ? cCream : cTeal);
            float zSpine = zf - 0.016f - 0.004f * float(i % 2);
            mat4 xf = standing({x, y0, zSpine - pb[i].W / 2}, pb[i].L) ;
            paperback(dst, pages, bnd, pb[i].W, pb[i].L, pb[i].T, xf, 0.016f + 0.01f * float(i), 0.040f + 0.012f * float(i));
            x -= 0.0004f;
        }
        // a fourth paperback leaning on them at 9 degrees
        {
            float W2 = 0.110f, L2 = 0.178f, T2 = 0.014f;
            float lean = 9.0f;
            // resting on its bottom right edge, the top right corner against the neighbour
            float px = x - 0.0003f - L2 * std::sin(lean * kDegToRad);
            mat4 xf = translate({px, y0, zf - 0.02f - W2 / 2}) * rotZ(-lean) * translate({-T2, 0, 0}) *
                      cols({0, 0, -1}, {1, 0, 0}, {0, -1, 0}, {0, L2 / 2, 0});
            paperback(cCream, pages, cOchre, W2, L2, T2, xf, 0.130f, 0.150f);
        }
    }

    // ---- things on the top ----
    const float TY = H;
    // table lamp
    const float LX = 0.112f, LZ = -0.052f;
    MeshBuilder glazeB, bisqueB, shade, bulb;
    {
        vec3 o(LX, TY, LZ);
        bisqueB.lathe(o, {{0.0f, 0.0008f}, {0.030f, 0.0005f}, {0.0395f, 0.0f}, {0.0412f, 0.0016f}, {0.0420f, 0.0060f}}, 48, true, false);
        // glazed body: glaze edge bead above the foot, ovoid belly, narrow neck, rolled lip
        std::vector<vec2> body = {{0.0420f, 0.0060f}, {0.0436f, 0.0068f}, {0.0444f, 0.0086f}, {0.0478f, 0.0120f},
                                  {0.0560f, 0.0220f}, {0.0640f, 0.0380f}, {0.0690f, 0.0580f}, {0.0708f, 0.0800f},
                                  {0.0690f, 0.1020f}, {0.0628f, 0.1220f}, {0.0520f, 0.1400f}, {0.0390f, 0.1560f},
                                  {0.0280f, 0.1690f}, {0.0212f, 0.1800f}, {0.0184f, 0.1890f}, {0.0186f, 0.1950f},
                                  {0.0196f, 0.1975f}, {0.0190f, 0.2000f}, {0.0150f, 0.2010f}};
        glazeB.lathe(o, body, 48, false, true);
        // brass cap, threaded nipple, harp saddle, socket
        br.lathe(o + vec3(0, 0.2005f, 0), {{0.0f, 0.0f}, {0.0150f, 0.0f}, {0.0152f, 0.0025f}, {0.0110f, 0.0060f}, {0.0060f, 0.0070f}, {0.0f, 0.0070f}}, 28);
        br.cylinder(o + vec3(0, 0.207f, 0), 0.0050f, 0.016f, 12);
        br.roundedBox(o + vec3(-0.036f, 0.2220f, -0.0045f), o + vec3(0.036f, 0.2250f, 0.0045f), 0.001f, 2);
        br.lathe(o + vec3(0, 0.2250f, 0), {{0.0f, 0.0f}, {0.0120f, 0.0f}, {0.0135f, 0.003f}, {0.0172f, 0.008f}, {0.0175f, 0.030f},
                                           {0.0168f, 0.0315f}, {0.0172f, 0.033f}, {0.0172f, 0.043f}, {0.0150f, 0.0455f}, {0.0135f, 0.0455f}}, 28, true, true);
        // harp: two arms from the saddle up to the top post
        for (int e = 0; e < 2; ++e) {
            float sg = e ? 1.0f : -1.0f;
            std::vector<vec3> c = {o + vec3(sg * 0.034f, 0.2235f, 0), o + vec3(sg * 0.040f, 0.245f, 0), o + vec3(sg * 0.052f, 0.290f, 0),
                                   o + vec3(sg * 0.050f, 0.340f, 0), o + vec3(sg * 0.030f, 0.380f, 0), o + vec3(sg * 0.004f, 0.3955f, 0)};
            br.tube(smoothPath(c, 5), 0.0016f, 8, true);
        }
        // spider: washer, three spokes to the top ring, finial
        br.lathe(o + vec3(0, 0.3950f, 0), {{0.0f, 0.0f}, {0.0110f, 0.0f}, {0.0112f, 0.0015f}, {0.0f, 0.0015f}}, 20);
        const float R = 0.130f, y0 = 0.215f, y1 = 0.405f;
        for (int k = 0; k < 3; ++k) {
            float a = 2.0f * kPi * (float(k) / 3.0f + 0.083f);
            vec3 d(std::cos(a), 0, std::sin(a));
            br.tube({o + vec3(0, 0.3962f, 0) + d * 0.010f, o + vec3(0, 0.4005f, 0) + d * 0.075f, o + vec3(0, y1 - 0.0024f, 0) + d * (R - 0.0035f)}, 0.0012f, 6, true);
        }
        br.lathe(o + vec3(0, 0.3965f, 0), {{0.0f, 0.0f}, {0.0042f, 0.0f}, {0.0050f, 0.004f}, {0.0040f, 0.008f}, {0.0075f, 0.013f},
                                           {0.0082f, 0.018f}, {0.0065f, 0.0235f}, {0.0030f, 0.0262f}, {0.0f, 0.0268f}}, 24);
        // bulb: small opal globe on its cap
        br.cylinder(o + vec3(0, 0.2705f, 0), 0.0130f, 0.012f, 20);
        bulb.lathe(o + vec3(0, 0.282f, 0), {{0.0f, -0.0005f}, {0.0128f, -0.0005f}, {0.0138f, 0.008f}, {0.0200f, 0.020f},
                                            {0.0225f, 0.035f}, {0.0215f, 0.046f}, {0.0170f, 0.056f}, {0.0095f, 0.0625f}, {0.0f, 0.0645f}}, 28);
        // drum shade: taut linen with a back seam and rolled hems over the wire rings
        shade.sheet(96, 6, [&](float s, float t) {
            float a = 2.0f * kPi * s;
            float rr = R + 0.0006f * std::sin(a * 3.0f + 0.7f) * std::sin(kPi * t);  // barely-there tension waviness
            return o + vec3(rr * std::cos(a), y0 + t * (y1 - y0), rr * std::sin(a));
        });
        shade.sheet(4, 6, [&](float s, float t) {
            float a = -0.5f * kPi + (s - 0.5f) * 0.012f / R;
            float rr = R + 0.0005f;
            return o + vec3(rr * std::cos(a), y0 + 0.002f + t * (y1 - y0 - 0.004f), rr * std::sin(a));
        });
        shade.tube(circle(o + vec3(0, y0 + 0.0022f, 0), R - 0.0002f, 96), 0.0024f, 8, false);
        shade.tube(circle(o + vec3(0, y1 - 0.0022f, 0), R - 0.0002f, 96), 0.0024f, 8, false);
    }
    // cable: from the back of the base, slack on the top, over the back edge, down to the floor
    MeshBuilder cable;
    {
        const float r = 0.0026f;
        std::vector<vec3> c = {{LX - 0.006f, TY + 0.009f, LZ - 0.038f},
                               {LX - 0.004f, TY + 0.0045f, LZ - 0.050f},
                               {LX + 0.010f, TY + r, LZ - 0.080f},
                               {LX + 0.040f, TY + r, LZ - 0.105f},
                               {LX + 0.045f, TY + r, -0.172f},
                               {LX + 0.043f, TY + r * 0.6f, -0.188f},
                               {LX + 0.041f, TY - 0.008f, -0.1965f},
                               {LX + 0.040f, TY - 0.040f, -0.1995f},
                               {LX + 0.046f, 0.36f, -0.2040f},
                               {LX + 0.058f, 0.16f, -0.2080f},
                               {LX + 0.062f, 0.030f, -0.2130f},
                               {LX + 0.050f, r, -0.2260f},
                               {LX - 0.010f, r, -0.2300f},
                               {LX - 0.080f, r, -0.2150f},
                               {LX - 0.140f, r, -0.1700f},
                               {LX - 0.170f, r, -0.1250f}};
        std::vector<vec3> path = smoothPath(c, 8);
        for (vec3& p : path) p.y = std::fmax(p.y, r + 0.0003f);  // the spline must not dip into the floor
        cable.tube(path, r, 10, true);
    }
    // hardback lying askew near the bed side, ribbon bookmark trailing out of the tail
    const float BX = -0.052f, BZ = 0.030f, BA = -10.0f, BW = 0.142f, BL = 0.214f, BT = 0.026f;
    mat4 bookXf = translate({BX, TY, BZ}) * rotateY(BA * kDegToRad);
    hardback(cGreen, pages, br, BW, BL, BT, bookXf);
    MeshBuilder ribbon;
    {
        // a 4 mm satin ribbon: out of the page block at the tail (+z), over the edge
        // of the lower board, down onto the top, a lazy curl to the side
        ribbon.sheet(2, 24, [&](float s, float t) {
            float yTop = BT * 0.52f;
            float zEdge = BL / 2 - 0.003f;
            float z = zEdge - 0.004f + t * 0.040f;
            float side = 0.010f * sstep(0.35f, 1.0f, t) * sstep(0.35f, 1.0f, t) + 0.003f * std::sin(t * 5.0f);
            float x = -0.016f + side + (s - 0.5f) * 0.004f;
            float drop = sstep(0.08f, 0.42f, t);
            float y = lerpf(yTop, 0.00045f, drop);
            // satin lies flat on the table but cups slightly across its width
            y += 0.0004f * (1.0f - std::fabs(2.0f * s - 1.0f)) * drop;
            return transformPoint(bookXf, vec3(x, y, z));
        });
    }
    // reading glasses, folded, lying face up on the book
    MeshBuilder rims, lenses, tips;  // lenses: everything drawn with the clear material
    {
        MeshBuilder g;  // metal parts in the glasses' own frame: x across, y up, +z front
        const float lw = 0.046f, lh = 0.036f, cx = 0.0335f, rr = 0.00095f;
        auto lensPt = [&](float a, float sx) {
            // softened "panto" outline: rounder below, flatter on top, wider at the outer side
            float c = std::cos(a), s = std::sin(a);
            float px = std::copysign(std::pow(std::fabs(c), 0.80f), c) * lw * 0.5f;
            float py = std::copysign(std::pow(std::fabs(s), s > 0 ? 0.65f : 0.95f), s) * lh * 0.5f;
            px *= (c * sx > 0) ? 1.04f : 0.96f;
            return vec3(sx * cx + px, py + 0.001f * c * sx, 0.0f);
        };
        for (int e = 0; e < 2; ++e) {
            float sx = e ? 1.0f : -1.0f;
            std::vector<vec3> ol;
            for (int k = 0; k <= 48; ++k) ol.push_back(lensPt(2.0f * kPi * float(k) / 48.0f, sx));
            g.tube(ol, rr, 6, false);
            std::vector<vec3> lo;
            for (int k = 0; k <= 48; ++k) {
                vec3 p = lensPt(2.0f * kPi * float(k) / 48.0f, sx);
                lo.push_back(vec3(sx * cx + (p.x - sx * cx) * 0.985f, p.y * 0.985f, 0.0f));
            }
            fan(lenses, lo, vec3(sx * cx, 0, 0));
            // end piece and hinge at the outer upper side
            vec3 hp(sx * (cx + lw * 0.5f * 1.04f + 0.0010f), 0.0085f, 0.0f);
            g.roundedBox(hp + vec3(-0.0020f, -0.0022f, -0.0040f), hp + vec3(0.0020f, 0.0022f, 0.0008f), 0.0007f, 2);
            // nose pad arm and pad
            vec3 pa(sx * (cx - lw * 0.5f * 0.92f), -0.002f, 0.0f);
            g.tube({pa, pa + vec3(-sx * 0.003f, -0.002f, -0.004f), pa + vec3(-sx * 0.004f, -0.004f, -0.0065f)}, 0.0005f, 5, true);
            MeshBuilder pad;
            pad.sphere({0, 0, 0}, 1.0f, 12, 8);
            pad.transform(translate(pa + vec3(-sx * 0.0045f, -0.0055f, -0.0075f)) * rotateY(sx * 0.5f) * scale({0.0018f, 0.0052f, 0.0028f}));
            lenses.append(pad);  // clear silicone pads: drawn with the glass
        }
        // bridge: a gentle arch between the upper inner rims
        {
            std::vector<vec3> c;
            for (int k = 0; k <= 12; ++k) {
                float t = float(k) / 12.0f;
                float x = -0.0105f + 0.021f * t;
                c.push_back({x, 0.0075f + 0.0042f * std::sin(kPi * t), 0.0015f * std::sin(kPi * t)});
            }
            g.tube(c, 0.0011f, 6, true);
        }
        // temples folded behind the lenses: left one higher and further back
        for (int e = 0; e < 2; ++e) {
            float sx = e ? 1.0f : -1.0f;
            vec3 hp(sx * (cx + lw * 0.5f * 1.04f + 0.0010f), 0.0085f, -0.0032f);
            float zt = e ? -0.0060f : -0.0095f;
            float yt = e ? 0.0050f : 0.0070f;
            std::vector<vec3> c = {hp, hp + vec3(-sx * 0.002f, -0.0004f, zt + 0.0015f), vec3(sx * 0.040f, yt, zt),
                                   vec3(-sx * 0.030f, yt - 0.0015f, zt), vec3(-sx * 0.052f, yt - 0.006f, zt),
                                   vec3(-sx * 0.062f, yt - 0.016f, zt)};
            std::vector<vec3> path = smoothPath(c, 8);
            // metal part, then the acetate tip over the last ~32 mm
            size_t split = path.size() * 6 / 10;
            std::vector<vec3> a(path.begin(), path.begin() + long(split) + 1), b(path.begin() + long(split), path.end());
            g.tube(a, 0.00095f, 6, true);
            tips.tube(b, 0.0016f, 8, true);
        }
        // lay them face up on the book: front (+z) up, top of the lenses towards -z
        mat4 lay = translate({BX + 0.012f, 0, BZ + 0.012f}) * rotateY(-28.0f * kDegToRad) * rotX(-86.0f);
        g.transform(lay);
        lenses.transform(lay);
        tips.transform(lay);
        float minY = 1e9f;
        for (auto* mb : {&g, &tips})
            for (auto& v : mb->vertices) minY = std::fmin(minY, v.py);
        float lift = TY + BT - minY;
        for (auto* mb : {&g, &tips, &lenses})
            for (auto& v : mb->vertices) v.py += lift;
        for (auto& v : lenses.vertices) v.u = clearUV(0.14f), v.v = kClearU;
        rims.append(g);
    }
    // tumbler of water near the front corner on the bed side
    {
        vec3 o(-0.180f, TY + 0.0042f, 0.142f);  // stands on the cork coaster
        size_t g0 = lenses.vertices.size();
        lenses.lathe(o, {{0.0f, 0.0012f}, {0.0285f, 0.0003f}, {0.0318f, 0.0016f}, {0.0333f, 0.0060f}, {0.0371f, 0.0935f},
                        {0.0370f, 0.0952f}, {0.0361f, 0.0957f}, {0.0353f, 0.0945f}, {0.0318f, 0.0135f}, {0.0292f, 0.0108f},
                        {0.0f, 0.0098f}}, 48, false, false);
        // thin walls: faint; the 9 mm base and the rolled rim read denser, and the inner
        // wall below the water line (glass/water: little reflection, but refraction
        // darkens) a bit denser than above it
        for (size_t i = g0; i < lenses.vertices.size(); ++i) {
            const auto& vv = lenses.vertices[i];
            float h = vv.py - o.y;
            float rr = std::sqrt((vv.px - o.x) * (vv.px - o.x) + (vv.pz - o.z) * (vv.pz - o.z));
            bool inner = rr < 0.0318f + (0.0353f - 0.0318f) * clampf((h - 0.0135f) / 0.081f, 0.0f, 1.0f) + 0.0004f;
            float op = h < 0.0115f ? 0.40f : (h > 0.0925f ? 0.62f : (inner ? (h < 0.064f ? 0.12f : 0.035f) : 0.06f));
            lenses.vertices[i].u = lenses.vertices[i].v = clearUV(op);
            lenses.vertices[i].v = kClearU;
        }
        // water surface with a small meniscus
        size_t w0 = lenses.vertices.size();
        lenses.lathe(o, {{0.0f, 0.0640f}, {0.0300f, 0.0640f}, {0.0334f, 0.0646f}, {0.0339f, 0.0656f}}, 48, false, false);
        for (size_t i = w0; i < lenses.vertices.size(); ++i) lenses.vertices[i].u = clearUV(0.20f), lenses.vertices[i].v = kClearU;
    }


    // ---- small details: things used and put down ----
    MeshBuilder cork, plastic, nickel, hairB, pencilPaint;
    {
        // cork coaster under the tumbler: 4 mm disc, softly rounded edge
        vec3 c(-0.180f, TY, 0.142f);
        cork.lathe(c, {{0.0f, 0.0f}, {0.0440f, 0.0f}, {0.0462f, 0.0008f}, {0.0468f, 0.0021f}, {0.0462f, 0.0034f},
                       {0.0440f, 0.0042f}, {0.0f, 0.0042f}}, 48, true, true);
        // three coins in a loose spill near the front right (one partly on another)
        const vec3 cp[3] = {{0.150f, TY, 0.140f}, {0.168f, TY + 0.0019f, 0.128f}, {0.132f, TY, 0.118f}};
        const float cr[3] = {0.0118f, 0.0102f, 0.0093f};
        for (int i = 0; i < 3; ++i) {
            MeshBuilder coin;
            float r = cr[i], t = 0.0018f;
            coin.lathe({0, 0, 0}, {{0.0f, 0.0f}, {r - 0.0003f, 0.0f}, {r, 0.0003f}, {r, t - 0.0003f}, {r - 0.0003f, t},
                                    {r - 0.0012f, t}, {r - 0.0013f, t + 0.0002f}, {0.0f, t + 0.0002f}}, 28, true, true);
            float tilt = i == 1 ? 6.0f : 0.0f;
            coin.transform(translate(cp[i]) * rotZ(tilt));
            (i == 2 ? br : nickel).append(coin);
        }
        // pencil (hex, painted) lying diagonally, its sharpened tip towards the lamp
        {
            vec3 a(0.040f, TY + 0.0037f, 0.168f);
            float ang = 31.0f;
            mat4 xf = translate(a) * rotateY(ang * kDegToRad) * rotZ(-90.0f);  // pencil axis along +x
            MeshBuilder hex, wood, lead, fer, eraser;
            hex.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0036f, 0.0f}, {0.0040f, 0.0006f}, {0.0040f, 0.128f}, {0.0f, 0.128f}}, 6, true, false);
            wood.lathe({0, 0.128f, 0}, {{0.0040f, 0.0f}, {0.0026f, 0.0090f}, {0.0011f, 0.0160f}, {0.0f, 0.0160f}}, 12, false, false);
            lead.lathe({0, 0.1405f, 0}, {{0.0012f, 0.0f}, {0.0007f, 0.0030f}, {0.0002f, 0.0052f}, {0.0f, 0.0055f}}, 10, false, false);
            fer.lathe({0, -0.0085f, 0}, {{0.0040f, 0.0f}, {0.0041f, 0.001f}, {0.0040f, 0.0025f}, {0.0041f, 0.004f}, {0.0040f, 0.0085f}}, 14, false, false);
            eraser.lathe({0, -0.0140f, 0}, {{0.0f, 0.0f}, {0.0030f, 0.0f}, {0.0037f, 0.0010f}, {0.0037f, 0.0055f}}, 14, true, false);
            for (auto* mb : {&hex, &wood, &lead, &fer, &eraser}) mb->transform(xf);
            pencilPaint.append(hex);
            endG.append(wood);
            dark.append(lead);
            nickel.append(fer);
            cRust.append(eraser);
            // three curls of shavings beside it
            for (int k = 0; k < 3; ++k) {
                MeshBuilder sh;
                std::vector<vec3> c;
                for (int j = 0; j <= 10; ++j) {
                    float t = float(j) / 10.0f, a2 = t * 4.2f;
                    float rr = 0.0068f * (1.0f - 0.45f * t);
                    c.push_back({rr * std::cos(a2), 0.0012f + 0.0008f * t, rr * std::sin(a2)});
                }
                sh.tube(c, 0.0009f, 5, true);
                sh.transform(translate({0.072f + 0.014f * float(k), TY, 0.172f + 0.007f * float(k % 2)}) * rotateY(float(k) * 1.9f));
                endG.append(sh);
            }
        }
        // lip balm tube lying on its side
        {
            mat4 xf = translate({0.188f, TY + 0.0080f, 0.072f}) * rotateY(20.0f * kDegToRad) * rotX(90.0f);
            MeshBuilder lb, cap;
            lb.lathe({0, -0.034f, 0}, {{0.0f, 0.0f}, {0.0074f, 0.0f}, {0.0080f, 0.0008f}, {0.0080f, 0.026f}, {0.0076f, 0.0265f}, {0.0076f, 0.0275f}}, 24, true, false);
            cap.lathe({0, -0.0075f, 0}, {{0.0081f, 0.0f}, {0.0084f, 0.0006f}, {0.0084f, 0.032f}, {0.0078f, 0.0335f}, {0.0f, 0.0335f}}, 24, false, true);
            lb.transform(xf);
            cap.transform(xf);
            plastic.append(lb);
            cTeal.append(cap);
        }
        // fabric hair tie, slightly flattened and twisted, near the lamp foot
        {
            std::vector<vec3> c;
            for (int k = 0; k <= 40; ++k) {
                float a = 2.0f * kPi * float(k) / 40.0f;
                float rr = 0.0155f + 0.0015f * std::sin(3.0f * a);
                c.push_back({0.030f + rr * std::cos(a) * 1.08f, TY + 0.0026f + 0.0006f * std::sin(2.0f * a), -0.030f + rr * std::sin(a)});
            }
            c.back() = c.front();
            hairB.tube(c, 0.0026f, 8, false);
        }
        // folded note tucked under the book's left edge (two panels, slightly open fold)
        {
            mat4 xf = translate({-0.165f, TY, -0.040f}) * rotateY(14.0f * kDegToRad);
            MeshBuilder note;
            note.sheet(6, 2, [&](float s, float t) {
                float x = -0.040f + s * 0.074f, z = (t - 0.5f) * 0.105f;
                float y = 0.0004f + 0.0022f * std::exp(-((s - 0.0f) * 9.0f) * ((s - 0.0f) * 9.0f));
                return vec3(x, y, z);
            });
            note.transform(xf);
            pages.append(note);
        }
        // phone charging cable: comes up over the back edge, lies in loose loops, USB-C end
        {
            const float r = 0.0017f;
            std::vector<vec3> c = {{-0.060f, r, -0.300f}, {-0.105f, r, -0.240f}, {-0.122f, 0.020f, -0.2060f}, {-0.121f, 0.25f, -0.1995f},
                                   {-0.118f, TY - 0.030f, -0.1972f}, {-0.117f, TY - 0.004f, -0.1960f},
                                   {-0.115f, TY + r, -0.183f}, {-0.105f, TY + r, -0.150f}, {-0.070f, TY + r, -0.132f},
                                   {-0.040f, TY + r, -0.150f}, {-0.052f, TY + r, -0.172f}, {-0.090f, TY + r, -0.160f},
                                   {-0.118f, TY + r, -0.118f}, {-0.130f, TY + r, -0.092f}};
            std::vector<vec3> path = smoothPath(c, 6);
            for (vec3& q : path) q.y = std::fmax(q.y, r + 0.0002f);
            plastic.tube(path, r, 8, true);
            vec3 end = c.back(), dir = normalize(c.back() - c[c.size() - 2]);
            float ya = std::atan2(dir.x, dir.z);
            mat4 xf = translate(end) * rotateY(ya);
            MeshBuilder strain, body, plug;
            strain.lathe({0, 0, 0}, {{0.0019f, 0.0f}, {0.0026f, 0.012f}}, 12, false, false);
            strain.transform(xf * translate({0, r, 0}) * rotX(90.0f));
            body.roundedBox({-0.0045f, 0.0f, 0.010f}, {0.0045f, 0.0058f, 0.032f}, 0.0018f, 3);
            body.transform(xf);
            plug.roundedBox({-0.0042f, 0.0016f, 0.032f}, {0.0042f, 0.0042f, 0.0405f}, 0.0012f, 3);
            plug.transform(xf);
            plastic.append(strain);
            plastic.append(body);
            nickel.append(plug);
        }
        // lamp cord: inline rocker switch on the hanging part and a two-pin plug on the floor
        {
            vec3 sp(LX + 0.052f, 0.25f, -0.2062f);
            plastic.roundedBox(sp + vec3(-0.0085f, -0.030f, -0.0065f), sp + vec3(0.0085f, 0.030f, 0.0065f), 0.0035f, 3);
            plastic.roundedBox(sp + vec3(-0.0042f, -0.006f, -0.0085f), sp + vec3(0.0042f, 0.010f, -0.0050f), 0.0012f, 2);
            vec3 pe(LX - 0.170f, 0.0f, -0.125f);
            vec3 d = normalize(vec3(-0.030f, 0, 0.045f));
            float ya = std::atan2(d.x, d.z);
            mat4 xf = translate(pe) * rotateY(ya);
            MeshBuilder pl, pins;
            pl.roundedBox({-0.012f, 0.0f, -0.004f}, {0.012f, 0.016f, 0.034f}, 0.004f, 3);
            pins.cylinder({0, 0, 0}, 0.0020f, 0.019f, 10);
            pins.transform(translate({-0.0095f, 0.008f, 0.033f}) * rotX(90.0f));
            MeshBuilder p2;
            p2.cylinder({0, 0, 0}, 0.0020f, 0.019f, 10);
            p2.transform(translate({0.0095f, 0.008f, 0.033f}) * rotX(90.0f));
            pins.append(p2);
            pl.transform(xf);
            pins.transform(xf);
            plastic.append(pl);
            nickel.append(pins);
        }
        // slotted brass screws holding the back panel (visible from behind) and the pull's roses
        for (int i = 0; i < 6; ++i) {
            float x = (i % 3 - 1) * 0.16f, y = (i < 3) ? yBot + st + 0.03f : yTopU - 0.03f;
            MeshBuilder sc;
            sc.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0040f, 0.0f}, {0.0038f, 0.0006f}, {0.0028f, 0.0013f}, {0.0f, 0.0015f}}, 14, false, true);
            sc.box({-0.0035f, 0.0010f, -0.0004f}, {0.0035f, 0.0017f, 0.0004f});  // slot reads as a dark line from the edges
            sc.transform(translate({x, y, zb + 0.0075f}) * rotZ(float(i) * 37.0f) * rotX(-90.0f));
            br.append(sc);
        }
        // felt glide discs under the ferrules
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            const float sa = 5.0f * kDegToRad;
            float L = (yBot + 0.0012f) / std::cos(sa);
            vec3 foot = vec3(sx * (xs - 0.045f), 0, sz * (cd / 2 - 0.045f)) + normalize(vec3(sx, 0, sz)) * (L * std::sin(sa) * 0.98f);
            hairB.lathe(foot, {{0.0f, 0.0f}, {0.0098f, 0.0f}, {0.0102f, 0.0010f}, {0.0098f, 0.0017f}, {0.0f, 0.0017f}}, 16, true, true);
        }
    }

    // ---- emit ----
    m.b.append(fA); m.emit(oakA);
    m.b.append(fB); m.emit(oakB);
    m.b.append(fIn); m.emit(oakIn);
    m.b.append(endG); m.emit(oakEnd);
    m.b.append(dark); m.emit(voidM);
    m.b.append(br); m.b.append(ferr); m.emit(brass);
    m.b.append(glazeB); m.emit(glaze);
    m.b.append(bisqueB); m.emit(bisque);
    m.b.append(shade); m.emit(shadeM, true);
    m.b.append(bulb); m.emit(bulbM);
    m.b.append(cable); m.emit(cableM);
    m.b.append(pages); m.emit(paperM);
    m.b.append(cGreen); m.emit(bookGreen, true);
    m.b.append(cSlate); m.emit(bookSlate, true);
    m.b.append(cRust); m.emit(bookRust, true);
    m.b.append(cCream); m.emit(pbCream);
    m.b.append(cTeal); m.emit(pbTeal);
    m.b.append(cOchre); m.emit(pbOchre);
    m.b.append(ribbon); m.emit(ribbonM, true);
    m.b.append(rims); m.emit(steel);
    m.b.append(tips); m.emit(acetate);
    // (lens and pad UVs were set where they were built)
    m.b.append(cork); m.emit(corkM);
    m.b.append(plastic); m.emit(plasticM);
    m.b.append(nickel); m.emit(nickelM);
    m.b.append(hairB); m.emit(feltM);
    m.b.append(pencilPaint); m.emit(pencilM);
    m.b.append(lenses); m.emit(clearM, true, true);

}
