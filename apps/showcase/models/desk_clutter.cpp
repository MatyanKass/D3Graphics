// Everything standing and lying on the kids' desk (photo 02): piles of school notebooks,
// textbooks and loose papers, a black wire-mesh pen holder with pens, a green banker lamp,
// a tablet on a small box, a clear jar of coins with a yellow lid, a white lidded box, a
// cartoon-style ceramic figurine with a board (own design), a small speaker, tins, a
// cardboard tube, a pencil pouch, a cat and a frog figure, a teal lattice paper bag.
//
// Frame: origin = centre of the desk, y = 0 is the writing-surface reference plane of
// kids_desk (the tilted tops pass through y = 0 at z = +0.10 and fall 7 degrees towards
// the child, +Z). The back shelf top is at y = +0.145. Items are stacked with a height
// field so piles rest on what is under them.
#include "model.h"

#include <algorithm>
#include <functional>
#include <map>

namespace {
using namespace showcase;

constexpr float kTiltDeg = 7.0f;
constexpr float kTan = 0.12278f;     // tan(7 deg)
constexpr float kPivotZ = 0.10f;
constexpr float kShelfY = 0.145f;    // shelf top above the writing reference
constexpr float kShelfZ = -0.145f;   // front edge of the shelf

// ---- textures --------------------------------------------------------------------------
uint32_t hash2(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float h01(int x, int y, uint32_t s) { return float(hash2(x, y, s) & 0xFFFFFFu) / 16777216.0f; }
float tn(float u, float v, int px, int py, uint32_t s) {
    float x = u * px, y = v * py;
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    auto at = [&](int i, int j) { return h01(((i % px) + px) % px, ((j % py) + py) % py, s); };
    float a = at(xi, yi), b = at(xi + 1, yi), c = at(xi, yi + 1), d = at(xi + 1, yi + 1);
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}
// Pseudo-text: characters as 3 x 5 bit patterns, words separated by gaps. a runs along the line,
// fr = 0..1 inside the line band. Returns ink coverage 0 or 1 (mip-mapped to grey at a distance).
float glyphInk(float a, float fr, int row, float cw, uint32_t seed, float density) {
    float ca = a / cw;
    int ci = int(std::floor(ca));
    float cf = ca - ci;
    float wordPhase = h01(ci / 5, row, seed + 3);                 // word of ~5 chars
    if (h01(ci, row, seed) < 0.16f || (ci % 5 == 4 && wordPhase < 0.6f)) return 0.0f;   // space
    int gx = std::min(2, int(cf * 3.0f)), gy = std::min(4, int(fr * 5.0f));
    float bias = (gy == 2 || gy == 4) ? 0.12f : 0.0f;
    return h01(ci * 3 + gx, row * 5 + gy, seed + 7) > (1.0f - density - bias) ? 1.0f : 0.0f;
}
vec3 mix3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }
float frac(float x) { return x - std::floor(x); }

// Atlas, 4 regions of 512 x 512 (mesh UVs address them directly):
//   (0,0) ruled school page with handwriting   (1,0) notebook cover with a label (tinted by material)
//   (0,1) printed text page                    (1,1) hardcover textbook (own abstract design, baked colours)
vec4 atlas(float u, float v) {
    int ru = u >= 0.5f, rv = v >= 0.5f;
    float a = (u - 0.5f * ru) * 2.0f, b = (v - 0.5f * rv) * 2.0f;
    int reg = ru + 2 * rv;
    float grain = tn(u, v, 256, 256, 61);
    vec3 paper = srgb(238, 235, 226) * (0.95f + 0.09f * grain);
    vec3 c = paper;
    float rough = 0.82f;
    if (reg == 0) {
        float rb = b * 34.0f, fr = frac(rb);
        int row = int(std::floor(rb));
        if (b > 0.045f && fr < 0.07f) c = mix3(c, srgb(150, 178, 222), 0.75f);
        if (a > 0.118f && a < 0.124f) c = mix3(c, srgb(222, 120, 120), 0.7f);
        bool written = row >= 2 && row <= 32 && h01(row, 1, 63) < 0.8f;
        float a0 = 0.15f + 0.03f * h01(row, 2, 63), a1 = a0 + 0.25f + 0.6f * h01(row, 3, 63);
        float fb = (fr - 0.10f) / 0.62f;
        if (written && a > a0 && a < a1 && fb > 0.0f && fb < 1.0f && glyphInk(a - a0, fb, row, 0.0125f, 64, 0.5f) > 0.5f) {
            float pressure = 0.55f + 0.3f * tn(u, v, 40, 60, 65);
            c = mix3(c, srgb(52, 62, 150), pressure);
        }
        // faint fold lines and a coffee-free grubby corner
        c = c * (1.0f - 0.06f * std::max(0.0f, tn(u, v, 5, 5, 66) - 0.62f));
    } else if (reg == 1) {
        c = srgb(246, 246, 242) * (0.95f + 0.08f * grain);
        rough = 0.42f;
        if (a < 0.045f) c = c * 0.86f;                                    // spine strip
        if (b > 0.86f && b < 0.895f && a > 0.25f && a < 0.75f) c = c * 0.5f;   // title bar
        bool inLabel = a > 0.15f && a < 0.85f && b > 0.50f && b < 0.78f;
        bool border = inLabel && (a < 0.158f || a > 0.842f || b < 0.508f || b > 0.772f);
        if (border) c = c * 0.38f;
        else if (inLabel) {
            c = vec3(0.96f);
            for (int r = 0; r < 4; ++r) {
                float by = 0.545f + 0.055f * r;
                if (std::fabs(b - by) < 0.007f && a < 0.78f - 0.1f * h01(r, 5, 67) && tn(u, v, 300, 900, 68) > 0.45f)
                    c = vec3(0.25f);
            }
        }
        c = c * (1.0f - 0.07f * std::max(0.0f, tn(u, v, 7, 7, 69) - 0.6f));    // scuffs
    } else if (reg == 2) {
        c = srgb(240, 238, 230) * (0.96f + 0.06f * grain);
        float rb = b * 78.0f, fr = frac(rb);
        int row = int(std::floor(rb));
        float lineEnd = (row % 9 == 8) ? 0.45f + 0.3f * h01(row, 8, 71) : 0.9f;
        float fb = (fr - 0.16f) / 0.58f;
        if (a > 0.1f && a < lineEnd && b > 0.09f && b < 0.95f && fb > 0.0f && fb < 1.0f &&
            !(a > 0.55f && a < 0.9f && b > 0.3f && b < 0.5f) && glyphInk(a - 0.1f, fb, row, 0.0105f, 72, 0.52f) > 0.5f)
            c = srgb(40, 40, 42) * (0.9f + 0.2f * tn(u, v, 200, 200, 73));
        if (b > 0.035f && b < 0.06f && a > 0.1f && a < 0.62f) c = vec3(0.09f);
        if (a > 0.55f && a < 0.9f && b > 0.3f && b < 0.5f)
            c = mix3(srgb(120, 150, 175), srgb(215, 190, 150), (b - 0.3f) / 0.2f) * (0.7f + 0.5f * tn(u, v, 40, 40, 73));
    } else {
        rough = 0.4f;
        vec3 slate = srgb(56, 68, 84);
        float n = 0.6f * tn(u, v, 4, 4, 70) + 0.35f * tn(u, v, 9, 9, 71);
        float iso = frac(n * 7.0f);
        c = slate * (0.9f + 0.2f * grain);
        if (iso < 0.05f) c = mix3(c, srgb(104, 126, 148), 0.8f);
        if (b < 0.07f) c = srgb(214, 132, 58);
        if (b > 0.70f && b < 0.88f && a > 0.1f && a < 0.9f) {
            c = srgb(232, 232, 226);
            for (int r = 0; r < 3; ++r) {
                float y0 = 0.725f + 0.055f * r;
                if (b > y0 && b < y0 + 0.028f && a < 0.85f - 0.3f * h01(r, 4, 74) && a > 0.14f) c = slate;
            }
        }
        float rr = std::sqrt((a - 0.5f) * (a - 0.5f) + (b - 0.38f) * (b - 0.38f));
        if (rr > 0.14f && rr < 0.19f) c = srgb(232, 232, 226);
        if (rr < 0.05f) c = srgb(214, 132, 58);
    }
    return vec4(c.x, c.y, c.z, rough);
}
float atlasHeight(float u, float v) {
    int ru = u >= 0.5f;
    float g = tn(u, v, 300, 300, 75);
    return (ru == 1) ? 0.5f + 0.18f * (g - 0.5f) : 0.5f + 0.03f * (g - 0.5f);
}

// Teal lattice paper bag (own pattern): diamond lattice with small dots.
vec4 bagTex(float u, float v) {
    float d1 = frac((u + v) * 6.0f), d2 = frac((u - v) * 6.0f);
    float e1 = std::min(d1, 1.0f - d1), e2 = std::min(d2, 1.0f - d2);
    float line = (e1 < 0.035f || e2 < 0.035f) ? 1.0f : 0.0f;
    float dot = (e1 < 0.11f && e2 < 0.11f) ? 1.0f : 0.0f;
    vec3 teal = srgb(34, 112, 118) * (0.94f + 0.1f * tn(u, v, 32, 32, 76));
    vec3 c = mix3(teal, srgb(190, 214, 210), line * 0.85f);
    c = mix3(c, srgb(214, 190, 120), dot * 0.7f);
    return vec4(c.x, c.y, c.z, 0.38f + 0.1f * line);
}

// ---- helpers --------------------------------------------------------------------------------
// Height field: top of whatever lies at (x, z), relative to the local surface (tilted desk
// top or shelf), 1 cm cells.
struct Field {
    static constexpr float X0 = -0.64f, Z0 = -0.36f, S = 0.01f;
    static constexpr int NX = 128, NZ = 72;
    std::vector<float> h;
    Field() : h(size_t(NX) * NZ, 0.0f) {}
    float place(float cx, float cz, float yaw, float w, float d, float th) {
        float c = std::cos(yaw), s = std::sin(yaw);
        float ext = 0.5f * (std::fabs(w * c) + std::fabs(d * s) + std::fabs(w * s) + std::fabs(d * c)) + S;
        int i0 = std::max(0, int((cx - ext - X0) / S)), i1 = std::min(NX - 1, int((cx + ext - X0) / S));
        int j0 = std::max(0, int((cz - ext - Z0) / S)), j1 = std::min(NZ - 1, int((cz + ext - Z0) / S));
        std::vector<int> cells;
        float base = 0.0f;
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i) {
                float dx = X0 + (i + 0.5f) * S - cx, dz = Z0 + (j + 0.5f) * S - cz;
                float lx = c * dx - s * dz, lz = s * dx + c * dz;
                if (std::fabs(lx) <= 0.5f * w && std::fabs(lz) <= 0.5f * d) {
                    cells.push_back(j * NX + i);
                    base = std::max(base, h[j * NX + i]);
                }
            }
        for (int k : cells) h[k] = base + th;
        return base;
    }
};

