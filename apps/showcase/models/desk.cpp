// Work desk, 1.30 x 0.65 m, top surface at exactly 0.75 m.
// Solid oak top (28 mm, eight full-length edge-glued staves, matte lacquer, eased
// edges) on a slim powder-coated steel frame: four 30 mm square-tube legs on screw-in
// levelling glides, 40 x 20 mm side rails and a back rail welded under the top. Under
// the front a hanging oak pencil drawer: two cheeks and a bottom panel screwed to the
// top, an inset drawer front with 2.5 mm reveals and a round-bar steel D pull.
// Wear: the lacquer is polished where the forearms rest and around the mouse place,
// a faint old mug ring, dust along the back edge by the wall.
// Front +Z (where you sit), origin at the floor centre.
#include "model.h"

#include <algorithm>
#include <functional>

namespace {
using namespace showcase;

// ---------------------------------------------------------------------------
// Noise with independent periods along x and y (tileable when the periods are set).
inline uint32_t dhash(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 2654435761u ^ (uint32_t(y) * 2246822519u + s * 3266489917u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    h *= 3266489917u;
    return h ^ (h >> 16);
}
inline float dh01(int x, int y, uint32_t s) { return float(dhash(x, y, s) & 0xFFFFFF) / 16777215.0f; }
inline int dwrap(int a, int p) { return p > 0 ? ((a % p) + p) % p : a; }
float vnz(float x, float y, uint32_t s, int px = 0, int py = 0) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - float(xi), fy = y - float(yi);
    fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
    fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    int x0 = dwrap(xi, px), x1 = dwrap(xi + 1, px), y0 = dwrap(yi, py), y1 = dwrap(yi + 1, py);
    float a = dh01(x0, y0, s), b = dh01(x1, y0, s), c = dh01(x0, y1, s), d = dh01(x1, y1, s);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
float fbz(float x, float y, uint32_t s, int oct, int px = 0, int py = 0) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        sum += amp * vnz(x, y, s + uint32_t(i) * 7919u, px, py);
        norm += amp;
        x *= 2; y *= 2; px *= 2; py *= 2;
        amp *= 0.5f;
    }
    return sum / norm;
}
inline float smooth01(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline vec3 lerp3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }

// ---------------------------------------------------------------------------
// Oak. One unique (non-tiled) texture, 1.40 m along the grain (u) x 0.72 m across (v).
// The top owns the whole window (x -> u, z -> v); small parts borrow quiet regions of it.
// The top is glued up from eight staves running its full length; each stave is cut
// from its own log, flat-sawn (growth rings cut by the board plane -> cathedral arches)
// or rift-sawn (nearly straight lines with silver ray flecks). Ring positions are
// domain-warped so no line is ever a clean sine.
constexpr float kOU = 1.40f, kOV = 0.72f;
constexpr float kTopU0 = 0.05f, kTopV0 = 0.035f;   // top surface: u = x + 0.65 + kTopU0, v = z + 0.325 + kTopV0
constexpr float kStave[] = {0.0f, 0.113f, 0.199f, 0.275f, 0.360f, 0.442f, 0.524f, 0.606f, 0.72f};
constexpr int kStaves = 8;

struct Oak {
    float early;   // 0..1 porous earlywood band
    float pores;   // open pores
    float fleck;   // ray fleck
    float glue;    // distance to the nearest glue line (m)
    int stave;
    float tone;    // per-stave tone shift
    float warm;    // per-stave hue shift
};

