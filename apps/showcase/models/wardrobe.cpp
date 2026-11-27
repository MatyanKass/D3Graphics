// Two-door wardrobe, 1.00 w x 2.15 h x 0.58 d. Original design:
//   * carcass in lacquered light oak veneer: 19 mm sides that run down to the floor,
//     19 mm bottom panel, a 25 mm solid top with a small overhang, a kick plate set back
//     40 mm, a 6 mm hardboard back in a rebate;
//   * two inset painted (warm white matte lacquer) shaker doors flush with the carcass
//     front: stiles and rails with a mid rail, recessed flat panels, 2.5 mm reveals all
//     round and a 3 mm meeting gap, so the door edges read as dark lines;
//   * bevelled (mitred) moulding round the panels;
//   * four concealed cup hinges per door whose arms and mounting plates show in the
//     reveals, two oak bar pulls on turned black steel posts on the meeting stiles;
//   * wear: hand burnish and a faint grime halo on the paint around the pulls, polished
//     grip zones on the oak bars, a few shoe scuffs low on the doors, dust on the top.
// Front +Z, origin at the centre of the footprint on the floor.
#include "model.h"

#include <algorithm>
#include <functional>

namespace {
using namespace showcase;
using d3::gfx::Vertex;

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
// Periodic in the texture tile: (u, v) in [0, 1), cx x cy cells per tile.
inline float pn(float u, float v, int cx, int cy, uint32_t s) { return vn(u * float(cx), v * float(cy), cx, cy, s); }
float pfbm(float u, float v, int cx, int cy, uint32_t s, int oct) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        sum += amp * pn(u, v, cx, cy, s + uint32_t(i) * 131u);
        norm += amp;
        cx *= 2; cy *= 2;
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
// Dimensions (metres, model space)
constexpr float kW = 1.00f, kH = 2.15f, kD = 0.58f;
constexpr float kTopT = 0.025f;                 // solid top
constexpr float kSideT = 0.019f;                // carcass panels
constexpr float kFrontZ = kD * 0.5f - 0.012f;   // carcass front edges and door faces (top overhangs 12 mm)
constexpr float kBackZ = -kD * 0.5f + 0.004f;
constexpr float kSideX = kW * 0.5f - 0.010f;    // outer face of the sides (top overhangs 10 mm)
constexpr float kInX = kSideX - kSideT;         // inner face of the sides
constexpr float kBotY0 = 0.080f, kBotY1 = kBotY0 + kSideT;   // bottom panel
constexpr float kTopY = kH - kTopT;             // underside of the top
constexpr float kDoorT = 0.019f;
constexpr float kReveal = 0.0025f, kMeet = 0.0015f;   // half of the 3 mm meeting gap
constexpr float kStile = 0.070f, kTopRail = 0.100f, kBotRail = 0.100f, kMidRail = 0.075f;
constexpr float kMidRailY = 0.80f;              // centre of the mid rail above the floor
constexpr float kPullY = 1.06f, kPullLen = 0.30f, kPullPitch = 0.256f;
constexpr float kPullX = kMeet + kStile * 0.5f;

// ---------------------------------------------------------------------------
// Oak veneer atlas: one 1024 tile = 3.6 m along the grain (u) x 0.6 m across (v).
// Regions (metres): both sides u in [0, 2.14] (different v offsets / mirrored), the top
// u in [2.15, 3.15] (dust painted there), the two pull bars u in [3.18, 3.56] (grip
// polish), small parts reuse the side region at other offsets.
constexpr float kOakU = 3.6f, kOakV = 0.6f;
constexpr float kTopU0 = 2.15f, kPullU0 = 3.20f;
constexpr float kLeaf[] = {0.0f, 0.148f, 0.296f, 0.452f, 0.60f};   // veneer leaf joints across v

struct OakSample { float early, pore, leaf, joint; };
OakSample oakSample(float u, float v) {
    float y = v * kOakV;
    int s = 0;
    while (s < 3 && y >= kLeaf[s + 1]) ++s;
    float y0 = kLeaf[s], y1 = kLeaf[s + 1], w = y1 - y0;
    uint32_t sd = 2000u + uint32_t(s) * 97u;
    float sv = (float(s) + 0.5f) / 4.0f;   // a fixed row per leaf for 1D noise along the grain
    float h1 = h01(s, 1, sd), h2 = h01(s, 2, sd);
    // log axis relative to the leaf: lateral wander and distance from the cutting plane
    // (where it comes close the rings open into cathedral arches)
    float yc = y0 + w * (0.3f + 0.4f * h1) + 0.045f * (pn(u, sv, 6, 4, sd + 5) - 0.5f);
    float dist = 0.010f + 0.022f * h2 + 0.060f * (pn(u, sv, 5, 4, sd + 6) - 0.5f) + 0.020f * (pn(u, sv, 17, 4, sd + 7) - 0.5f);
    dist = std::sqrt(dist * dist + 0.004f * 0.004f);
    float dy = y - yc + 0.0025f * (pn(u, v, 72, 60, sd + 12) - 0.5f);
    float r = std::sqrt(dy * dy + dist * dist);
    float phase = r * 265.0f + 7.0f * vn(r * 8.0f, float(s) * 3.0f, 0, 0, sd + 8) + 2.5f * vn(r * 31.0f, float(s) * 3.0f + 1.5f, 0, 0, sd + 11) +
                  0.35f * pn(u, v, 40, 30, sd + 9);
    int ring = int(std::floor(phase));
    float f = phase - float(ring);
    float hr = h01(ring, s, sd + 10);
    float ew = 0.20f + 0.14f * hr;
    float early = sstep(0.0f, 0.07f, f) * (1.0f - sstep(ew, ew + 0.16f, f));
    early = std::fmax(early * (0.70f + 0.30f * hr), 0.20f * sstep(0.6f, 1.0f, f));
    // pores: short streaks along the grain, mostly in the earlywood (>= 2.5 texels)
    float p = pn(u, v, 360, 380, 2921);
    float pore = sstep(0.70f, 0.88f, p) * (0.15f + 0.85f * early);
    float joint = std::fmin(y - y0, y1 - y);
    return {early, pore, float(s), joint};
}

vec4 oakAlbedo(float u, float v) {
    OakSample o = oakSample(u, v);
    float x = u * kOakU, y = v * kOakV;
    float tone = 0.6f * pfbm(u, v, 9, 3, 2923, 3) + 0.4f * pn(u, v, 30, 40, 2924);
    float leafTone = h01(int(o.leaf), 9, 2925) - 0.5f;
    vec3 light = srgb(214, 180, 136), dark = srgb(170, 128, 84), poreC = srgb(122, 88, 56);
    float k = clampf(0.60f * o.early + 0.30f * (tone - 0.5f) + 0.12f, 0.0f, 1.0f);
    vec3 c = mix3(light, dark, k) * (1.0f + 0.08f * leafTone);
    c = mix3(c, poreC, o.pore * 0.45f);
    // medullary ray flecks: short lighter satin dashes across quarter-sawn zones
    float ray = sstep(0.80f, 0.90f, pn(u, v, 1400, 90, 2926)) * sstep(0.45f, 0.70f, pn(u, v, 20, 12, 2927));
    c = mix3(c, srgb(222, 192, 150), 0.35f * ray);
    // large-scale colour drift of the log (sapwood-ish paler streaks, mineral greyer ones)
    float drift = pfbm(u, v, 4, 2, 2928, 2) - 0.5f;
    c = c * vec3(1.0f + 0.10f * drift, 1.0f + 0.08f * drift, 1.0f + 0.03f * drift);
    c = c * (1.0f - 0.08f * sstep(0.0015f, 0.0f, o.joint));   // veneer joint, barely visible
    float rough = 0.38f + 0.07f * o.early + 0.12f * o.pore + 0.04f * (tone - 0.5f) - 0.05f * ray;
    // fine lacquer sheen variation (rubbing marks along the grain)
    rough += 0.05f * (pn(u, v, 30, 400, 2929) - 0.5f);
    // edge wear: lower 10 cm of the sides (u along y from the floor) scuffed by shoes/mop
    if (x < 2.14f) {
        float yy = x;   // sides: u = height (left), mirrored for the right
        float low = sstep(0.12f, 0.0f, std::fmin(yy, 2.14f - yy));
        float sc = sstep(0.55f, 0.75f, pn(u, v, 900, 40, 2930));
        c = mix3(c, srgb(150, 130, 108), 0.25f * low * sc);
        rough = lerpf(rough, 0.6f, 0.6f * low * sc);
    }

    // --- top: dust film, heavier towards the back and the corners, a few fluff specks
    float tx = x - kTopU0, tz = y;   // metres on the top: tx 0..1 (left..right), tz 0..0.59 (back..front)
    if (tx > -0.01f && tx < 1.01f) {
        float dn = pfbm(u, v, 160, 30, 2931, 3);
        float back = sstep(0.42f, 0.02f, tz);
        float corner = sstep(0.38f, 0.48f, std::fabs(tx - 0.5f));
        float dust = clampf(0.28f + 0.5f * back + 0.25f * corner, 0.0f, 1.0f) * (0.55f + 0.45f * dn);
        float speck = sstep(0.83f, 0.90f, pn(u, v, 900, 160, 2932));
        vec3 dc = srgb(168, 162, 152);
        c = mix3(c, dc, 0.30f * dust + 0.35f * speck);
        rough = lerpf(rough, 0.85f, 0.6f * dust);
    }
    // --- pull bars: grip zone polished by hands (a little darker, glossier)
    float px = x - kPullU0;
    if (px > -0.02f && px < 0.34f && y < 0.2f) {
        float g = std::exp(-((px - kPullLen * 0.5f) * (px - kPullLen * 0.5f)) / (0.07f * 0.07f));
        float gn = 0.75f + 0.25f * pn(u, v, 120, 40, 2941);
        c = c * (1.0f - 0.07f * g * gn);
        rough = lerpf(rough, 0.26f, 0.7f * g * gn);
    }
    return vec4(c.x, c.y, c.z, clampf(rough, 0.05f, 1.0f));
}
float oakHeight(float u, float v) {
    OakSample o = oakSample(u, v);
    return 0.5f - 0.35f * o.pore - 0.08f * o.early;
}

// ---------------------------------------------------------------------------
// Door paint: one tile = the whole front, 1.0 m (u = x + 0.5) x 2.15 m (v = y).
constexpr float kPaintU = 1.0f, kPaintV = kH;
vec4 paintAlbedo(float u, float v) {
    float x = u * kPaintU - 0.5f, y = v * kPaintV;
    vec3 base = srgb(229, 225, 214);
    float tone = pfbm(u, v, 6, 12, 3101, 3);
    vec3 c = base * (0.985f + 0.03f * tone);
    float rough = 0.50f + 0.05f * (pfbm(u, v, 40, 80, 3102, 3) - 0.5f);

    // --- hands at the pulls: grime halo (greyer, a little darker) and burnish (glossier)
    for (int d = 0; d < 2; ++d) {
        float sx = d ? 1.0f : -1.0f;
        float hx = sx * kPullX;
        // fingers wrap round the bar, the thumb lands next to it towards the meeting gap
        float dx = (x - hx + sx * 0.004f) / 0.045f, dy = (y - kPullY) / 0.16f;
        float halo = std::exp(-(dx * dx + dy * dy));
        float edge = std::exp(-((x - sx * 0.006f) * (x - sx * 0.006f)) / (0.012f * 0.012f)) *
                     std::exp(-((y - kPullY - 0.03f) * (y - kPullY - 0.03f)) / (0.22f * 0.22f));
        float n = 0.55f + 0.45f * pfbm(u, v, 24, 36, 3111 + uint32_t(d), 2);
        float g = clampf((0.8f * halo + 0.6f * edge) * n, 0.0f, 1.0f);
        c = mix3(c, srgb(190, 182, 168), 0.32f * g);
        rough -= 0.14f * g;
        // a few fingertip smudges (oily, glossier) just beside the bar
        for (int k = 0; k < 4; ++k) {
            float fx = hx + sx * (0.020f + 0.012f * h01(k, d, 3121)) * (k & 1 ? 1.0f : -1.0f);
            float fy = kPullY + (h01(k, d, 3122) - 0.5f) * 0.20f;
            float ex = (x - fx) / 0.006f, ey = (y - fy) / 0.009f;
            float sm = std::exp(-(ex * ex + ey * ey)) * (0.5f + 0.5f * h01(k, d, 3123));
            rough -= 0.12f * sm;
            c = c * (1.0f - 0.02f * sm);
        }
    }
    // --- spray-lacquer mottle: thicker/thinner passes (gloss bands across the door), a
    //     faint warm yellowing towards the top where the light falls
    {
        float pass = pfbm(u, v, 3, 40, 3151, 2);
        rough += 0.06f * (pass - 0.5f) + 0.03f * (pn(u, v, 90, 190, 3152) - 0.5f);
        c = c * (1.0f - 0.012f * (pass - 0.5f));
        c = mix3(c, c * vec3(1.0f, 0.985f, 0.95f), sstep(0.8f, 2.1f, y));
    }
    // --- panel recesses: dust and grime collect on the bottom of each opening and in
    //     the inner corners (front-projected UVs: the bevel lands within a few mm)
    for (int d = 0; d < 2; ++d) {
        float sx = d ? 1.0f : -1.0f;
        float xa = sx * (kMeet + kStile), xb = sx * (kInX - kReveal - kStile);
        float px0 = std::fmin(xa, xb), px1 = std::fmax(xa, xb);
        if (x < px0 - 0.004f || x > px1 + 0.004f) continue;
        const float oy[2][2] = {{kBotY1 + kReveal + kBotRail, kMidRailY - kMidRail * 0.5f},
                                {kMidRailY + kMidRail * 0.5f, kTopY - kReveal - kTopRail}};
        for (int k = 0; k < 2; ++k) {
            if (y < oy[k][0] - 0.004f || y > oy[k][1] + 0.004f) continue;
            float db = std::exp(-std::fabs(y - oy[k][0] - 0.006f) / 0.009f);       // ledge at the bottom
            float dt = std::exp(-std::fabs(y - oy[k][1] + 0.004f) / 0.004f) * 0.4f;   // finer line under the top
            float ds = std::exp(-std::fmin(std::fabs(x - px0), std::fabs(x - px1)) / 0.005f) * 0.35f;
            float dn = 0.5f + 0.5f * pfbm(u, v, 120, 300, 3161 + uint32_t(2 * d + k), 2);
            float dust = clampf((db + dt + ds) * dn, 0.0f, 1.0f);
            c = mix3(c, srgb(168, 160, 146), 0.50f * dust);
            rough = lerpf(rough, 0.80f, 0.6f * dust);
        }
    }
    // --- chips on the meeting edges (doors knock together) and at the pull height:
    //     tiny flakes showing the white primer and, rarely, the bare MDF below
    for (int d = 0; d < 2; ++d) {
        float sx = d ? 1.0f : -1.0f;
        float ex = std::fabs(x - sx * kMeet);
        if (ex > 0.004f || y < 0.15f) continue;
        float ch = pn(u, v, 300, 1600, 3171 + uint32_t(d)) * (1.0f - ex / 0.004f);
        float hot = 0.6f + 0.4f * std::exp(-((y - kPullY) * (y - kPullY)) / 0.09f);
        float chip = sstep(0.62f, 0.68f, ch * hot + 0.12f);
        float deep = sstep(0.74f, 0.78f, ch * hot + 0.12f);
        c = mix3(c, srgb(240, 238, 232), chip * 0.8f);
        c = mix3(c, srgb(150, 120, 88), deep);
        rough = lerpf(rough, 0.75f, chip);
    }
    // --- shoe and vacuum scuffs low on the doors: faint grey horizontal marks
    if (y < 0.30f) {
        float sc = sstep(0.76f, 0.88f, pn(u, v, 40, 700, 3131)) * sstep(0.66f, 0.80f, pn(u, v, 7, 50, 3132));
        float low = sstep(0.30f, 0.12f, y);
        c = mix3(c, srgb(160, 156, 150), 0.12f * sc * low);
        rough += 0.06f * sc * low;
    }
    return vec4(c.x, c.y, c.z, clampf(rough, 0.05f, 1.0f));
}
// orange peel of sprayed lacquer (cells of ~4 texels)
float paintHeight(float u, float v) {
    // orange peel (two scales) plus a few dust nibs trapped in the lacquer
    float h = 0.5f + 0.10f * (pfbm(u, v, 250, 540, 3141, 2) - 0.5f) + 0.05f * (pn(u, v, 60, 130, 3142) - 0.5f);
    h += 0.25f * sstep(0.93f, 0.97f, pn(u, v, 500, 1080, 3143));
    return h;
}

// ---------------------------------------------------------------------------
// UV helpers: planar UVs from positions, chosen by the dominant normal axis, so the
// texture is at real scale on every face (and on the bevels) and each part can take
// its own window of the atlas.
int dominant(const Vertex& v) {
    float ax = std::fabs(v.nx), ay = std::fabs(v.ny), az = std::fabs(v.nz);
    return ax >= ay && ax >= az ? 0 : (ay >= az ? 1 : 2);
}
inline float comp(const Vertex& v, int a) { return a == 0 ? v.px : (a == 1 ? v.py : v.pz); }

// Oak: u along the grain axis `ga` (0 x, 1 y, 2 z), v across. `su` mirrors along u.
void mapOak(MeshBuilder& b, size_t first, int ga, float u0, float v0, float su = 1.0f) {
    for (size_t i = first; i < b.vertices.size(); ++i) {
        Vertex& vt = b.vertices[i];
        int na = dominant(vt);
        int a1 = (na + 1) % 3, a2 = (na + 2) % 3;
        int along = ga != na ? ga : a1;
        int across = along == a1 ? a2 : a1;
        if (ga == na) along = a1, across = a2;   // end grain: any planar mapping
        vt.u = u0 + su * comp(vt, along);
        vt.v = v0 + comp(vt, across);
    }
}
// Paint: u = x + 0.5, v = y on the front; edge faces unfold around the front edge.
void mapPaint(MeshBuilder& b, size_t first) {
    for (size_t i = first; i < b.vertices.size(); ++i) {
        Vertex& vt = b.vertices[i];
        int na = dominant(vt);
        float depth = kFrontZ - vt.pz;
        vt.u = vt.px + 0.5f + (na == 0 ? (vt.nx > 0 ? depth : -depth) : 0.0f);
        vt.v = vt.py + (na == 1 ? (vt.ny > 0 ? depth : -depth) : 0.0f);
    }
}

// Oak board helper: rounded box with oak UVs.
void oakBox(MeshBuilder& b, vec3 mn, vec3 mx, float r, int ga, float u0, float v0, float su = 1.0f, int seg = 3) {
    size_t f = b.vertices.size();
    b.roundedBox(mn, mx, r, seg);
    mapOak(b, f, ga, u0, v0, su);
}
void paintBox(MeshBuilder& b, vec3 mn, vec3 mx, float r, int seg = 2) {
    size_t f = b.vertices.size();
    b.roundedBox(mn, mx, r, seg);
    mapPaint(b, f);
}

// Cylinder along +Z (axis through (x, y)), from z0 to z1: lathe turned onto Z.
void zLathe(MeshBuilder& b, float x, float y, float z0, const std::vector<vec2>& prof, int seg) {
    MeshBuilder t;
    t.lathe({0, 0, 0}, prof, seg);
    t.transform(translate({x, y, z0}) * rotX(90.0f));
    b.append(t);
}

// Bevelled moulding round a rectangular opening of a door frame: `prof` = (inset from
// the opening edge, depth below the front face zf) points, from the frame edge down to
// the panel; mitred corners; smooth normals along the profile.
void bevelFrame(MeshBuilder& b, float ox0, float oy0, float ox1, float oy1, float zf, const std::vector<vec2>& prof) {
    size_t n = prof.size();
    std::vector<vec2> pn(n);   // (inward, +z) normals
    for (size_t k = 0; k < n; ++k) {
        vec2 a = prof[k > 0 ? k - 1 : k], c = prof[k + 1 < n ? k + 1 : k];
        float dd = c.x - a.x, de = c.y - a.y;
        float l = std::sqrt(dd * dd + de * de);
        pn[k] = l > 0 ? vec2{de / l, dd / l} : vec2{0, 1};
    }
    const vec3 corner[4] = {{ox0, oy0, 0}, {ox1, oy0, 0}, {ox1, oy1, 0}, {ox0, oy1, 0}};
    for (int sd = 0; sd < 4; ++sd) {
        vec3 A = corner[sd], B = corner[(sd + 1) % 4];
        vec3 along = normalize(B - A);
        vec3 in(-along.y, along.x, 0.0f);   // counter-clockwise outline: inward is to the left
        uint32_t base = uint32_t(b.vertices.size());
        for (size_t k = 0; k < n; ++k) {
            float d = prof[k].x, z = zf - prof[k].y;
            vec3 nn = normalize(in * pn[k].x + vec3(0, 0, 1) * pn[k].y);
            vec3 p0 = A + in * d + along * d, p1 = B + in * d - along * d;
            b.vertices.push_back({p0.x, p0.y, z, nn.x, nn.y, nn.z, 0, 0});
            b.vertices.push_back({p1.x, p1.y, z, nn.x, nn.y, nn.z, 0, 0});
        }
        for (uint32_t k = 0; k + 1 < uint32_t(n); ++k) {
            uint32_t a = base + 2 * k, c = a + 1, e = a + 2, f = a + 3;
            vec3 pa(b.vertices[a].px, b.vertices[a].py, b.vertices[a].pz), pc(b.vertices[c].px, b.vertices[c].py, b.vertices[c].pz),
                pe(b.vertices[e].px, b.vertices[e].py, b.vertices[e].pz);
            vec3 nn(b.vertices[a].nx, b.vertices[a].ny, b.vertices[a].nz);
            if (dot(cross(pc - pa, pe - pa), nn) >= 0) b.indices.insert(b.indices.end(), {a, c, f, a, f, e});
            else b.indices.insert(b.indices.end(), {a, f, c, a, e, f});
        }
    }
}

// Moves the triangles (from index `firstIndex` on) that satisfy `pred(centroid, normal)`
// from `src` into `dst` (vertices are copied; the unused ones left in `src` cost nothing).
void splitTris(MeshBuilder& src, size_t firstIndex, MeshBuilder& dst, const std::function<bool(vec3, vec3)>& pred) {
    std::vector<uint32_t> keep(src.indices.begin(), src.indices.begin() + long(firstIndex));
    for (size_t i = firstIndex; i + 2 < src.indices.size(); i += 3) {
        const Vertex* t[3] = {&src.vertices[src.indices[i]], &src.vertices[src.indices[i + 1]], &src.vertices[src.indices[i + 2]]};
        vec3 c(0.0f), n(0.0f);
        for (const Vertex* v : t) {
            c = c + vec3(v->px, v->py, v->pz) * (1.0f / 3.0f);
            n = n + vec3(v->nx, v->ny, v->nz);
        }
        if (pred(c, normalize(n))) {
            uint32_t b = uint32_t(dst.vertices.size());
            for (const Vertex* v : t) dst.vertices.push_back(*v);
            dst.indices.insert(dst.indices.end(), {b, b + 1, b + 2});
        } else {
            keep.insert(keep.end(), {src.indices[i], src.indices[i + 1], src.indices[i + 2]});
        }
    }
    src.indices.swap(keep);
}

}  // namespace