mat4 frameAt(float cx, float cz, float yaw, float base) {
    if (cz < kShelfZ) return translate({cx, kShelfY + base, cz}) * rotateY(yaw);
    float py = -(cz - kPivotZ) * kTan;
    return translate({cx, py + base, cz}) * rotX(kTiltDeg) * rotateY(yaw);
}

std::map<std::string, MeshBuilder> G;   // geometry per material name
MeshBuilder& g(const std::string& n) { return G[n]; }

void put(const std::string& name, MeshBuilder& local, const mat4& M) {
    local.transform(M);
    G[name].append(local);
}

// Atlas UVs for a part built centred at the origin (x width, z length).
void atlasUV(MeshBuilder& b, size_t from, int reg, float w, float d, bool fu, bool fv) {
    float u0 = (reg & 1) ? 0.5f : 0.0f, v0 = (reg & 2) ? 0.5f : 0.0f;
    for (size_t i = from; i < b.vertices.size(); ++i) {
        auto& vx = b.vertices[i];
        float a = clampf(vx.px / w + 0.5f, 0.0f, 1.0f), c = clampf(vx.pz / d + 0.5f, 0.0f, 1.0f);
        if (fu) a = 1 - a;
        if (fv) c = 1 - c;
        vx.u = u0 + 0.004f + a * 0.492f;
        vx.v = v0 + 0.004f + c * 0.492f;
    }
}

const int kCovers = 11;
const char* kCoverName[kCovers] = {"pink", "lime", "olive", "mint", "teal", "orange", "white", "sky", "lilac", "red", "slate"};

mat4 addBook(Field& F, float cx, float cz, float yawDeg, float w, float d, float t, int col, bool textbook, d3::Rng& rng) {
    float yaw = yawDeg * kDegToRad;
    float base = F.place(cx, cz, yaw, w, d, t);
    float ct = textbook ? 0.0028f : 0.0013f;
    float r = textbook ? 0.0018f : 0.0f;   // thin notebooks: plain boxes (bevels would be sub-millimetre)
    bool fu = rng.uniform() < 0.3f, fv = rng.uniform() < 0.3f;
    MeshBuilder cov;
    cov.roundedBox({-w / 2, 0, -d / 2}, {w / 2, ct, d / 2}, r, 1);
    cov.roundedBox({-w / 2, t - ct, -d / 2}, {w / 2, t, d / 2}, r, 1);
    cov.roundedBox({-w / 2, 0, -d / 2}, {-w / 2 + ct * 1.3f, t, d / 2}, r, 1);
    atlasUV(cov, 0, textbook ? 3 : 1, w, d, fu, fv);
    mat4 M = frameAt(cx, cz, yaw, base);
    put(textbook ? "textbook" : std::string("cov_") + kCoverName[col], cov, M);
    MeshBuilder pg;
    pg.box({-w / 2 + ct, ct, -d / 2 + 0.0016f}, {w / 2 - 0.0014f, t - ct, d / 2 - 0.0016f});
    put("pages", pg, M);
    return M;
}

void addSheet(Field& F, float cx, float cz, float yawDeg, float w, float d, int reg, d3::Rng& rng) {
    float yaw = yawDeg * kDegToRad;
    float base = F.place(cx, cz, yaw, w, d, 0.0012f);
    float cu = rng.range(0.0f, 0.012f), cv = rng.range(0.0f, 0.012f);
    float cornerU = rng.uniform() < 0.5f ? 0.0f : 1.0f, cornerV = rng.uniform() < 0.5f ? 0.0f : 1.0f;
    float curlA = rng.range(0.0f, 0.006f), curlB = rng.range(0.0f, 0.003f), ox = rng.range(0.0f, 50.0f);
    MeshBuilder s;
    s.sheet(8, 10, [&](float u, float v) {
        float x = (v - 0.5f) * w, z = (u - 0.5f) * d;
        float du = std::fabs(u - cornerU), dv = std::fabs(v - cornerV);
        float lift = std::pow(std::max(0.0f, 1.0f - (du + dv) * 1.6f), 2.0f) * (cu + cv);
        // whole-sheet curl (paper stored rolled/bent) and a soft wave from layered noise
        float curl = curlA * (2 * v - 1) * (2 * v - 1) + curlB * (2 * u - 1) * (2 * u - 1);
        float wave = 0.0025f * (fbm2(u * 3 + ox, v * 3, 91, 3) - 0.5f);
        return vec3(x, 0.0006f + lift + curl + std::max(-0.0004f, wave), z);
    });
    atlasUV(s, 0, reg, w, d, rng.uniform() < 0.5f, rng.uniform() < 0.5f);
    put("paper", s, frameAt(cx, cz, yaw, base));
}