Oak oakAt(float x, float y) {   // metres in the texture window
    int s = 0;
    while (s < kStaves - 1 && y >= kStave[s + 1]) ++s;
    float y0 = kStave[s], y1 = kStave[s + 1], w = y1 - y0;
    uint32_t sd = 7100u + uint32_t(s) * 131u;
    float h1 = dh01(s, 1, sd), h2 = dh01(s, 2, sd), h3 = dh01(s, 3, sd), h4 = dh01(s, 4, sd), h5 = dh01(s, 5, sd);
    float xs = x + 5.0f * h5;                    // each stave from another stretch of its log
    float density = 200.0f + 70.0f * h2;         // growth rings per metre (3.7 - 5 mm)
    // domain warp across the grain: slow sweeps plus a finer wobble
    float warp = 0.006f * (fbz(xs * 1.3f, y * 16.0f, sd + 1, 3) - 0.5f) + 0.0010f * (vnz(xs * 7.0f, y * 90.0f, sd + 2) - 0.5f);
    float yw = y + warp;
    bool flat = !(s == 2 || s == 5);
    // Growth rings are cylinders around the log's pith. Flat-sawn: the board lies 6-20 cm
    // from the pith, the log tapers and the saw line is not parallel to it, so the rings
    // cut the surface in wide flames and cathedral arches. Rift-sawn: the pith is far to
    // the side, the rings meet the surface steeply -> close, nearly straight lines.
    float yc, d;
    if (flat) {
        yc = y0 + w * (0.15f + 0.7f * h3) + 0.012f * (vnz(xs * 0.7f, 0.5f, sd + 3) - 0.5f);
        d = 0.07f + 0.12f * h4 + (h1 < 0.5f ? -1.0f : 1.0f) * (0.012f + 0.02f * std::fabs(h1 - 0.5f)) * (x - 0.7f) + 0.04f * (fbz(xs * 0.75f, 1.5f, sd + 4, 3) - 0.5f);
        d = std::fmax(d, 0.025f);
    } else {
        yc = y0 - (0.10f + 0.10f * h3);
        d = 0.012f + 0.02f * h4 + 0.01f * (vnz(xs * 0.8f, 1.5f, sd + 4) - 0.5f);
    }
    float dy = yw - yc;
    float r = std::sqrt(dy * dy + d * d);
    float ang = std::atan2(dy, d);
    r += 0.0012f * (fbz(ang * 3.0f + 7.0f * float(s), xs * 1.6f, sd + 5, 2) - 0.5f);
    // irregular ring widths (good and poor years)
    float phase = r * density + 5.0f * fbz(r * 22.0f, float(s) * 3.1f, sd + 7, 3);
    float rift = flat ? 0.0f : 1.0f;
    int ring = int(std::floor(phase));
    float f = phase - float(ring);
    float hr = dh01(ring, s, sd + 8);
    float ew = 0.20f + 0.12f * hr;
    float early = smooth01(0.0f, 0.07f, f) * (1.0f - smooth01(ew, ew + 0.16f, f));
    early = std::fmax(early * (0.70f + 0.30f * hr), 0.25f * smooth01(0.6f, 1.0f, f));   // latewood darkens before the next ring
    if (!flat) early *= 0.75f;
    // pores: the earlywood band is broken into short dark dashes
    float pn = vnz(x * 60.0f, yw * 330.0f, sd + 9);
    early *= 0.65f + 0.55f * pn;
    // silver ray flecks (only on the quartered staves)
    float fl = vnz(xs * 26.0f + 2.0f * vnz(y * 40.0f, xs * 2.0f, sd + 10), yw * 210.0f, sd + 11);
    float fleck = rift * smooth01(0.80f, 0.92f, fl);
    // open pores everywhere (oak is ring-porous: coarse in the earlywood, sparse in the
    // latewood): short dark dashes along the grain, 2-3 texels across
    float pp = vnz(x * 300.0f + 0.6f * vnz(yw * 200.0f, x * 9.0f, sd + 13), yw * 450.0f, sd + 12);
    float pores = smooth01(0.62f, 0.86f, pp) * (0.30f + 0.70f * clampf(early * 1.4f, 0.0f, 1.0f));
    float glue = std::fmin(y - y0, y1 - y);
    if (s == 0) glue = y1 - y;
    if (s == kStaves - 1) glue = y - y0;
    return {clampf(early, 0.0f, 1.0f), pores, fleck, glue, s, dh01(s, 9, sd) - 0.5f, dh01(s, 10, sd) - 0.5f};
}

vec4 oakAlbedo(float u, float v) {
    float x = u * kOU, y = v * kOV;
    Oak o = oakAt(x, y);
    vec3 light = srgb(204, 160, 110), dark = srgb(128, 84, 46);
    float tone = fbz(x * 1.6f, y * 5.0f, 7301, 3) - 0.5f;   // soft blotches within a stave
    float streaks = fbz(x * 0.8f, y * 60.0f, 7304, 3) - 0.5f; // long colour streaks along the grain
    float k = clampf(0.46f * o.early + 0.30f * tone + 0.24f * streaks + 0.15f, 0.0f, 1.0f);
    vec3 c = lerp3(light, dark, k);
    c = c * (1.0f + 0.10f * o.tone);
    c = vec3(c.x * (1.0f + 0.04f * o.warm), c.y, c.z * (1.0f - 0.05f * o.warm));
    c = lerp3(c, srgb(212, 182, 140), 0.25f * o.fleck);
    c = c * (1.0f - 0.22f * o.pores);
    // tiny dark knot pins (sound pin knots, ~2 mm) in two staves
    for (int kn = 0; kn < 3; ++kn) {
        float kx = 0.2f + 1.0f * dh01(kn, 1, 7305), ky = kStave[1 + kn * 3] - 0.03f * dh01(kn, 2, 7305);
        float dd = std::sqrt((x - kx) * (x - kx) * 0.15f + (y - ky) * (y - ky));
        c = lerp3(c, srgb(92, 60, 34), 0.6f * smooth01(0.0035f, 0.001f, dd));
    }
    // a faint grey mineral streak in one stave
    if (o.stave == 5) {
        float ms = std::exp(-std::pow((y - 0.47f - 0.01f * (vnz(x * 3.0f, 0.3f, 7302) - 0.5f)) / 0.004f, 2.0f));
        ms *= smooth01(0.25f, 0.45f, x) * smooth01(0.95f, 0.75f, x) * (0.6f + 0.4f * vnz(x * 12.0f, 0.7f, 7303));
        c = lerp3(c, srgb(120, 104, 86), 0.35f * ms);
    }
    c = c * (1.0f - 0.18f * smooth01(0.0009f, 0.0f, o.glue));
    float rough = 0.42f + 0.05f * o.early + 0.10f * o.pores - 0.06f * o.fleck + 0.03f * tone;

    // --- use marks, in top coordinates (metres, desk centre = 0) ---
    float X = x - kTopU0 - 0.65f, Z = y - kTopV0 - 0.325f;
    if (std::fabs(X) < 0.66f && Z > -0.36f && Z < 0.36f) {
        // dust film along the back edge (by the wall) and in the back corners
        float dn = fbz(x * 60.0f, y * 60.0f, 7311, 3);
        float dust = smooth01(-0.235f, -0.31f, Z) * (0.45f + 0.55f * dn);
        dust = std::fmax(dust, smooth01(0.50f, 0.64f, std::fabs(X)) * smooth01(-0.10f, -0.30f, Z) * 0.6f * dn);
        c = lerp3(c, srgb(168, 160, 150), 0.26f * dust);
        // fine hairline scratches in the lacquer in front of the sitter (catch the light)
        float sc = vnz(x * 3.0f + 40.0f * y, y * 900.0f - x * 30.0f, 7314);
        float scr = smooth01(0.93f, 0.985f, sc) * smooth01(0.0f, 0.2f, Z) * std::exp(-std::pow((X + 0.05f) / 0.45f, 2.0f));
        rough += 0.08f * scr;
        c = c * (1.0f + 0.05f * scr);
        rough += 0.22f * dust;
        // forearms and hands: polished, very slightly darker lacquer at the front (chair at X ~ -0.07)
        float fx = (X + 0.08f) / 0.36f;
        float arms = std::exp(-fx * fx * fx * fx) * smooth01(0.10f, 0.30f, Z);
        float an = fbz(x * 18.0f, y * 18.0f, 7312, 3);
        arms *= 0.6f + 0.6f * (an - 0.5f);
        c = c * (1.0f - 0.05f * arms);
        rough -= 0.13f * arms;
        // mouse place, right of the sitter
        float mx = (X - 0.30f) / 0.09f, mz = (Z - 0.13f) / 0.10f;
        float mouse = std::exp(-(mx * mx + mz * mz)) * (0.7f + 0.5f * (an - 0.5f));
        rough -= 0.10f * mouse;
        c = c * (1.0f - 0.03f * mouse);
        // an old mug ring
        float rx = X - 0.47f, rz = Z + 0.02f;
        float rr = std::sqrt(rx * rx + rz * rz);
        float ring = smooth01(0.0035f, 0.0005f, std::fabs(rr - 0.041f)) * (0.35f + 0.65f * vnz(std::atan2(rz, rx) * 2.5f + 10.0f, 0.5f, 7313));
        c = c * (1.0f - 0.06f * ring);
        rough += 0.10f * ring;
        // front edge face (v beyond the top): lacquer worn thin in the middle
        if (Z > 0.325f) {
            float e = std::exp(-std::pow((X + 0.07f) / 0.30f, 2.0f)) * (0.6f + 0.6f * (an - 0.5f));
            c = c * (1.0f + 0.07f * e);
            rough += 0.12f * e;
        }
    }
    return vec4(c.x, c.y, c.z, clampf(rough, 0.22f, 0.8f));
}