D3_MODEL(wardrobe, "Two-door wardrobe: oak carcass, painted shaker doors, oak bar pulls", 1.00f, 2.15f, 0.58f) {
    using namespace showcase;
    // ---- materials ---------------------------------------------------------
    Material oakM;
    oakM.name = "wardrobe/oak";
    oakM.albedo = vec3(1.0f);
    oakM.albedoTexture = m.texture("wardrobe/oak", oakAlbedo, oakHeight, 0.22f);
    oakM.normalTexture = oakM.albedoTexture;
    oakM.uvScaleU = 1.0f / kOakU;
    oakM.uvScaleV = 1.0f / kOakV;
    uint32_t oak = m.material(oakM);

    Material paintM;
    paintM.name = "wardrobe/paint";
    paintM.albedo = vec3(0.975f, 0.950f, 0.900f);   // warm off-white, sits with the walls
    paintM.albedoTexture = m.texture("wardrobe/paint", paintAlbedo, paintHeight, 0.06f);
    paintM.normalTexture = paintM.albedoTexture;
    paintM.uvScaleU = 1.0f / kPaintU;
    paintM.uvScaleV = 1.0f / kPaintV;
    uint32_t paint = m.material(paintM);
    // the same paint on the door edges inside the reveals: they only see a 2.5 mm slot of
    // the room, so they are in deep shade (baked occlusion)
    Material edgeM = paintM;
    edgeM.name = "wardrobe/paint-edge";
    edgeM.albedo = vec3(0.30f);
    uint32_t paintEdge = m.material(edgeM);

    Material metalM;
    metalM.name = "wardrobe/nickel";
    metalM.albedo = vec3(0.62f, 0.60f, 0.56f);
    metalM.metallic = 1.0f;
    metalM.roughness = 0.32f;
    uint32_t metal = m.material(metalM);

    Material bsM;
    bsM.name = "wardrobe/black-steel";
    bsM.albedo = srgb(30, 29, 28);
    bsM.roughness = 0.42f;
    uint32_t blackSteel = m.material(bsM);

    Material hbM;
    hbM.name = "wardrobe/hardboard";
    hbM.albedo = srgb(128, 100, 74);
    hbM.roughness = 0.82f;
    uint32_t hardboard = m.material(hbM);

    // inside of the closed carcass: seen only through the reveals, where it is in deep shade
    Material darkM;
    darkM.name = "wardrobe/inside";
    darkM.albedo = srgb(46, 40, 34);
    darkM.roughness = 0.9f;
    uint32_t inside = m.material(darkM);

    // small per-instance assembly tolerances
    float dropR = m.rng.range(-0.0006f, 0.0006f);   // right door sits a hair higher/lower
    float twistL = m.rng.range(-0.0004f, 0.0004f);

    // ---- carcass (oak) -------------------------------------------------------
    // sides: full height, down to the floor
    oakBox(m.b, {-kSideX, 0.0f, kBackZ}, {-kInX, kTopY, kFrontZ}, 0.003f, 1, 0.0f, 0.29f, 1.0f);
    oakBox(m.b, {kInX, 0.0f, kBackZ}, {kSideX, kTopY, kFrontZ}, 0.003f, 1, 2.14f, 0.0f, -1.0f);
    // solid top with overhang, softly rounded front edge
    oakBox(m.b, {-kW * 0.5f, kTopY, -kD * 0.5f}, {kW * 0.5f, kH, kD * 0.5f}, 0.006f, 0, kTopU0 + 0.5f, 0.29f, 1.0f, 4);
    // bottom panel between the sides (its front edge shows under the doors)
    oakBox(m.b, {-kInX, kBotY0, kBackZ + 0.008f}, {kInX, kBotY1, kFrontZ}, 0.002f, 0, 0.95f, 0.43f);
    // kick plate set back 40 mm, 2 mm off the floor
    oakBox(m.b, {-kInX, 0.002f, kFrontZ - 0.058f}, {kInX, kBotY0, kFrontZ - 0.040f}, 0.002f, 0, 1.2f, 0.17f);
    // cornice: a stepped frieze under the top (the top's front/side overhang reads as a
    // two-step crown instead of a single thin slab), then a small cove fillet under it
    oakBox(m.b, {-kW * 0.5f + 0.004f, kTopY - 0.020f, -kD * 0.5f + 0.006f}, {kW * 0.5f - 0.004f, kTopY, kD * 0.5f - 0.004f}, 0.004f, 0,
           kTopU0 + 0.2f, 0.05f, 1.0f, 3);
    oakBox(m.b, {-kW * 0.5f + 0.007f, kTopY - 0.030f, -kD * 0.5f + 0.008f}, {kW * 0.5f - 0.007f, kTopY - 0.019f, kD * 0.5f - 0.007f}, 0.006f, 0,
           kTopU0 + 0.3f, 0.12f, 1.0f, 4);
    // plinth fascia: a base moulding wrapping the bottom of the sides and the front
    oakBox(m.b, {-kW * 0.5f + 0.006f, 0.0015f, -kD * 0.5f + 0.010f}, {-kSideX + 0.0005f, 0.070f, kFrontZ + 0.0045f}, 0.003f, 2, 0.3f, 0.40f);
    oakBox(m.b, {kSideX - 0.0005f, 0.0015f, -kD * 0.5f + 0.010f}, {kW * 0.5f - 0.006f, 0.070f, kFrontZ + 0.0045f}, 0.003f, 2, 1.4f, 0.40f);
    oakBox(m.b, {-kW * 0.5f + 0.006f, 0.0015f, kFrontZ - 0.001f}, {kW * 0.5f - 0.006f, 0.070f, kFrontZ + 0.0045f}, 0.003f, 0, 1.6f, 0.22f);
    // rear plinth rail and a centre stretcher under the top (rarely seen, but real)
    oakBox(m.b, {-kInX, 0.002f, kBackZ + 0.010f}, {kInX, kBotY0, kBackZ + 0.028f}, 0.002f, 0, 0.3f, 0.05f);
    m.emit(oak);

    // hardboard back in its rebate, and the dark inside lining (quads just inside the
    // carcass faces, stopping short of the front edges so the oak bevels stay visible)
    {
        const float e = 0.0006f;
        const float zf = kFrontZ - 0.004f, zb = kBackZ + 0.007f;
        m.b.box({-kInX, kBotY1, kBackZ + 0.001f}, {kInX, kTopY, kBackZ + 0.007f});
        m.emit(hardboard);
        m.b.quad({-kInX, kBotY1, zb + e}, {2 * kInX, 0, 0}, {0, kTopY - kBotY1, 0});
        // left / right inner faces
        m.b.quad({-kInX + e, kBotY1, zb}, {0, kTopY - kBotY1, 0}, {0, 0, zf - zb});
        m.b.quad({kInX - e, kBotY1, zb}, {0, 0, zf - zb}, {0, kTopY - kBotY1, 0});
        // floor of the cupboard and underside of the top
        m.b.quad({-kInX, kBotY1 + e, zb}, {0, 0, zf - zb}, {2 * kInX, 0, 0});
        m.b.quad({-kInX, kTopY - e, zb}, {2 * kInX, 0, 0}, {0, 0, zf - zb});
        // backs of the doors (seen at a slant through the meeting gap)
        float zd = kFrontZ - kDoorT - e;
        m.b.quad({-kInX, kBotY1, zd}, {0, kTopY - kBotY1, 0}, {2 * kInX, 0, 0});
        m.emit(inside);
    }

    // ---- doors (painted shaker) ------------------------------------------------
    const float doorY0 = kBotY1 + kReveal, doorY1 = kTopY - kReveal;
    const float zf = kFrontZ, zb = kFrontZ - kDoorT;
    const float panelZ = kFrontZ - 0.008f;   // recessed panel face
    MeshBuilder edges;
    for (int d = 0; d < 2; ++d) {
        float sx = d ? 1.0f : -1.0f;
        float xOut = sx * (kInX - kReveal), xIn = sx * kMeet;
        float x0 = std::fmin(xOut, xIn), x1 = std::fmax(xOut, xIn);
        float dy = d ? dropR : 0.0f;
        float y0 = doorY0 + dy, y1 = doorY1 + dy;
        size_t first = m.b.vertices.size(), firstIdx = m.b.indices.size();
        const float r = 0.0018f;
        // stiles full height, rails between them
        paintBox(m.b, {x0, y0, zb}, {x0 + kStile, y1, zf}, r);
        paintBox(m.b, {x1 - kStile, y0, zb}, {x1, y1, zf}, r);
        paintBox(m.b, {x0 + kStile, y1 - kTopRail, zb}, {x1 - kStile, y1, zf}, r);
        paintBox(m.b, {x0 + kStile, y0, zb}, {x1 - kStile, y0 + kBotRail, zf}, r);
        paintBox(m.b, {x0 + kStile, kMidRailY - kMidRail * 0.5f + dy, zb}, {x1 - kStile, kMidRailY + kMidRail * 0.5f + dy, zf}, r);
        // recessed panels (sit in grooves in the frame), a small round on the visible edge
        paintBox(m.b, {x0 + kStile - 0.008f, y0 + kBotRail - 0.008f, zb + 0.003f},
                 {x1 - kStile + 0.008f, kMidRailY - kMidRail * 0.5f + dy + 0.008f, panelZ}, 0.0025f, 2);
        paintBox(m.b, {x0 + kStile - 0.008f, kMidRailY + kMidRail * 0.5f + dy - 0.008f, zb + 0.003f},
                 {x1 - kStile + 0.008f, y1 - kTopRail + 0.008f, panelZ}, 0.0025f, 2);
        // bevelled moulding round both panels
        {
            const std::vector<vec2> prof = {{0.0f, 0.0010f}, {0.0007f, 0.0017f}, {0.0058f, 0.0068f}, {0.0072f, 0.0080f}};
            size_t f = m.b.vertices.size();
            bevelFrame(m.b, x0 + kStile, y0 + kBotRail, x1 - kStile, kMidRailY - kMidRail * 0.5f + dy, zf, prof);
            bevelFrame(m.b, x0 + kStile, kMidRailY + kMidRail * 0.5f + dy, x1 - kStile, y1 - kTopRail, zf, prof);
            mapPaint(m.b, f);
        }
        // a whisper of twist on the left door (doors are never perfectly coplanar)
        if (d == 0 && std::fabs(twistL) > 0.0f) {
            for (size_t i = first; i < m.b.vertices.size(); ++i) {
                Vertex& v = m.b.vertices[i];
                float t = (v.py - y0) / (y1 - y0) * ((v.px - x0) / (x1 - x0));
                v.pz += twistL * t;
            }
        }
        // hinge sag: the meeting edge drops ~0.9 mm (more on the heavier left door) and
        // leans out a hair at the top, so the meeting gap is slightly tapered
        {
            float sag = d ? 0.0007f : 0.0010f, lean = d ? 0.0006f : 0.0003f;
            for (size_t i = first; i < m.b.vertices.size(); ++i) {
                Vertex& v = m.b.vertices[i];
                float t = std::fabs(v.px - xOut) / (x1 - x0);
                v.py -= sag * t;
                v.pz += lean * t * (v.py - y0) / (y1 - y0);
            }
        }
        // door edge faces in the reveals (behind the front round-over) -> shaded edge paint
        splitTris(m.b, firstIdx, edges, [&](vec3 c, vec3 n) {
            if (c.z > zf - 0.0022f) return false;
            bool sideEdge = std::fabs(n.x) > 0.7f && (std::fabs(c.x - x0) < 0.0008f || std::fabs(c.x - x1) < 0.0008f);
            bool endEdge = std::fabs(n.y) > 0.7f && (std::fabs(c.y - y0) < 0.0016f || std::fabs(c.y - y1) < 0.0016f);
            return sideEdge || endEdge;
        });
    }
    m.emit(paint);
    m.b = std::move(edges);
    m.emit(paintEdge);

    // ---- pulls (oak bars on turned black steel posts) ----------------------------------------
    {
        const float barZ0 = kFrontZ + 0.027f, barZ1 = barZ0 + 0.016f;
        MeshBuilder posts;   // turned posts in black powder-coated steel
        for (int d = 0; d < 2; ++d) {
            float sx = d ? 1.0f : -1.0f;
            float cx = sx * kPullX;
            float cy = kPullY + (d ? dropR : 0.0f);
            size_t f = m.b.vertices.size();
            m.b.roundedBox({cx - 0.011f, cy - kPullLen * 0.5f, barZ0}, {cx + 0.011f, cy + kPullLen * 0.5f, barZ1}, 0.0065f, 4);
            // turned posts: flared foot on the door, slim neck, a bead under the bar
            const std::vector<vec2> post = {{0.0f, 0.0f},       {0.0085f, 0.0f},   {0.0085f, 0.0012f}, {0.0075f, 0.0032f},
                                            {0.0062f, 0.0075f}, {0.0058f, 0.016f}, {0.0063f, 0.0230f}, {0.0066f, 0.0295f}};
            for (int k = 0; k < 2; ++k) zLathe(posts, cx, cy + (k ? 0.5f : -0.5f) * kPullPitch, kFrontZ - 0.0005f, post, 20);
            // u along the bar (y), each bar its own strip of the atlas
            mapOak(m.b, f, 1, kPullU0 - (cy - kPullLen * 0.5f), d ? 0.12f : 0.05f);
        }
        m.emit(oak);
        m.b = std::move(posts);
        m.emit(blackSteel);
    }

    // ---- concealed hinges (show in the side reveals) --------------------------------
    {
        const float hingeY[4] = {0.24f, 0.86f, 1.48f, 2.00f};
        for (int d = 0; d < 2; ++d) {
            MeshBuilder h;
            for (float hy : hingeY) {
                float yy = hy + (d ? dropR : 0.0f);
                // mounting plate on the side, 37 mm back from the front edge
                h.roundedBox({-kInX, yy - 0.026f, zb - 0.048f}, {-kInX + 0.009f, yy + 0.026f, zb - 0.012f}, 0.002f, 1);
                // arm: from the plate to the cup in the door, just behind the door back
                h.roundedBox({-kInX + 0.004f, yy - 0.0085f, zb - 0.044f}, {-kInX + 0.030f, yy + 0.0085f, zb - 0.002f}, 0.002f, 1);
                // knuckle where the arm turns into the cup (the bit seen through the reveal)
                h.roundedBox({-kInX + 0.001f, yy - 0.010f, zb - 0.010f}, {-kInX + 0.012f, yy + 0.010f, zb - 0.0005f}, 0.002f, 1);
                // cup flange on the door back
                zLathe(h, -kInX + 0.0245f, yy, zb - 0.0016f, {{0.0f, 0.0f}, {0.0230f, 0.0f}, {0.0235f, 0.0008f}, {0.0235f, 0.0016f}}, 20);
                // screw heads on the plate (pan heads)
                for (int k = 0; k < 2; ++k) {
                    MeshBuilder s;
                    s.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0036f, 0.0f}, {0.0032f, 0.0012f}, {0.0018f, 0.0019f}, {0.0f, 0.0021f}}, 12);
                    s.transform(translate({-kInX + 0.009f, yy + (k ? 0.017f : -0.017f), zb - 0.030f}) * rotZ(-90.0f));
                    h.append(s);
                }
            }
            if (d) h.transform(scale({-1.0f, 1.0f, 1.0f}));
            if (d) {
                // mirroring flips the winding: swap two indices per triangle
                for (size_t i = 0; i + 2 < h.indices.size(); i += 3) std::swap(h.indices[i + 1], h.indices[i + 2]);
            }
            m.b.append(h);
        }
        m.emit(metal);
    }

    // ---- small details and signs of life -----------------------------------------------
    Material brassM;
    brassM.name = "wardrobe/brass";
    brassM.albedo = vec3(0.86f, 0.66f, 0.32f);
    brassM.metallic = 1.0f;
    brassM.roughness = 0.38f;
    uint32_t brass = m.material(brassM);
    Material capM;
    capM.name = "wardrobe/cap";
    capM.albedo = srgb(196, 160, 116);
    capM.roughness = 0.45f;
    uint32_t cap = m.material(capM);
    Material leatherM;
    leatherM.name = "wardrobe/leather";
    leatherM.albedo = srgb(98, 58, 34);
    leatherM.roughness = 0.6f;
    uint32_t leather = m.material(leatherM);
    Material cardM;
    cardM.name = "wardrobe/cardboard";
    cardM.albedo = srgb(160, 126, 90);
    cardM.roughness = 0.88f;
    uint32_t card = m.material(cardM);
    Material paperM;
    paperM.name = "wardrobe/paper";
    paperM.albedo = srgb(218, 212, 196);
    paperM.roughness = 0.85f;
    paperM.transmission = 0.3f;
    uint32_t paper = m.material(paperM);
    Material rubberM;
    rubberM.name = "wardrobe/mat";
    rubberM.albedo = srgb(92, 102, 100);
    rubberM.roughness = 0.78f;
    uint32_t rubber = m.material(rubberM);
    Material fabM;
    fabM.name = "wardrobe/strap";
    fabM.albedo = srgb(34, 33, 32);
    fabM.roughness = 0.92f;
    uint32_t fabric = m.material(fabM);

    const float keyX = -kPullX, keyY = 1.30f;
    // brass: escutcheon, key, split ring, tag grommet, two coins on the top
    {
        zLathe(m.b, keyX, keyY, kFrontZ - 0.0004f, {{0.0f, 0.0f}, {0.0095f, 0.0f}, {0.0095f, 0.0007f}, {0.0084f, 0.0016f}, {0.0f, 0.0019f}}, 24);
        // shaft with a collar, then the flat bow (vertical, in the y-z plane)
        zLathe(m.b, keyX, keyY, kFrontZ + 0.001f, {{0.0f, 0.0f}, {0.0024f, 0.0f}, {0.0024f, 0.012f}, {0.0034f, 0.013f}, {0.0034f, 0.016f}, {0.0026f, 0.018f}, {0.0f, 0.018f}}, 12);
        m.b.roundedBox({keyX - 0.0013f, keyY - 0.0105f, kFrontZ + 0.018f}, {keyX + 0.0013f, keyY + 0.0105f, kFrontZ + 0.041f}, 0.0011f, 2);
        // split ring through the bow hole, hanging in the x-y plane
        std::vector<vec3> ring;
        const float rr = 0.0095f, rz = kFrontZ + 0.035f;
        for (int i = 0; i <= 40; ++i) {
            float a = float(i) / 40.0f * 6.2831853f * 1.05f;
            ring.push_back({keyX + rr * std::sin(a) + 0.0004f * float(i) / 40.0f, keyY - rr + rr * std::cos(a), rz + 0.0010f * float(i) / 40.0f});
        }
        m.b.tube(ring, 0.0007f, 6);
        // grommet in the tag
        {
            MeshBuilder g;
            g.lathe({0, 0, 0}, {{0.0014f, 0.0f}, {0.0034f, 0.0f}, {0.0034f, 0.0008f}, {0.0014f, 0.0008f}}, 14, false, false);
            g.transform(translate({keyX, keyY - 2 * rr - 0.0035f, rz + 0.0018f}) * rotX(90.0f));
            m.b.append(g);
        }
        // coins on the top, near the front right corner
        for (int k = 0; k < 2; ++k) {
            MeshBuilder c;
            c.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0118f, 0.0f}, {0.0121f, 0.0004f}, {0.0121f, 0.0014f}, {0.0115f, 0.0019f}, {0.0f, 0.0019f}}, 24);
            c.transform(translate({0.40f + 0.018f * float(k), kH + 0.0019f * float(k), 0.20f + 0.008f * float(k)}));
            m.b.append(c);
        }
        m.emit(brass);
    }
    // leather tag on the key ring, turned a little
    {
        MeshBuilder t;
        t.roundedBox({-0.010f, -0.032f, -0.0012f}, {0.010f, 0.0f, 0.0012f}, 0.0011f, 2);
        t.transform(translate({keyX, keyY - 2 * 0.0095f - 0.0005f, kFrontZ + 0.0365f}) * rotZ(7.0f));
        m.b.append(t);
        m.emit(leather);
    }
    // plastic cover caps over the assembly screws on the outer faces of the sides
    {
        const float ys[2] = {kBotY0 + 0.0095f, kTopY - 0.040f}, zs[2] = {kFrontZ - 0.050f, kBackZ + 0.060f};
        for (int s = 0; s < 2; ++s)
            for (float y : ys)
                for (float z : zs) {
                    MeshBuilder c;
                    c.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0065f, 0.0f}, {0.0062f, 0.0007f}, {0.0045f, 0.0013f}, {0.0f, 0.0015f}}, 16);
                    c.transform(translate({s ? kSideX - 0.0002f : -kSideX + 0.0002f, y, z}) * rotZ(s ? -90.0f : 90.0f));
                    m.b.append(c);
                }
        m.emit(cap);
    }
    // edge banding on the front edges of the sides (a hairline joint and cross grain)
    oakBox(m.b, {-kSideX + 0.0004f, 0.071f, kFrontZ - 0.0002f}, {-kInX - 0.0004f, kTopY - 0.0005f, kFrontZ + 0.0006f}, 0.0003f, 1, 1.8f, 0.52f, 1.0f, 1);
    oakBox(m.b, {kInX + 0.0004f, 0.071f, kFrontZ - 0.0002f}, {kSideX - 0.0004f, kTopY - 0.0005f, kFrontZ + 0.0006f}, 0.0003f, 1, 0.4f, 0.55f, 1.0f, 1);
    m.emit(oak);
    // anti-tip wall bracket on the top at the back, with two pan-head screws
    {
        m.b.roundedBox({-0.020f, kH, -kD * 0.5f + 0.001f}, {0.020f, kH + 0.0018f, -kD * 0.5f + 0.030f}, 0.0007f, 1);
        m.b.roundedBox({-0.020f, kH, -kD * 0.5f - 0.0008f}, {0.020f, kH + 0.040f, -kD * 0.5f + 0.001f}, 0.0007f, 1);
        for (int k = 0; k < 2; ++k) {
            MeshBuilder s;
            s.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0040f, 0.0f}, {0.0036f, 0.0012f}, {0.0020f, 0.0020f}, {0.0f, 0.0022f}}, 12);
            s.transform(translate({k ? 0.010f : -0.010f, kH + 0.0018f, -kD * 0.5f + 0.017f}));
            m.b.append(s);
        }
        m.emit(metal);
    }
    // a storage box on the top, pushed back and a little askew, with its lid
    {
        m.b.roundedBox({-0.21f, 0.0f, -0.16f}, {0.21f, 0.165f, 0.16f}, 0.003f, 2);
        m.b.roundedBox({-0.213f, 0.135f, -0.163f}, {0.213f, 0.177f, 0.163f}, 0.0025f, 2);
        // a fold flap edge on the lid and a crushed corner dent: a strip of tape across
        m.b.transform(translate({-0.22f, kH, -0.05f}) * rotateY(0.06f));
        m.emit(card);
        // packing tape over the lid seam and down both ends (glossier, a shade lighter)
        m.b.roundedBox({-0.024f, 0.1765f, -0.1640f}, {0.024f, 0.1778f, 0.1640f}, 0.0004f, 1);
        m.b.roundedBox({-0.024f, 0.095f, 0.1628f}, {0.024f, 0.1778f, 0.1642f}, 0.0004f, 1);
        m.b.roundedBox({-0.024f, 0.095f, -0.1642f}, {0.024f, 0.1778f, -0.1628f}, 0.0004f, 1);
        m.b.transform(translate({-0.22f, kH, -0.05f}) * rotateY(0.06f));
        Material tapeM;
        tapeM.name = "wardrobe/tape";
        tapeM.albedo = srgb(176, 146, 104);
        tapeM.roughness = 0.30f;
        m.emit(m.material(tapeM));
    }
    // a rolled exercise mat on the right of the top, with a spiral end and two straps
    {
        const float mr = 0.055f, ml = 0.50f, mx = 0.24f, my = kH + mr;
        MeshBuilder r;
        r.lathe({0, 0, 0}, {{0.012f, 0.0f}, {mr, 0.0f}, {mr, ml}, {0.012f, ml}, {0.012f, 0.0f}}, 32, false, false);
        for (int e = 0; e < 2; ++e) {
            std::vector<vec3> sp;
            for (int i = 0; i <= 160; ++i) {
                float t = float(i) / 160.0f, a = t * 6.2831853f * 7.0f;
                float rad = 0.013f + (mr - 0.015f) * t;
                sp.push_back({rad * std::cos(a), e ? ml + 0.0004f : -0.0004f, rad * std::sin(a)});
            }
            r.tube(sp, 0.0011f, 5, false);
        }
        r.transform(translate({mx, my, -ml * 0.5f + 0.01f}) * rotateY(-0.05f) * rotX(90.0f));
        m.b.append(r);
        m.emit(rubber);
        // straps built in the roll's own frame so they hug it exactly (snug, flattened band)
        for (int k = 0; k < 2; ++k) {
            std::vector<vec3> st;
            float y = ml * 0.5f + (k ? 0.15f : -0.15f);
            for (int i = 0; i <= 36; ++i) {
                float a = float(i) / 36.0f * 6.2831853f;
                st.push_back({(mr + 0.0008f) * std::cos(a), y, (mr + 0.0008f) * std::sin(a)});
            }
            m.b.tube(st, 0.0016f, 6, false);
        }
        m.b.transform(translate({mx, my, -ml * 0.5f + 0.01f}) * rotateY(-0.05f) * rotX(90.0f));
        m.emit(fabric);
    }
    // a folded sheet of paper lying on the top near the front, half opened
    {
        const float pw = 0.148f, ph = 0.105f;
        m.b.sheet(10, 6, [&](float s, float t) {
            float x = (s - 0.5f) * pw, z = (t - 0.5f) * ph * 2.0f;
            float lift = 0.012f * sstep(0.0f, 1.0f, std::fabs(z) / ph) * (z > 0 ? 1.0f : 0.25f);
            lift += 0.0008f * (1.0f - std::fabs(z) / ph);
            return vec3(x, lift + 0.0003f, z);
        });
        m.b.transform(translate({-0.06f, kH, 0.205f}) * rotateY(0.30f));
        m.emit(paper, true);
    }
}