// axis-aligned wire mesh panel in the plane spanned by axes iu, iv (0 x, 1 y, 2 z)
void wirePanel(MeshBuilder& b, int iu, int iv, vec3 org, float w, float h, float pitch, float rw) {
    auto ext = [&](float u0, float u1, float v0, float v1) {
        vec3 mn = org, mx = org;
        int k = 3 - iu - iv;
        mn[iu] = org[iu] + u0; mx[iu] = org[iu] + u1;
        mn[iv] = org[iv] + v0; mx[iv] = org[iv] + v1;
        mn[k] = org[k] - rw * 0.5f; mx[k] = org[k] + rw * 0.5f;
        b.box(mn, mx);
    };
    int nu = std::max(1, int(std::round(w / pitch))), nv = std::max(1, int(std::round(h / pitch)));
    for (int i = 0; i <= nu; ++i) {
        float u = w * i / nu;
        ext(u - rw / 2, u + rw / 2, 0, h);
    }
    for (int j = 0; j <= nv; ++j) {
        float v = h * j / nv;
        ext(0, w, v - rw / 2, v + rw / 2);
    }
}

void cyl(MeshBuilder& dst, vec3 base, float r, float h, const mat4& M, int seg = 12) {
    MeshBuilder t;
    t.cylinder(base, r, h, seg);
    t.transform(M);
    dst.append(t);
}

// Ballpoint pen along +Y (0..len): tapered barrel, grip, conical tip with a steel point,
// a cap with a pocket clip at the top end. Parts go to body / cap / steel builders.
void pen(MeshBuilder& body, MeshBuilder& capB, MeshBuilder& steel, float len, float r, const mat4& M, bool capped) {
    MeshBuilder a, c, s;
    float tipL = 0.018f, capL = capped ? len * 0.36f : 0.012f;
    a.lathe({0, 0, 0}, {{0.0f, 0.0f}, {r * 0.28f, 0.0005f}, {r * 0.55f, tipL * 0.45f}, {r * 0.92f, tipL}, {r * 0.98f, tipL + 0.028f},
                        {r * 0.88f, tipL + 0.031f}, {r, tipL + 0.034f}, {r, len - capL + 0.004f}, {r * 0.9f, len - capL + 0.006f}, {0.0f, len - capL + 0.006f}}, 12, false, true);
    s.sphere({0, 0.0002f, 0}, r * 0.17f, 6, 4);
    float c0 = len - capL;
    c.lathe({0, 0, 0}, {{r * 1.12f, c0}, {r * 1.16f, c0 + 0.002f}, {r * 1.14f, len - 0.006f}, {r * 1.0f, len - 0.002f}, {r * 0.6f, len}, {0.0f, len + 0.0004f}}, 12, true, true);
    // clip: thin strip along the cap, standing off by 1.5 mm, rounded end
    float cr = r * 1.15f;
    s.tube({{0, len - 0.004f, cr}, {0, len - 0.006f, cr + 0.0016f}, {0, c0 + 0.010f, cr + 0.0017f}, {0, c0 + 0.006f, cr + 0.0009f}}, 0.0009f, 5);
    s.roundedBox({-0.0017f, len - capL * 0.55f, cr + 0.0008f}, {0.0017f, len - 0.005f, cr + 0.0024f}, 0.0007f, 1);
    a.transform(M); c.transform(M); s.transform(M);
    body.append(a); capB.append(c); steel.append(s);
}

void ellipsoid(MeshBuilder& dst, vec3 c, vec3 r, int seg = 14, int rings = 9, const mat4& pre = mat4::identity()) {
    MeshBuilder t;
    t.sphere(vec3(0), 1.0f, seg, rings);
    t.transform(pre * translate(c) * scale(r));
    dst.append(t);
}
}  // namespace