float oakHeight(float u, float v) {
    Oak o = oakAt(u * kOU, v * kOV);
    return 0.62f - 0.25f * o.early - 0.10f * o.pores + 0.06f * o.fleck - 0.25f * smooth01(0.0008f, 0.0f, o.glue);
}

// ---------------------------------------------------------------------------
// Powder coat: a 0.25 m tileable tile of fine orange peel, slight mottling of the
// sheen, and a few soft hand smudges (a little glossier).
constexpr float kSteelTile = 0.25f;
vec4 steelAlbedo(float u, float v) {
    float peel = fbz(u * 200.0f, v * 200.0f, 7401, 2, 200, 200);
    float mot = fbz(u * 6.0f, v * 6.0f, 7402, 3, 6, 6);
    float smudge = smooth01(0.62f, 0.80f, fbz(u * 4.0f, v * 9.0f, 7403, 3, 4, 9));
    // scuffs: short pale nicks where shoes and the chair base knock the frame
    float nk = fbz(u * 40.0f, v * 12.0f, 7404, 2, 40, 12);
    float scuff = smooth01(0.80f, 0.86f, nk) * smooth01(0.5f, 0.7f, fbz(u * 3.0f, v * 2.0f, 7405, 2, 3, 2));
    vec3 c = srgb(44, 45, 47) * (0.97f + 0.06f * mot);
    c = lerp3(c, srgb(70, 70, 72), 0.14f * scuff);
    float r = 0.50f + 0.08f * (peel - 0.5f) + 0.06f * (mot - 0.5f) - 0.12f * smudge + 0.10f * scuff;
    return vec4(c.x, c.y, c.z, r);
}
float steelHeight(float u, float v) { return fbz(u * 200.0f, v * 200.0f, 7401, 2, 200, 200); }

// ---------------------------------------------------------------------------
// Geometry helpers.

// Faces of a single roundedBox are separate vertex grids; finds, for every vertex,
// the face it belongs to (0..5 = +X,-X,+Y,-Y,+Z,-Z) from connected components.
std::vector<int> faceOfVertex(const MeshBuilder& t) {
    std::vector<int> parent(t.vertices.size());
    for (size_t i = 0; i < parent.size(); ++i) parent[i] = int(i);
    std::function<int(int)> find = [&](int a) { return parent[a] == a ? a : (parent[a] = find(parent[a])); };
    for (size_t k = 0; k + 2 < t.indices.size(); k += 3)
        for (int q = 1; q < 3; ++q) parent[find(int(t.indices[k + q]))] = find(int(t.indices[k]));
    std::vector<vec3> sum(t.vertices.size(), vec3(0, 0, 0));
    for (size_t i = 0; i < t.vertices.size(); ++i) sum[find(int(i))] += vec3(t.vertices[i].nx, t.vertices[i].ny, t.vertices[i].nz);
    std::vector<int> face(t.vertices.size());
    for (size_t i = 0; i < t.vertices.size(); ++i) {
        vec3 n = sum[find(int(i))];
        int a = std::fabs(n.x) > std::fabs(n.y) ? (std::fabs(n.x) > std::fabs(n.z) ? 0 : 2) : (std::fabs(n.y) > std::fabs(n.z) ? 1 : 2);
        face[i] = a * 2 + (n[a] > 0 ? 0 : 1);
    }
    return face;
}

// Solid-wood part: rounded box with UVs (metres) following the grain along axis g,
// shifted by `off` into its own window of the oak texture. Long-grain faces go to
// `face`, end-grain faces to `end` (end grain: rings run across the wide axis).
void woodPart(MeshBuilder& face, MeshBuilder& end, vec3 mn, vec3 mx, float r, int g, vec2 off, int seg = 3) {
    MeshBuilder t;
    t.roundedBox(mn, mx, r, seg);
    std::vector<int> fv = faceOfVertex(t);
    vec3 ext = mx - mn;
    for (size_t i = 0; i < t.vertices.size(); ++i) {
        auto& v = t.vertices[i];
        vec3 p(v.px, v.py, v.pz);
        int f = fv[i] / 2;
        if (f != g) {
            int o = 3 - f - g;
            v.u = p[g] - mn[g] + off.x;
            v.v = p[o] - mn[o] + off.y;
        } else {
            int a = (g + 1) % 3, b = (g + 2) % 3;
            int thin = ext[a] < ext[b] ? a : b, wide = thin == a ? b : a;
            v.u = (p[wide] - mn[wide]) * 0.25f + 0.02f + off.x * 0.1f;
            v.v = (p[thin] - mn[thin]) + off.y + 0.003f;
        }
    }
    MeshBuilder a, b;
    for (size_t k = 0; k + 2 < t.indices.size(); k += 3) {
        bool isEnd = fv[t.indices[k]] / 2 == g;
        MeshBuilder& dst = isEnd ? b : a;
        uint32_t base = uint32_t(dst.vertices.size());
        for (int q = 0; q < 3; ++q) dst.vertices.push_back(t.vertices[t.indices[k + q]]);
        dst.indices.insert(dst.indices.end(), {base, base + 1, base + 2});
    }
    face.append(a);
    end.append(b);
}

mat4 basis3(vec3 cx, vec3 cy, vec3 cz, vec3 t) {
    mat4 r = mat4::identity();
    r.c[0] = vec4(cx, 0);
    r.c[1] = vec4(cy, 0);
    r.c[2] = vec4(cz, 0);
    r.c[3] = vec4(t, 1);
    return r;
}