D3_MODEL(desk_clutter, "Notebooks, textbooks, papers, lamp, tablet, figurines and odds and ends on the kids' desk",
         1.16f, 0.46f, 0.66f) {
    using namespace showcase;
    G.clear();
    d3::Rng& rng = m.rng;
    Field F;

    // ---- materials ------------------------------------------------------------------------
    int atl = m.texture("desk_clutter/atlas", atlas, atlasHeight, 0.06f);
    int bagT = m.texture("desk_clutter/bag", bagTex, nullptr, 1.0f);
    auto mk = [&](const std::string& name, vec3 alb, float rough, float metal = 0.0f, int tex = -1, float uvs = 1.0f) {
        Material mt;
        mt.name = "desk_clutter/" + name;
        mt.albedo = alb;
        mt.roughness = rough;
        mt.metallic = metal;
        if (tex >= 0) {
            mt.albedoTexture = tex;
            mt.normalTexture = tex;
            mt.uvScaleU = mt.uvScaleV = uvs;
        }
        return m.material(mt);
    };
    const vec3 coverCol[kCovers] = {srgb(236, 150, 170), srgb(176, 210, 120), srgb(208, 202, 112), srgb(188, 228, 206),
                                    srgb(78, 160, 172),  srgb(232, 126, 78),  srgb(238, 238, 232), srgb(152, 190, 224),
                                    srgb(188, 160, 208), srgb(204, 72, 72),   srgb(112, 128, 152)};

    // ================= SHELF (back, y = kShelfY) =================================================
    // left end: loose sheets, two notebooks (under the pen holder)
    for (int i = 0; i < 6; ++i)
        addSheet(F, rng.range(-0.52f, -0.30f), rng.range(-0.29f, -0.20f), rng.range(-30, 30), 0.21f, 0.297f, i % 2 ? 2 : 0, rng);
    addBook(F, -0.38f, -0.245f, 8.0f, 0.17f, 0.22f, 0.010f, 10, false, rng);
    addBook(F, -0.50f, -0.265f, -12.0f, 0.165f, 0.205f, 0.006f, 1, false, rng);
    addSheet(F, -0.40f, -0.24f, -5.0f, 0.21f, 0.297f, 2, rng);

    // white lidded box (own design) at the far left
    {
        float base = F.place(-0.50f, -0.225f, 0.0f, 0.15f, 0.10f, 0.075f);
        MeshBuilder body, lid;
        body.roundedBox({-0.075f, 0, -0.05f}, {0.075f, 0.055f, 0.05f}, 0.002f, 2);
        lid.roundedBox({-0.0775f, 0.050f, -0.0525f}, {0.0775f, 0.072f, 0.0525f}, 0.002f, 2);
        lid.transform(translate({0.014f, 0.003f, 0.004f}) * rotateY(4.0f * kDegToRad));
        mat4 M = frameAt(-0.50f, -0.225f, 0.0f, base);
        put("cardboard", body, M);
        put("cardboard", lid, M);
    }
    // teal lattice paper bag leaning on the wall behind the box
    {
        MeshBuilder bag;
        const float bw = 0.21f, bd = 0.085f, bh = 0.30f;
        auto panel = [&](vec3 o, vec3 u, vec3 v, float bulge) {
            bag.sheet(6, 8, [&](float s, float t) {
                vec3 n = normalize(cross(u, v));
                return o + u * s + v * t + n * (bulge * std::sin(kPi * s) * std::sin(kPi * t));
            });
        };
        panel({-bw / 2, 0, bd / 2}, {bw, 0, 0}, {0, bh, 0}, 0.006f);                // front
        panel({bw / 2, 0, -bd / 2}, {-bw, 0, 0}, {0, bh, 0}, 0.004f);               // back
        panel({-bw / 2, 0, -bd / 2}, {0, 0, bd}, {0, bh, 0}, 0.0f);                  // left
        panel({bw / 2, 0, bd / 2}, {0, 0, -bd}, {0, bh, 0}, 0.0f);                   // right
        panel({-bw / 2, 0.0f, -bd / 2}, {bw, 0, 0}, {0, 0, bd}, 0.0f);               // bottom
        // atlas-free: metric UVs from sheet() are fine for the repeating lattice
        mat4 M = translate({-0.545f, kShelfY, -0.292f}) * rotateY(0.05f) * translate({0, 0, 0}) * rotX(-9.0f);
        put("bag", bag, M);
        MeshBuilder rope;
        for (float sx : {-0.05f, 0.05f}) {
            std::vector<vec3> pth;
            for (int i = 0; i <= 10; ++i) {
                float t = i / 10.0f;
                pth.push_back({sx + 0.0f, bh - 0.01f + 0.07f * std::sin(kPi * t), bd / 2 - 0.0f - 0.085f * t + 0.0f});
            }
            rope.tube(pth, 0.0016f, 5);
        }
        put("pages", rope, M);
    }

    // black wire-mesh pen holder with pens (sits on the papers)
    {
        float cx = -0.325f, cz = -0.255f;
        float base = F.place(cx, cz, 0.0f, 0.115f, 0.085f, 0.11f);
        MeshBuilder wm;
        const float wr = 0.0011f, pitch = 0.009f, hA = 0.100f, hB = 0.060f;
        const float x0 = -0.0575f, xm = 0.0f, x1 = 0.0575f, z0 = -0.0425f, z1 = 0.0425f;
        // tall compartment A (x0..xm)
        wirePanel(wm, 0, 1, {x0, 0, z1}, xm - x0, hA, pitch, wr);
        wirePanel(wm, 0, 1, {x0, 0, z0}, xm - x0, hA, pitch, wr);
        wirePanel(wm, 2, 1, {x0, 0, z0}, z1 - z0, hA, pitch, wr);
        wirePanel(wm, 2, 1, {xm, 0, z0}, z1 - z0, hA, pitch, wr);
        wirePanel(wm, 0, 2, {x0, 0.0f, z0}, xm - x0, z1 - z0, pitch, wr);
        // low compartment B
        wirePanel(wm, 0, 1, {xm, 0, z1}, x1 - xm, hB, pitch, wr);
        wirePanel(wm, 0, 1, {xm, 0, z0}, x1 - xm, hB, pitch, wr);
        wirePanel(wm, 2, 1, {x1, 0, z0}, z1 - z0, hB, pitch, wr);
        wirePanel(wm, 0, 2, {xm, 0.0f, z0}, x1 - xm, z1 - z0, pitch, wr);
        mat4 M = frameAt(cx, cz, 0.0f, base);
        put("wire", wm, M);
        // pens and pencils standing in compartment A, small ones in B
        struct Pen { float x, z, tx, tz, h; const char* mat; };
        Pen pens[] = {{-0.040f, -0.012f, 0.10f, 0.05f, 0.150f, "penblue"}, {-0.020f, 0.020f, -0.08f, -0.10f, 0.160f, "penorange"},
                      {-0.012f, -0.028f, 0.05f, 0.16f, 0.140f, "black"}, {-0.046f, 0.024f, 0.14f, -0.06f, 0.152f, "penorange"},
                      {-0.030f, 0.002f, -0.12f, 0.02f, 0.165f, "penblue"},  {0.020f, 0.010f, 0.12f, -0.05f, 0.095f, "black"}};
        for (auto& p : pens) {
            mat4 T = M * translate({p.x, 0.006f, p.z}) * rotZ(p.tx * 60.0f) * rotX(p.tz * 60.0f);
            // standing upside down (point down, cap on top) like in the photo
            pen(g(p.mat), g(p.mat), g("steel"), p.h, 0.0045f, T * translate({0, p.h, 0}) * rotX(180.0f), true);
        }
        // blue scissor handle sticking out
        MeshBuilder sc;
        sc.tube({{-0.030f, 0.095f, -0.030f}, {-0.034f, 0.150f, -0.036f}}, 0.0025f, 6);
        put("penblue", sc, M);
    }

    // banker lamp: brass base/stem, green glass shade (long half cylinder), at the right end
    {
        float cx = 0.43f, cz = -0.205f;
        float base = F.place(cx, cz, 0.0f, 0.10f, 0.10f, 0.012f);
        mat4 M = frameAt(cx, cz, 0.0f, base);
        MeshBuilder brass;
        brass.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.066f, 0.0f}, {0.067f, 0.004f}, {0.060f, 0.010f}, {0.046f, 0.022f}, {0.030f, 0.034f},
                                 {0.016f, 0.044f}, {0.010f, 0.050f}, {0.0075f, 0.06f}, {0.0075f, 0.14f}, {0.0115f, 0.145f},
                                 {0.0115f, 0.152f}, {0.0075f, 0.157f}, {0.0075f, 0.285f}, {0.012f, 0.292f}, {0.013f, 0.31f}, {0.0f, 0.312f}}, 20);
        put("brass", brass, M);
        // green cased-glass shade: elliptical arc (deeper than tall), 4 mm glass with a
        // white opal inner layer, rolled lip along both long edges, flat end caps
        MeshBuilder sh, shIn;
        const float Ls = 0.245f, Ra = 0.080f, Rb = 0.052f, T = 0.004f;
        auto prof = [&](float s, float off) {
            float th = (-14.0f + 208.0f * s) * kDegToRad;
            float c = std::cos(th), sn = std::sin(th);
            float nx = Rb * c, ny = Ra * sn, nl = std::sqrt(nx * nx + ny * ny);
            vec2 n(nx / nl, ny / nl);          // outward normal of the ellipse
            return vec2(Ra * c + n.x * off, Rb * sn + n.y * off);
        };
        sh.sheet(32, 14, [&](float s, float t) {
            vec2 p = prof(s, 0.0f);
            return vec3((t - 0.5f) * Ls, p.y, p.x);
        });
        shIn.sheet(32, 14, [&](float s, float t) {
            vec2 p = prof(1.0f - s, -T);
            return vec3((t - 0.5f) * (Ls - 2 * T), p.y, p.x);
        });
        for (float sx : {-1.0f, 1.0f}) {
            sh.sheet(20, 2, [&](float s, float t) {
                vec2 po = prof(sx > 0 ? s : 1.0f - s, 0.0f);
                return vec3(sx * Ls * 0.5f, t * po.y, t * po.x);
            });
        }
        MeshBuilder rims;
        for (float s0 : {0.0f, 1.0f}) {
            vec2 p = prof(s0, -T * 0.5f);
            rims.tube({{-Ls * 0.5f - 0.001f, p.y, p.x}, {Ls * 0.5f + 0.001f, p.y, p.x}}, 0.0028f, 8);
        }
        // holder: brass socket and arm under the shade apex
        rims.tube({{0.0f, Rb - T - 0.002f, 0.0f}, {0.0f, -0.004f, -0.004f}}, 0.0042f, 10);
        rims.lathe({0, -0.020f, 0}, {{0.0f, 0.0f}, {0.012f, 0.0f}, {0.013f, 0.004f}, {0.011f, 0.022f}, {0.006f, 0.026f}, {0.0f, 0.026f}}, 14);
        mat4 Ms = M * translate({0, 0.300f, 0.010f}) * rotX(12.0f);
        rims.transform(Ms);
        put("brass", rims, mat4::identity());
        // pull chain: small balls hanging from the front-right under the shade
        MeshBuilder chain;
        for (int i = 0; i < 16; ++i) chain.sphere({0.030f, -0.004f - 0.0032f * i, 0.030f}, 0.0012f, 5, 3);
        chain.lathe({0.030f, -0.066f, 0.030f}, {{0.0f, 0.0f}, {0.0035f, 0.004f}, {0.0042f, 0.012f}, {0.0018f, 0.016f}, {0.0f, 0.0165f}}, 8);
        put("brass", chain, Ms);
        // pull-chain finial: shade + knob caps at the ends are part of the rims
        put("shade", sh, Ms);
        put("shade_in", shIn, Ms);
        // remove the old long bar under the shade: support is now the single holder arm
        // mains cord: leaves the base towards the back, squeezes between the tin and the tube,
        // drops behind the shelf (4 mm from the wall) and ends in a small plug on the floor
        MeshBuilder cord, plug;
        const float Y = kShelfY, X = cx + 0.006f;
        cord.tube({{X, Y + 0.022f, cz - 0.046f}, {X + 0.001f, Y + 0.0045f, cz - 0.074f}, {X + 0.002f, Y + 0.0022f, cz - 0.10f},
                   {X + 0.002f, Y + 0.0022f, -0.338f}, {X + 0.002f, Y + 0.0010f, -0.350f}, {X + 0.002f, Y - 0.018f, -0.3545f},
                   {X + 0.002f, Y - 0.30f, -0.3548f}, {X + 0.002f, -0.50f, -0.3552f}, {X + 0.003f, -0.745f, -0.3555f},
                   {X + 0.004f, -0.7565f, -0.3490f}}, 0.0018f, 6);
        plug.roundedBox({X - 0.009f, -0.7595f, -0.3490f}, {X + 0.017f, -0.7405f, -0.3200f}, 0.003f, 2);
        put("black", cord, mat4::identity());
        put("black", plug, mat4::identity());
    }

    // tablet on a small white box
    {
        float cx = 0.045f, cz = -0.245f;
        float base = F.place(cx, cz, 0.12f, 0.24f, 0.17f, 0.042f);
        mat4 M = frameAt(cx, cz, 0.12f, base);
        MeshBuilder box, tab, scr;
        box.roundedBox({-0.09f, 0, -0.06f}, {0.09f, 0.032f, 0.06f}, 0.002f, 2);
        put("cardboard", box, M);
        tab.roundedBox({-0.122f, 0, -0.085f}, {0.122f, 0.0075f, 0.085f}, 0.005f, 3);
        scr.roundedBox({-0.112f, 0.0070f, -0.075f}, {0.112f, 0.0082f, 0.075f}, 0.002f, 2);
        mat4 T = M * translate({0, 0.032f, 0.018f}) * rotX(-6.0f);
        put("tabcase", tab, T);
        put("tabscreen", scr, T);
    }

    // figurine (own design): chubby spacesuit kid with a spiky crest and a board
    {
        float cx = -0.165f, cz = -0.245f;
        float base = F.place(cx, cz, 0.0f, 0.13f, 0.12f, 0.27f);
        mat4 M = frameAt(cx, cz, -0.25f, base);
        MeshBuilder t;
        // boots
        for (float sx : {-1.0f, 1.0f}) {
            ellipsoid(g("fig_red"), {sx * 0.030f, 0.0165f, 0.012f}, {0.026f, 0.0165f, 0.038f}, 14, 8, M);
        }
        // legs
        for (float sx : {-1.0f, 1.0f}) cyl(g("fig_yellow"), {sx * 0.029f, 0.020f, 0.0f}, 0.021f, 0.06f, M, 14);
        // body
        MeshBuilder body;
        body.lathe({0, 0, 0}, {{0.0f, 0.07f}, {0.052f, 0.07f}, {0.064f, 0.095f}, {0.067f, 0.125f}, {0.058f, 0.152f}, {0.040f, 0.168f}, {0.0f, 0.170f}}, 20);
        put("fig_yellow", body, M);
        MeshBuilder belt;
        belt.lathe({0, 0, 0}, {{0.0f, 0.100f}, {0.0655f, 0.100f}, {0.0668f, 0.1075f}, {0.0655f, 0.115f}, {0.0f, 0.115f}}, 20, false, false);
        put("fig_dark", belt, M);
        // collar
        MeshBuilder collar;
        collar.lathe({0, 0, 0}, {{0.030f, 0.162f}, {0.040f, 0.168f}, {0.040f, 0.176f}, {0.030f, 0.178f}}, 16, false, false);
        put("fig_dark", collar, M);
        // chest discs
        for (float sx : {-1.0f, 1.0f}) {
            MeshBuilder d;
            d.cylinder({0, 0, 0}, 0.011f, 0.003f, 12);
            put("fig_dark", d, M * translate({sx * 0.022f, 0.14f, 0.0565f}) * rotX(75.0f));
        }
        // arms (tube) + red gloves
        for (float sx : {-1.0f, 1.0f}) {
            MeshBuilder a;
            a.tube({{sx * 0.060f, 0.150f, 0.0f}, {sx * 0.084f, 0.130f, 0.012f}, {sx * 0.088f, 0.108f, 0.032f}}, 0.0145f, 10);
            put("fig_yellow", a, M);
            ellipsoid(g("fig_red"), {sx * 0.088f, 0.100f, 0.040f}, {0.017f, 0.017f, 0.017f}, 10, 7, M);
        }
        // head
        ellipsoid(g("fig_skin"), {0, 0.222f, 0.002f}, {0.054f, 0.052f, 0.052f}, 24, 14, M);
        for (float sx : {-1.0f, 1.0f}) {
            ellipsoid(g("ceramic"), {sx * 0.020f, 0.226f, 0.043f}, {0.0105f, 0.0125f, 0.007f}, 10, 7, M);
            ellipsoid(g("fig_dark"), {sx * 0.020f, 0.225f, 0.0485f}, {0.0058f, 0.0072f, 0.004f}, 8, 6, M);
            ellipsoid(g("fig_pink"), {sx * 0.034f, 0.205f, 0.036f}, {0.011f, 0.008f, 0.006f}, 8, 6, M);
            // goggle lenses on the forehead
            ellipsoid(g("fig_lens"), {sx * 0.022f, 0.252f, 0.036f}, {0.0165f, 0.0165f, 0.009f}, 14, 8, M);
            MeshBuilder rim;
            rim.lathe({0, 0, 0}, {{0.0185f, 0.0f}, {0.0195f, 0.004f}, {0.0185f, 0.009f}}, 16, false, false);
            put("fig_dark", rim, M * translate({sx * 0.022f, 0.252f, 0.033f}) * rotX(78.0f));
        }
        ellipsoid(g("fig_skin"), {0, 0.209f, 0.052f}, {0.008f, 0.007f, 0.007f}, 8, 6, M);
        MeshBuilder mouth;
        mouth.tube({{-0.012f, 0.194f, 0.0485f}, {-0.005f, 0.190f, 0.052f}, {0.005f, 0.190f, 0.052f}, {0.012f, 0.194f, 0.0485f}}, 0.0012f, 5);
        put("fig_dark", mouth, M);
        // crest of fins, front to back; colours red -> orange -> yellow
        const char* finMat[] = {"fig_red", "fig_orange", "fig_yellow", "fig_orange", "fig_red", "fig_orange", "fig_yellow"};
        for (int i = 0; i < 7; ++i) {
            float k = (i - 3) / 3.0f;
            MeshBuilder fin;
            float hgt = 0.048f - 0.012f * std::fabs(k);
            fin.roundedBox({-0.0075f, 0.0f, -0.016f}, {0.0075f, hgt, 0.016f}, 0.003f, 2);
            float ang = k * 38.0f;
            mat4 T = M * translate({0, 0.262f, -0.004f + k * 0.012f}) * rotX(-ang);
            put(finMat[i], fin, T);
        }
        for (float sx : {-1.0f, 1.0f}) {
            ellipsoid(g("fig_red"), {sx * 0.048f, 0.228f, -0.012f}, {0.012f, 0.024f, 0.026f}, 10, 7, M);
            ellipsoid(g("fig_orange"), {sx * 0.030f, 0.255f, -0.020f}, {0.016f, 0.022f, 0.022f}, 10, 7, M);
        }
        ellipsoid(g("fig_orange"), {0, 0.232f, -0.040f}, {0.040f, 0.040f, 0.020f}, 12, 8, M);
        // board leaning in front-left: grey rim, three colour panels, round badge
        {
            MeshBuilder rimB, p1, p2, p3, badge, badge2;
            rimB.roundedBox({-0.031f, 0, -0.0065f}, {0.031f, 0.205f, 0.0065f}, 0.005f, 2);
            p1.roundedBox({-0.0245f, 0.125f, 0.0055f}, {0.0245f, 0.192f, 0.0078f}, 0.0015f, 2);
            p2.roundedBox({-0.0245f, 0.072f, 0.0055f}, {0.0245f, 0.122f, 0.0078f}, 0.0015f, 2);
            p3.roundedBox({-0.0245f, 0.015f, 0.0055f}, {0.0245f, 0.069f, 0.0078f}, 0.0015f, 2);
            badge.cylinder({0, 0, 0}, 0.011f, 0.003f, 14);
            badge2.cylinder({0, 0, 0}, 0.0075f, 0.0036f, 14);
            mat4 B = M * translate({-0.062f, 0.0f, 0.068f}) * rotZ(-4.0f) * rotX(-8.0f);
            put("fig_rim", rimB, B);
            put("fig_orange", p1, B);
            put("frog", p2, B);
            put("fig_red", p3, B);
            put("ceramic", badge, B * translate({0, 0.162f, 0.0078f}) * rotX(90.0f));
            put("fig_lens", badge2, B * translate({0, 0.162f, 0.0078f}) * rotX(90.0f));
        }
    }
    // green frog / turtle toy
    {
        float cx = -0.07f, cz = -0.19f;
        float base = F.place(cx, cz, 0.0f, 0.06f, 0.06f, 0.05f);
        mat4 M = frameAt(cx, cz, 0.5f, base);
        ellipsoid(g("frog"), {0, 0.026f, 0}, {0.029f, 0.026f, 0.026f}, 14, 9, M);
        ellipsoid(g("frog"), {0, 0.049f, 0.004f}, {0.022f, 0.016f, 0.02f}, 12, 8, M);
        for (float sx : {-1.0f, 1.0f}) {
            ellipsoid(g("ceramic"), {sx * 0.011f, 0.058f, 0.016f}, {0.007f, 0.007f, 0.007f}, 8, 6, M);
            ellipsoid(g("fig_dark"), {sx * 0.011f, 0.058f, 0.0215f}, {0.0035f, 0.0035f, 0.0025f}, 6, 5, M);
            ellipsoid(g("frog"), {sx * 0.024f, 0.007f, 0.014f}, {0.011f, 0.007f, 0.014f}, 8, 6, M);
        }
    }
    // white cat figure (piggy-bank style) and a black pencil pouch with a red zipper
    {
        float cx = 0.222f, cz = -0.215f;
        float base = F.place(cx, cz, 0.0f, 0.07f, 0.07f, 0.1f);
        mat4 M = frameAt(cx, cz, -0.4f, base);
        ellipsoid(g("ceramic"), {0, 0.033f, 0}, {0.034f, 0.033f, 0.030f}, 16, 10, M);
        ellipsoid(g("ceramic"), {0, 0.072f, 0.004f}, {0.027f, 0.024f, 0.024f}, 16, 10, M);
        for (float sx : {-1.0f, 1.0f}) {
            MeshBuilder ear;
            ear.lathe({0, 0, 0}, {{0.011f, 0.0f}, {0.008f, 0.010f}, {0.0f, 0.018f}}, 8, true, false);
            put("ceramic", ear, M * translate({sx * 0.016f, 0.088f, 0.0f}) * rotZ(-sx * 12.0f));
            ellipsoid(g("fig_dark"), {sx * 0.0105f, 0.074f, 0.0225f}, {0.0034f, 0.0042f, 0.003f}, 6, 5, M);
        }
        ellipsoid(g("fig_pink"), {0, 0.066f, 0.0255f}, {0.004f, 0.003f, 0.003f}, 6, 5, M);
    }
    {
        float cx = 0.232f, cz = -0.295f;
        float base = F.place(cx, cz, 0.1f, 0.15f, 0.045f, 0.045f);
        mat4 M = frameAt(cx, cz, 0.1f, base);
        MeshBuilder p, z;
        p.roundedBox({-0.075f, 0, -0.022f}, {0.075f, 0.044f, 0.022f}, 0.014f, 3);
        z.tube({{-0.066f, 0.0435f, 0.0f}, {-0.02f, 0.0443f, 0.002f}, {0.03f, 0.0443f, -0.002f}, {0.068f, 0.0435f, 0.0f}}, 0.0016f, 5);
        put("fabric", p, M);
        put("fig_red", z, M);
    }

    // tins, tube and speaker behind the lamp
    {
        float base = F.place(0.358f, -0.31f, 0.12f, 0.10f, 0.06f, 0.14f);
        MeshBuilder tin, band;
        tin.roundedBox({-0.05f, 0, -0.03f}, {0.05f, 0.14f, 0.03f}, 0.004f, 2);
        band.roundedBox({-0.0508f, 0.118f, -0.0308f}, {0.0508f, 0.134f, 0.0308f}, 0.002f, 1);
        mat4 M = frameAt(0.358f, -0.31f, 0.12f, base);
        put("tin", tin, M);
        put("brass", band, M);
    }
    {
        float base = F.place(0.505f, -0.30f, 0.0f, 0.085f, 0.085f, 0.23f);
        MeshBuilder tb, b1, b2;
        tb.cylinder({0, 0, 0}, 0.0415f, 0.23f, 28);
        b1.cylinder({0, 0.0f, 0}, 0.0425f, 0.055f, 28);
        b2.cylinder({0, 0.18f, 0}, 0.0425f, 0.05f, 28);
        mat4 M = frameAt(0.505f, -0.30f, 0.0f, base);
        put("pages", tb, M);
        put("black", b1, M);
        put("black", b2, M);
    }
    {
        float base = F.place(0.555f, -0.2f, 0.0f, 0.07f, 0.07f, 0.065f);
        MeshBuilder sp, face, ring;
        sp.roundedBox({-0.034f, 0, -0.032f}, {0.034f, 0.065f, 0.032f}, 0.004f, 2);
        face.cylinder({0, 0, 0}, 0.021f, 0.002f, 20);
        ring.lathe({0, 0, 0}, {{0.0235f, 0.0f}, {0.0235f, 0.002f}, {0.0195f, 0.002f}, {0.0195f, 0.0f}}, 20, false, false);
        mat4 M = frameAt(0.555f, -0.2f, 0.0f, base);
        put("cardboard", sp, M);
        put("black", face, M * translate({0, 0.033f, 0.032f}) * rotX(90.0f));
        put("brass", ring, M * translate({0, 0.033f, 0.0338f}) * rotX(90.0f));
    }

    // ================= RIGHT TOP: jar of coins and black lattice stand ===================================
    {
        float cx = 0.515f, cz = -0.03f;
        float base = F.place(cx, cz, 0.0f, 0.085f, 0.085f, 0.145f);
        mat4 M = frameAt(cx, cz, 0.0f, base);
        MeshBuilder glass;
        glass.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.034f, 0.0f}, {0.0385f, 0.004f}, {0.040f, 0.018f}, {0.0385f, 0.026f}, {0.0405f, 0.034f},
                                 {0.0385f, 0.044f}, {0.0405f, 0.052f}, {0.0385f, 0.062f}, {0.0405f, 0.070f}, {0.0385f, 0.080f},
                                 {0.0405f, 0.090f}, {0.039f, 0.104f}, {0.036f, 0.114f}, {0.0335f, 0.120f}, {0.0335f, 0.126f}}, 24, true, false);
        put("jarglass", glass, M);
        MeshBuilder lid;
        lid.lathe({0, 0, 0}, {{0.0f, 0.1255f}, {0.0385f, 0.1255f}, {0.0392f, 0.130f}, {0.0386f, 0.134f}, {0.0392f, 0.138f}, {0.0386f, 0.142f},
                                {0.037f, 0.1455f}, {0.0f, 0.1455f}}, 24, false, true);
        put("lid", lid, M);
    }
    {
        float cx = 0.395f, cz = -0.065f;
        float base = F.place(cx, cz, 0.3f, 0.09f, 0.07f, 0.08f);
        mat4 M = frameAt(cx, cz, 0.3f, base);
        MeshBuilder lat;
        lat.roundedBox({-0.045f, 0.0f, -0.035f}, {0.045f, 0.004f, 0.035f}, 0.001f, 1);
        for (float sx : {-1.0f, 1.0f})
            for (float sz : {-1.0f, 1.0f}) lat.roundedBox({sx * 0.040f - 0.0025f, 0.004f, sz * 0.030f - 0.0025f}, {sx * 0.040f + 0.0025f, 0.078f, sz * 0.030f + 0.0025f}, 0.0008f, 1);
        for (float yy : {0.03f, 0.076f}) {
            lat.roundedBox({-0.042f, yy - 0.0025f, -0.032f}, {0.042f, yy + 0.0025f, -0.027f}, 0.0008f, 1);
            lat.roundedBox({-0.042f, yy - 0.0025f, 0.027f}, {0.042f, yy + 0.0025f, 0.032f}, 0.0008f, 1);
            lat.roundedBox({-0.042f, yy - 0.0025f, -0.032f}, {-0.037f, yy + 0.0025f, 0.032f}, 0.0008f, 1);
            lat.roundedBox({0.037f, yy - 0.0025f, -0.032f}, {0.042f, yy + 0.0025f, 0.032f}, 0.0008f, 1);
        }
        for (float sz : {-0.030f, 0.030f}) {
            lat.tube({{-0.040f, 0.006f, sz}, {0.040f, 0.030f, sz}}, 0.0016f, 5);
            lat.tube({{0.040f, 0.006f, sz}, {-0.040f, 0.030f, sz}}, 0.0016f, 5);
            lat.tube({{-0.040f, 0.030f, sz}, {0.040f, 0.076f, sz}}, 0.0016f, 5);
            lat.tube({{0.040f, 0.030f, sz}, {-0.040f, 0.076f, sz}}, 0.0016f, 5);
        }
        put("black", lat, M);
    }

    // small nasal-spray style bottle next to the figurine
    {
        float cx = -0.238f, cz = -0.300f;
        float base = F.place(cx, cz, 0.0f, 0.028f, 0.028f, 0.075f);
        mat4 M = frameAt(cx, cz, 0.6f, base);
        MeshBuilder b, nz;
        b.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0125f, 0.0f}, {0.0135f, 0.004f}, {0.0135f, 0.050f}, {0.0105f, 0.058f}, {0.0065f, 0.062f}, {0.0065f, 0.066f}}, 16);
        nz.lathe({0, 0, 0}, {{0.0f, 0.062f}, {0.0075f, 0.062f}, {0.0075f, 0.072f}, {0.0045f, 0.076f}, {0.0045f, 0.084f}, {0.0f, 0.085f}}, 12);
        put("ceramic", b, M);
        put("black", nz, M);
    }
    // ================= LEFT TILTED TOP: the big pile of papers =========================================
    for (int i = 0; i < 18; ++i)
        addSheet(F, rng.range(-0.52f, -0.20f), rng.range(0.00f, 0.24f), rng.range(-38, 38), i % 4 == 0 ? 0.148f : 0.21f,
                 i % 4 == 0 ? 0.21f : 0.297f, (i % 3 == 0) ? 0 : 2, rng);
    {
        mat4 M = addBook(F, -0.34f, 0.11f, 24.0f, 0.15f, 0.21f, 0.012f, 6, false, rng);   // spiral block (white)
        MeshBuilder sp;
        for (int i = 0; i < 12; ++i) {
            std::vector<vec3> pth;
            for (int k = 0; k <= 8; ++k) {
                float a = 6.28318f * k / 8.0f;
                pth.push_back({-0.075f + 0.0072f * std::cos(a), 0.006f + 0.0072f * std::sin(a), -0.093f + i * 0.0169f});
            }
            sp.tube(pth, 0.0006f, 4, false);
        }
        put("wire", sp, M);
    }
    for (int i = 0; i < 6; ++i)
        addSheet(F, rng.range(-0.46f, -0.24f), rng.range(0.03f, 0.22f), rng.range(-30, 30), 0.21f, 0.297f, i % 2 ? 0 : 2, rng);
    addBook(F, -0.37f, 0.10f, 8.0f, 0.165f, 0.205f, 0.0045f, 0, false, rng);     // pink notebook
    addSheet(F, -0.30f, 0.13f, 18.0f, 0.21f, 0.297f, 2, rng);
    addSheet(F, -0.42f, 0.17f, -12.0f, 0.21f, 0.297f, 0, rng);
    addBook(F, -0.41f, 0.14f, -4.0f, 0.165f, 0.205f, 0.0045f, 0, false, rng);    // pink notebook 2
    addBook(F, -0.46f, 0.085f, 3.0f, 0.168f, 0.208f, 0.0045f, 2, false, rng);    // olive notebook with label
    addBook(F, -0.27f, 0.03f, 6.0f, 0.165f, 0.205f, 0.0045f, 0, false, rng);
    addSheet(F, -0.20f, 0.16f, 30.0f, 0.21f, 0.297f, 2, rng);

    // ================= CENTRE STACK (textbooks) =========================================================
    addBook(F, -0.025f, 0.13f, 20.0f, 0.20f, 0.26f, 0.010f, 1, false, rng);
    addBook(F, -0.03f, 0.14f, -14.0f, 0.17f, 0.22f, 0.008f, 7, false, rng);
    addSheet(F, -0.01f, 0.12f, 8.0f, 0.21f, 0.297f, 2, rng);
    addBook(F, -0.045f, 0.145f, -10.0f, 0.205f, 0.265f, 0.018f, 10, true, rng);   // dark textbook (own cover)
    addBook(F, -0.015f, 0.135f, -7.0f, 0.215f, 0.275f, 0.012f, 4, false, rng);    // teal book
    addBook(F, -0.02f, 0.13f, 3.0f, 0.17f, 0.215f, 0.009f, 6, false, rng);        // white notebook
    addSheet(F, 0.0f, 0.14f, -4.0f, 0.148f, 0.21f, 0, rng);

    // ================= RIGHT STACK ============================================================================
    addBook(F, 0.265f, 0.14f, -8.0f, 0.23f, 0.31f, 0.002f, 0, false, rng);       // pink folder
    {
        int cols[] = {1, 0, 7, 5, 3, 8, 0, 1, 6, 2, 3};
        for (int i = 0; i < 11; ++i) {
            float t = rng.range(0.006f, 0.016f);
            addBook(F, 0.265f + rng.range(-0.012f, 0.012f), 0.14f + rng.range(-0.012f, 0.012f), rng.range(-9.0f, 9.0f),
                    0.165f + rng.range(0.0f, 0.03f), 0.205f + rng.range(0.0f, 0.04f), t, cols[i], false, rng);
            if (i == 4 || i == 8) addSheet(F, 0.265f, 0.14f, rng.range(-8.0f, 8.0f), 0.21f, 0.297f, 2, rng);
        }
    }

    // big green wire paper clip standing next to the books
    {
        float cx = 0.185f, cz = 0.06f;
        float base = F.place(cx, cz, 0.2f, 0.03f, 0.01f, 0.0f);
        MeshBuilder w;
        w.tube({{0, 0.0f, 0}, {0, 0.115f, 0}, {0.006f, 0.14f, 0}, {0.018f, 0.14f, 0}, {0.024f, 0.115f, 0}, {0.024f, 0.012f, 0}}, 0.0016f, 6);
        put("frog", w, frameAt(cx, cz, 0.2f, base));
    }

    // loose pens and a pencil lying on the piles
    {
        struct LP { float x, z, yaw, len; const char* mat; };
        LP lp[] = {{-0.30f, 0.20f, 50.0f, 0.145f, "penblue"}, {0.20f, 0.23f, -20.0f, 0.15f, "black"},
                   {-0.02f, 0.14f, 75.0f, 0.17f, "penorange"}, {-0.47f, 0.02f, 12.0f, 0.14f, "black"}};
        for (auto& q : lp) {
            float base = F.place(q.x, q.z, q.yaw * kDegToRad, q.len, 0.011f, 0.0095f);
            mat4 M = frameAt(q.x, q.z, q.yaw * kDegToRad, base);
            mat4 T = M * translate({-q.len * 0.5f, 0.0046f, 0}) * rotZ(-90.0f);
            pen(g(q.mat), g(q.mat == std::string("black") ? "penblue" : "black"), g("steel"), q.len, 0.0045f, T, true);
        }
    }

    // ---- materials & emit --------------------------------------------------------------------------------
    struct Def { const char* key; uint32_t mat; bool two; bool shadow; DrawKind kind; };
    std::vector<Def> defs;
    auto reg = [&](const char* key, uint32_t mat, bool two = false, bool shadow = true, DrawKind k = DrawKind::Opaque) {
        defs.push_back({key, mat, two, shadow, k});
    };
    reg("paper", mk("paper", vec3(1.0f), 0.8f, 0.0f, atl), true);
    reg("pages", mk("pages", srgb(226, 222, 210), 0.9f));
    reg("textbook", mk("textbook", vec3(1.0f), 0.4f, 0.0f, atl));
    static std::string covKeys[kCovers];
    for (int i = 0; i < kCovers; ++i) {
        covKeys[i] = std::string("cov_") + kCoverName[i];
        reg(covKeys[i].c_str(), mk(covKeys[i], coverCol[i], 0.5f, 0.0f, atl));
    }
    reg("wire", mk("wire", srgb(26, 26, 28), 0.42f));
    reg("penblue", mk("penblue", srgb(40, 90, 200), 0.3f));
    reg("penorange", mk("penorange", srgb(238, 120, 30), 0.3f));
    reg("steel", mk("steel", vec3(0.62f, 0.62f, 0.64f), 0.28f, 1.0f));
    reg("brass", mk("brass", vec3(0.93f, 0.64f, 0.26f), 0.24f, 1.0f));
    reg("shade", mk("shade", vec3(0.006f, 0.15f, 0.045f), 0.07f), true);
    {
        Material op; op.name = "desk_clutter/shade_in"; op.albedo = srgb(236, 238, 226); op.roughness = 0.25f; op.transmission = 0.35f;
        reg("shade_in", m.material(op), true);
    }
    reg("tabcase", mk("tabcase", srgb(206, 226, 228), 0.35f));
    reg("tabscreen", mk("tabscreen", vec3(0.012f, 0.013f, 0.015f), 0.06f));
    reg("cardboard", mk("cardboard", srgb(232, 231, 224), 0.7f));
    reg("fig_red", mk("fig_red", srgb(214, 52, 38), 0.18f));
    reg("fig_orange", mk("fig_orange", srgb(238, 118, 28), 0.18f));
    reg("fig_yellow", mk("fig_yellow", srgb(244, 196, 30), 0.2f));
    reg("fig_skin", mk("fig_skin", srgb(238, 170, 150), 0.16f));
    reg("fig_pink", mk("fig_pink", srgb(236, 120, 130), 0.2f));
    reg("fig_dark", mk("fig_dark", srgb(28, 26, 28), 0.25f));
    reg("fig_lens", mk("fig_lens", srgb(240, 160, 30), 0.1f));
    reg("fig_rim", mk("fig_rim", srgb(130, 134, 136), 0.3f));
    reg("frog", mk("frog", srgb(132, 166, 62), 0.25f));
    reg("ceramic", mk("ceramic", srgb(240, 240, 236), 0.14f));
    reg("fabric", mk("fabric", srgb(30, 30, 33), 0.92f));
    reg("tin", mk("tin", srgb(130, 34, 30), 0.3f));
    reg("black", mk("black", srgb(24, 24, 26), 0.45f));
    reg("lid", mk("lid", srgb(240, 168, 18), 0.38f));
    reg("bag", mk("bag", vec3(1.0f), 0.4f, 0.0f, bagT, 1.0f / 0.2f), true);
    // The renderer shows thin glass panes as milky, so the jar is amber-tinted glossy glass with an opaque body.
    reg("jarglass", mk("jarglass", srgb(196, 140, 52), 0.10f));

    for (auto& d : defs) {
        auto it = G.find(d.key);
        if (it == G.end() || it->second.vertices.empty()) continue;
        m.b = it->second;
        m.emit(d.mat, d.two, d.shadow, d.kind);
    }
}