std::vector<vec3> catmull(const std::vector<vec3>& c, int per) {
    std::vector<vec3> out;
    size_t n = c.size();
    for (size_t i = 0; i + 1 < n; ++i) {
        vec3 p0 = c[i > 0 ? i - 1 : i], p1 = c[i], p2 = c[i + 1], p3 = c[i + 2 < n ? i + 2 : i + 1];
        for (int k = 0; k < per; ++k) {
            float t = float(k) / float(per), t2 = t * t, t3 = t2 * t;
            out.push_back(0.5f * ((2.0f * p1) + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
        }
    }
    out.push_back(c.back());
    return out;
}

// Arc of points (for bent bar).
void arcPts(std::vector<vec3>& out, vec3 c, vec3 e0, vec3 e1, float r, float a0, float a1, int n) {
    for (int i = 0; i <= n; ++i) {
        float a = a0 + (a1 - a0) * float(i) / float(n);
        out.push_back(c + e0 * (r * std::cos(a)) + e1 * (r * std::sin(a)));
    }
}

}  // namespace

D3_MODEL(desk, "Oak work desk on a black steel frame with a pencil drawer, top at 0.75 m", 1.30f, 0.75f, 0.65f) {
    using namespace showcase;
    // ---- textures and materials ----
    int oakTex = m.texture("desk/oak", oakAlbedo, oakHeight, 0.12f);
    int stTex = m.texture("desk/powder", steelAlbedo, steelHeight, 0.035f);
    auto oakMat = [&](const char* name, vec3 tint) {
        Material o;
        o.name = name;
        o.albedo = tint;
        o.albedoTexture = oakTex;
        o.normalTexture = oakTex;
        o.uvScaleU = 1.0f / kOU;
        o.uvScaleV = 1.0f / kOV;
        return m.material(o);
    };
    uint32_t oakTop = oakMat("desk/oak-top", vec3(1.0f));
    uint32_t oakEnd = oakMat("desk/oak-end", vec3(0.78f, 0.72f, 0.68f));
    uint32_t oakPart = oakMat("desk/oak-parts", vec3(0.98f, 0.96f, 0.94f));
    uint32_t oakIn = oakMat("desk/oak-inside", vec3(0.34f, 0.31f, 0.29f));
    Material st;
    st.name = "desk/steel";
    st.albedo = vec3(1.0f);
    st.albedoTexture = stTex;
    st.normalTexture = stTex;
    st.uvScaleU = st.uvScaleV = 1.0f / kSteelTile;
    uint32_t steel = m.material(st);
    auto plain = [&](const char* name, vec3 albedo, float rough, float metal = 0.0f) {
        Material o;
        o.name = name;
        o.albedo = albedo;
        o.roughness = rough;
        o.metallic = metal;
        return m.material(o);
    };
    uint32_t glide = plain("desk/glide", srgb(26, 26, 27), 0.55f);
    uint32_t zinc = plain("desk/zinc", vec3(0.62f, 0.62f, 0.60f), 0.45f, 1.0f);
    uint32_t shadow = plain("desk/cavity", srgb(30, 26, 22), 0.9f);

    const float W = 1.30f, Dp = 0.65f, H = 0.75f, T = 0.028f;
    const float yU = H - T;   // underside of the top

    // ---- top: front/back edges wrap onto the outer staves, ends show end grain ----
    {
        MeshBuilder t;
        t.roundedBox({-W / 2, yU, -Dp / 2}, {W / 2, H, Dp / 2}, 0.0058f, 5);
        // a real glued-up top is never dead flat: a very slight cup across the width
        // and a hair of sag between the legs
        for (auto& v : t.vertices) {
            float cx = v.px / (W / 2), cz = v.pz / (Dp / 2);
            v.py += 0.0006f * cz * cz - 0.0007f * (1.0f - cx * cx);
        }
        std::vector<int> fv = faceOfVertex(t);
        for (size_t i = 0; i < t.vertices.size(); ++i) {
            auto& v = t.vertices[i];
            float u = v.px + W / 2 + kTopU0;
            float vv = v.pz + Dp / 2 + kTopV0;
            switch (fv[i]) {
                case 4: vv = Dp + kTopV0 + (H - v.py); break;               // front edge
                case 5: vv = kTopV0 - (H - v.py); break;                    // back edge
                case 0: case 1:                                             // ends: end grain
                    u = 0.015f + (v.pz + Dp / 2) * 0.05f + (fv[i] == 0 ? 0.0f : 0.01f);
                    vv = 0.36f + (v.py - yU) + v.pz * 0.04f;
                    break;
                default: break;
            }
            v.u = u;
            v.v = vv;
        }
        MeshBuilder side, ends;
        for (size_t k = 0; k + 2 < t.indices.size(); k += 3) {
            int f = fv[t.indices[k]];
            MeshBuilder& dst = (f <= 1) ? ends : side;
            uint32_t base = uint32_t(dst.vertices.size());
            for (int q = 0; q < 3; ++q) dst.vertices.push_back(t.vertices[t.indices[k + q]]);
            dst.indices.insert(dst.indices.end(), {base, base + 1, base + 2});
        }
        m.b.append(side);
        m.emit(oakTop);
        m.b.append(ends);
        m.emit(oakEnd);
    }

    // ---- hanging pencil drawer ----
    const float cz0 = -0.20f, cz1 = 0.30f;          // case depth (front plane z = 0.30)
    const float cx = 0.30f, ch = 0.018f;            // outer half width, cheek thickness
    const float cy0 = 0.648f, by1 = 0.660f;         // case bottom, top of the bottom panel
    const float gap = 0.0025f;
    {
        MeshBuilder face, end;
        for (int s = 0; s < 2; ++s) {
            float sx = s ? 1.0f : -1.0f;
            vec3 a(sx > 0 ? cx - ch : -cx, cy0, cz0), b(sx > 0 ? cx : -cx + ch, yU, cz1);
            woodPart(face, end, a, b, 0.002f, 2, {0.10f + 0.55f * float(s), 0.215f + 0.03f * float(s)}, 2);
        }
        woodPart(face, end, {-cx + ch, cy0, cz0}, {cx - ch, by1, cz1}, 0.0015f, 0, {0.70f, 0.150f}, 2);
        woodPart(face, end, {-cx + ch, by1, cz0}, {cx - ch, yU, cz0 + 0.012f}, 0.001f, 0, {0.70f, 0.09f}, 1);
        // drawer front: inset, 2.5 mm reveals, set 1.5 mm behind the case front
        // the drawer was last pushed shut not quite all the way: 22 mm out
        const float dOpen = 0.022f;
        float fx = cx - ch - gap, fy0 = by1 + gap, fy1 = yU - gap, fz1 = cz1 - 0.0015f + dOpen;
        woodPart(face, end, {-fx + 0.0007f, fy0 - 0.0004f, fz1 - 0.018f}, {fx + 0.0007f, fy1 - 0.0004f, fz1 + 0.0006f}, 0.0016f, 0, {0.14f, 0.374f}, 3);
        // drawer box sides and bottom (12 mm oak), now visible in the gap behind the front
        woodPart(face, end, {-fx + 0.002f, fy0 + 0.004f, cz0 + 0.03f + dOpen}, {-fx + 0.014f, fy1 - 0.006f, fz1 - 0.017f}, 0.001f, 2, {0.3f, 0.10f}, 1);
        woodPart(face, end, {fx - 0.014f, fy0 + 0.004f, cz0 + 0.03f + dOpen}, {fx - 0.002f, fy1 - 0.006f, fz1 - 0.017f}, 0.001f, 2, {0.3f, 0.12f}, 1);
        woodPart(face, end, {-fx + 0.002f, fy0 + 0.001f, cz0 + 0.03f + dOpen}, {fx - 0.002f, fy0 + 0.006f, fz1 - 0.017f}, 0.0008f, 0, {0.5f, 0.30f}, 1);
        m.b.append(face);
        m.emit(oakPart);
        m.b.append(end);
        m.emit(oakEnd);
        // what the reveals show: drawer sides' top edges and darkness
        MeshBuilder in, inEnd;
        // inside of the drawer: a few pencils and an eraser rolled to the front
        for (int k = 0; k < 3; ++k) {
            float px = -0.18f + 0.07f * float(k) + 0.02f * m.rng.range(-1.0f, 1.0f);
            float a = (12.0f + 9.0f * float(k)) * (k & 1 ? -1.0f : 1.0f);
            MeshBuilder pc;
            pc.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0012f, 0.004f}, {0.0036f, 0.022f}, {0.0036f, 0.17f}, {0.0f, 0.172f}}, 6);
            pc.transform(translate({px, fy0 + 0.010f, fz1 - 0.05f}) * rotateY(a * kDegToRad) * rotX(-90.0f));
            in.append(pc);
        }
        in.roundedBox({0.08f, fy0 + 0.006f, fz1 - 0.045f}, {0.12f, fy0 + 0.016f, fz1 - 0.025f}, 0.002f, 1);
        m.b.append(in);
        m.b.append(inEnd);
        m.emit(oakIn);
        m.b.box({-cx + ch, by1, cz0 + 0.013f}, {cx - ch, yU, cz1 - 0.02f});
        // turn the box inside out: we look into the cavity from the front
        for (size_t k = 0; k + 2 < m.b.indices.size(); k += 3) std::swap(m.b.indices[k + 1], m.b.indices[k + 2]);
        for (auto& v : m.b.vertices) { v.nx = -v.nx; v.ny = -v.ny; v.nz = -v.nz; }
        m.emit(shadow, false, false);

        // steel D pull, 96 mm centres, 9 mm round bar, 24 mm standoff
        float py = 0.5f * (fy0 + fy1), pz = fz1;
        const float rb = 0.0045f, cc = 0.048f, so = 0.024f, rr = 0.007f;
        std::vector<vec3> path;
        path.push_back({-cc, py, pz - 0.002f});
        path.push_back({-cc, py, pz + so - rr - 0.002f});
        arcPts(path, {-cc + rr, py, pz + so - rr}, {-1, 0, 0}, {0, 0, 1}, rr, 0.0f, 0.5f * kPi, 6);
        arcPts(path, {cc - rr, py, pz + so - rr}, {0, 0, 1}, {1, 0, 0}, rr, 0.0f, 0.5f * kPi, 6);
        path.push_back({cc, py, pz - 0.002f});
        m.b.tube(path, rb, 14, true);
        // rosettes where the posts meet the front
        for (int s = 0; s < 2; ++s) {
            MeshBuilder ro;   // built around Y, turned to face +Z
            ro.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0072f, 0.0f}, {0.0072f, 0.0012f}, {0.0062f, 0.0024f}, {0.0f, 0.0026f}}, 20, false, true);
            ro.transform(translate({(s ? cc : -cc), py, pz}) * rotX(90.0f));
            m.b.append(ro);
        }
        m.emit(steel);
    }

    // ---- steel frame ----
    {
        const float lx = W / 2 - 0.055f, lz = Dp / 2 - 0.055f, lw = 0.015f;   // leg centres, half width
        const float gy = 0.012f;                                              // glide height
        const float glideOut[4] = {0.0f, 0.0026f, 0.0011f, 0.0042f};   // each glide screwed out to level the desk
        const float plY = yU - 0.005f;                                  // 5 mm mounting plates screwed under the top
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            float lean = 0.0006f * float((i * 5) % 3 - 1);   // tiny weld distortion
            MeshBuilder lg;
            lg.roundedBox({sx * lx - lw, gy + glideOut[i], sz * lz - lw}, {sx * lx + lw, plY, sz * lz + lw}, 0.0028f, 2);
            for (auto& v : lg.vertices) v.px += lean * (plY - v.py) / plY;
            m.b.append(lg);
            // mounting plate, wider than the tube, with softly broken edges
            m.b.roundedBox({sx * lx - lw - 0.012f, plY, sz * lz - lw - 0.012f}, {sx * lx + lw + 0.012f, yU - 0.0004f, sz * lz + lw + 0.012f}, 0.0015f, 1);
            // weld bead where the tube meets the plate
            m.b.roundedBox({sx * lx - lw - 0.0015f, plY - 0.003f, sz * lz - lw - 0.0015f}, {sx * lx + lw + 0.0015f, plY, sz * lz + lw + 0.0015f}, 0.0014f, 2);
        }
        // side rails 40 x 20 between the legs, back rail along the wall
        for (int s = 0; s < 2; ++s) {
            float sx = s ? 1.0f : -1.0f;
            m.b.roundedBox({sx * lx - 0.010f, yU - 0.040f, -lz + lw}, {sx * lx + 0.010f, plY, lz - lw}, 0.0022f, 2);
            // weld beads at both rail ends
            for (int e = 0; e < 2; ++e) {
                float ez = e ? lz - lw : -lz + lw;
                m.b.roundedBox({sx * lx - 0.0115f, yU - 0.0415f, ez - 0.0018f}, {sx * lx + 0.0115f, plY, ez + 0.0018f}, 0.0012f, 2);
            }
        }
        m.b.roundedBox({-lx + lw, yU - 0.040f, -lz - 0.010f}, {lx - lw, plY, -lz + 0.010f}, 0.0022f, 2);
        // front rail (lower, 30 x 15) so the frame reads as a welded box, kept clear of the drawer
        for (int s = 0; s < 2; ++s) {
            float sx = s ? 1.0f : -1.0f;
            m.b.roundedBox({s ? cx + 0.01f : -lx + lw, yU - 0.035f, lz - 0.0075f}, {s ? lx - lw : -cx - 0.01f, plY, lz + 0.0075f}, 0.002f, 2);
            (void)sx;
        }
        for (int e = 0; e < 2; ++e) {
            float ex = e ? lx - lw : -lx + lw;
            m.b.roundedBox({ex - 0.0018f, yU - 0.0415f, -lz - 0.0115f}, {ex + 0.0018f, plY, -lz + 0.0115f}, 0.0012f, 2);
        }
        // welded end caps under the legs (slightly proud, ground smooth)
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            m.b.roundedBox({sx * lx - lw - 0.0004f, gy + glideOut[i], sz * lz - lw - 0.0004f}, {sx * lx + lw + 0.0004f, gy + glideOut[i] + 0.003f, sz * lz + lw + 0.0004f}, 0.0012f, 1);
        }
        m.emit(steel);
        // levelling glides: round foot with a short zinc-plated thread
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            m.b.lathe({sx * lx, 0, sz * lz}, {{0.0f, 0.0f}, {0.0115f, 0.0f}, {0.0125f, 0.0012f}, {0.0125f, 0.0045f}, {0.0110f, 0.0068f}, {0.0060f, 0.0072f}, {0.0f, 0.0072f}}, 28);
        }
        m.emit(glide);
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            m.b.lathe({sx * lx, 0.0070f, sz * lz}, {{0.0040f, 0.0f}, {0.0040f, gy + glideOut[i] - 0.0068f}}, 12, false, false);
            // lock nut
            m.b.lathe({sx * lx, gy + glideOut[i] - 0.0035f, sz * lz}, {{0.0f, 0.0f}, {0.0068f, 0.0f}, {0.0068f, 0.0030f}, {0.0f, 0.0030f}}, 6);
        }
        // plate screws (4 per plate, seen from below)
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            for (int k = 0; k < 2; ++k) {
                float ox = (k ? 1.0f : -1.0f) * (lw + 0.006f);
                m.b.lathe({sx * lx + ox, plY - 0.0010f, sz * lz - ox * sx * sz}, {{0.0f, 0.0f}, {0.0035f, 0.0003f}, {0.0036f, 0.0010f}, {0.0f, 0.0010f}}, 10, true, false);
            }
        }
        // screws holding the drawer cheeks and the bottom panel (seen from below)
        for (int s = 0; s < 2; ++s)
            for (int k = 0; k < 3; ++k) {
                float x = (s ? 1.0f : -1.0f) * 0.18f, z = cz0 + 0.06f + 0.18f * float(k);
                m.b.lathe({x, cy0 - 0.0012f, z}, {{0.0f, 0.0f}, {0.0040f, 0.0003f}, {0.0042f, 0.0012f}, {0.0f, 0.0012f}}, 12, true, false);
            }
        m.emit(zinc);
    }

    // ---- cable management and use: wire tray, power strip, cables, headphone hook ----
    {
        const float lx = W / 2 - 0.055f, lz = Dp / 2 - 0.055f;
        const float tx0 = 0.33f, tx1 = 0.55f, tz0 = -0.262f, tz1 = -0.140f, ty0 = 0.618f, ty1 = 0.668f;
        // wire tray: 4 mm steel wire, bottom rods along x, U-loops across every 44 mm
        for (int k = 0; k < 5; ++k) {
            float z = tz0 + (tz1 - tz0) * float(k) / 4.0f;
            m.b.tube({{tx0, ty0, z}, {tx1, ty0, z}}, 0.0020f, 6, true);
        }
        for (int k = 0; k < 6; ++k) {
            float x = tx0 + 0.004f + (tx1 - tx0 - 0.008f) * float(k) / 5.0f;
            std::vector<vec3> u;
            u.push_back({x, ty1, tz0});
            arcPts(u, {x, ty0 + 0.008f, tz0 + 0.008f}, {0, 0, -1}, {0, -1, 0}, 0.008f, 0.0f, 0.5f * kPi, 4);
            arcPts(u, {x, ty0 + 0.008f, tz1 - 0.008f}, {0, -1, 0}, {0, 0, 1}, 0.008f, 0.0f, 0.5f * kPi, 4);
            u.push_back({x, ty1, tz1});
            m.b.tube(u, 0.0020f, 6, true);
        }
        // top rim wires along both long edges
        m.b.tube({{tx0, ty1, tz0}, {tx1, ty1, tz0}}, 0.0024f, 6, true);
        m.b.tube({{tx0, ty1, tz1}, {tx1, ty1, tz1}}, 0.0024f, 6, true);
        // two hanging flat brackets screwed under the top
        for (int e = 0; e < 2; ++e) {
            float x = e ? tx1 - 0.03f : tx0 + 0.03f;
            m.b.roundedBox({x - 0.010f, ty1 - 0.004f, tz0 - 0.004f}, {x + 0.010f, yU, tz0 - 0.001f}, 0.0008f, 1);
            m.b.roundedBox({x - 0.010f, yU - 0.003f, tz0 - 0.004f}, {x + 0.010f, yU - 0.0003f, tz0 + 0.030f}, 0.0008f, 1);
        }
        // headphone hook under the left front corner: plate + bent 6 mm bar
        {
            const float hx = -0.50f, hz = 0.16f;
            m.b.roundedBox({hx - 0.020f, yU - 0.004f, hz - 0.025f}, {hx + 0.020f, yU - 0.0002f, hz + 0.025f}, 0.0012f, 1);
            std::vector<vec3> h;
            h.push_back({hx, yU - 0.004f, hz});
            h.push_back({hx, yU - 0.030f, hz});
            arcPts(h, {hx - 0.012f, yU - 0.030f, hz}, {1, 0, 0}, {0, -1, 0}, 0.012f, 0.0f, kPi, 8);
            h.push_back({hx - 0.024f, yU - 0.022f, hz});
            m.b.tube(h, 0.003f, 10, true);
        }
        // weld-on cable clip on the back right leg (small bent strap)
        m.b.roundedBox({lx - 0.017f, 0.40f, -lz - 0.017f}, {lx + 0.017f, 0.412f, -lz - 0.0150f}, 0.0006f, 1);
        m.emit(steel);
        // screws: tray brackets and hook plate
        for (int e = 0; e < 2; ++e) {
            float x = e ? tx1 - 0.03f : tx0 + 0.03f;
            m.b.lathe({x, yU - 0.0033f, tz0 + 0.020f}, {{0.0f, 0.0f}, {0.0033f, 0.0003f}, {0.0034f, 0.0010f}, {0.0f, 0.0010f}}, 10, true, false);
        }
        for (int e = 0; e < 2; ++e)
            m.b.lathe({-0.50f, yU - 0.0050f, 0.16f + (e ? 0.016f : -0.016f)}, {{0.0f, 0.0f}, {0.0030f, 0.0003f}, {0.0031f, 0.0010f}, {0.0f, 0.0010f}}, 10, true, false);
        m.emit(zinc);

        // power strip lying in the tray, slightly askew, 3 outlets
        Material ps;
        ps.name = "desk/strip-plastic";
        ps.albedo = srgb(214, 212, 205);
        ps.roughness = 0.38f;
        uint32_t stripM = m.material(ps);
        const float sy0 = ty0 + 0.0022f;
        MeshBuilder strip;
        strip.roundedBox({-0.095f, 0.0f, -0.024f}, {0.095f, 0.038f, 0.024f}, 0.008f, 3);
        // switch rocker
        strip.roundedBox({-0.088f, 0.037f, -0.010f}, {-0.070f, 0.042f, 0.010f}, 0.002f, 2);
        const mat4 stripX = translate({0.5f * (tx0 + tx1), sy0, -0.205f}) * rotateY(4.0f * kDegToRad);
        strip.transform(stripX);
        m.b.append(strip);
        m.emit(stripM);
        // socket faces (dark recessed discs) and two plug bodies
        Material bk;
        bk.name = "desk/black-pvc";
        bk.albedo = srgb(22, 22, 23);
        bk.roughness = 0.55f;
        uint32_t blackM = m.material(bk);
        MeshBuilder sk;
        for (int k = 0; k < 3; ++k) {
            float x = -0.045f + 0.050f * float(k);
            if (k == 0) {   // a plug sits in the first socket
                sk.roundedBox({x - 0.018f, 0.038f, -0.017f}, {x + 0.018f, 0.064f, 0.017f}, 0.007f, 3);
            } else {
                sk.lathe({x, 0.0375f, 0.0f}, {{0.0f, -0.003f}, {0.0170f, -0.003f}, {0.0170f, 0.0005f}, {0.0f, 0.0005f}}, 20);
            }
        }
        sk.transform(stripX);
        m.b.append(sk);
        // cables: strip -> out of the tray -> down the back right leg -> floor, towards the wall
        vec3 sEnd = (stripX * vec4(0.095f, 0.019f, 0.0f, 1.0f)).xyz();
        vec3 plugTop = (stripX * vec4(-0.045f, 0.064f, 0.0f, 1.0f)).xyz();
        {
            std::vector<vec3> c = {sEnd, sEnd + vec3(0.03f, 0.0f, -0.01f), {tx1 + 0.02f, ty1 + 0.002f, tz0 + 0.02f}, {lx - 0.02f, 0.63f, -lz - 0.02f},
                                   {lx - 0.003f, 0.55f, -lz - 0.019f}, {lx - 0.002f, 0.406f, -lz - 0.019f}, {lx - 0.002f, 0.20f, -lz - 0.019f},
                                   {lx - 0.01f, 0.03f, -lz - 0.03f}, {lx - 0.05f, 0.0035f, -lz - 0.04f}, {lx - 0.12f, 0.0035f, -0.318f}, {lx - 0.25f, 0.0035f, -0.322f}};
            m.b.tube(catmull(c, 6), 0.0035f, 8, true);
        }
        {   // charger cable from the plug, up over the back edge, a small connector on the top
            std::vector<vec3> c = {plugTop, plugTop + vec3(0.0f, 0.012f, 0.0f), plugTop + vec3(-0.02f, 0.035f, -0.04f), {0.40f, 0.690f, -0.335f},
                                   {0.41f, 0.735f, -0.336f}, {0.415f, 0.7535f, -0.322f}, {0.42f, 0.7525f, -0.29f}, {0.432f, 0.7524f, -0.268f}};
            auto pts = catmull(c, 6);
            m.b.tube(pts, 0.0019f, 8, true);
            vec3 tip = pts.back(), dir = normalize(pts.back() - pts[pts.size() - 3]);
            vec3 side = normalize(cross(vec3(0, 1, 0), dir));
            MeshBuilder con;
            con.roundedBox({-0.0055f, -0.0035f, 0.0f}, {0.0055f, 0.0035f, 0.022f}, 0.0025f, 2);
            con.transform(basis3(side, vec3(0, 1, 0), dir, tip + vec3(0, 0.001f, 0)));
            m.b.append(con);
        }
        // velcro tie around the leg and cable
        m.b.roundedBox({lx - 0.0175f, 0.30f, -lz - 0.0245f}, {lx + 0.0175f, 0.318f, -lz + 0.0175f}, 0.003f, 2);
        m.emit(blackM);
        // paper label under the top (seen from below): batch label without text
        Material lb;
        lb.name = "desk/label";
        lb.albedo = srgb(222, 216, 200);
        lb.roughness = 0.7f;
        uint32_t labelM = m.material(lb);
        m.b.roundedBox({-0.12f, yU - 0.0004f, -0.08f}, {-0.05f, yU - 0.0001f, -0.045f}, 0.0001f, 1);
        m.emit(labelM);
    }
}
