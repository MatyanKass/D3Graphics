// Floor plant: a mature Monstera deliciosa (~1.4 m) trained up a coir pole, in a
// speckled stoneware planter on the floor. Leaves are alpha-masked sheets cut from a
// procedural 2x2 leaf atlas (outline, splits and holes in the opacity; veins in the
// albedo and normal map), with a separate paler underside layer 0.5 mm below the top
// (real leaf thickness, different colour) and diffuse transmission for backlight.
// Origin: floor centre of the pot; front (+Z) towards the room.
#include <algorithm>
#include <functional>

#include "model.h"

namespace {
using namespace showcase;
using d3::gfx::Vertex;

// ---- small noise kit with independent periods per axis ------------------------
uint32_t hsh(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(y) * 0xd8163841u ^ (s + 0x9e3779b9u) * 0xcb1ab31fu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    return h ^ (h >> 15);
}
float h01(int x, int y, uint32_t s) { return float(hsh(x, y, s) & 0xFFFFFF) / 16777215.0f; }
int wrapi(int a, int p) { return p > 0 ? ((a % p) + p) % p : a; }
float vn(float x, float y, uint32_t s, int px = 0, int py = 0) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - float(xi), fy = y - float(yi);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = h01(wrapi(xi, px), wrapi(yi, py), s), b = h01(wrapi(xi + 1, px), wrapi(yi, py), s);
    float c = h01(wrapi(xi, px), wrapi(yi + 1, py), s), d = h01(wrapi(xi + 1, px), wrapi(yi + 1, py), s);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
float fbm(float x, float y, uint32_t s, int oct, int px = 0, int py = 0) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        sum += amp * vn(x, y, s + uint32_t(i) * 131u, px, py);
        norm += amp;
        x *= 2;
        y *= 2;
        px *= 2;
        py *= 2;
        amp *= 0.5f;
    }
    return sum / norm;
}
float sstep(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
vec3 mix3(vec3 a, vec3 b, float t) { return a * (1 - t) + b * t; }

// ---- leaf atlas -----------------------------------------------------------------
// Leaf space (units of blade length): midrib along +y from the sinus (y ~ 0.03) to the
// tip (y = 1), x across (half width ~0.45), basal lobes down to y ~ -0.09.
// Atlas cell = x in [-0.6, 0.6], y in [-0.2, 1.0].
struct LeafVar {
    uint32_t seed;
    float splitProb, holeProb, splitIn, splitWidth;
    float young, yellow, scorch;
};
const LeafVar kVar[4] = {
    {11u, 0.92f, 0.80f, 0.13f, 1.00f, 0.0f, 0.0f, 0.25f},  // mature, many holes
    {23u, 0.85f, 0.55f, 0.16f, 0.85f, 0.0f, 0.0f, 0.55f},  // mature, fewer holes
    {37u, 0.55f, 0.30f, 0.27f, 0.60f, 1.0f, 0.0f, 0.00f},  // young upper leaf
    {49u, 0.88f, 0.65f, 0.15f, 0.95f, 0.0f, 1.0f, 1.00f},  // old lower leaf, yellowing
};

struct LeafSample {
    float opacity = 0, vein = 0, minor = 0, midrib = 0, margin = 0, bulge = 0;
    float edgeDist = 1, outline = 1, a = 0, y = 0;
};

LeafSample leafField(int var, float x, float y) {
    const LeafVar& P = kVar[var];
    const float aa = 0.0026f;  // ~1.1 texel of the atlas cell
    LeafSample o;
    float a = std::fabs(x);
    int side = x < 0 ? 0 : 1;
    o.a = a;
    o.y = y;
    // Outline (polar around the blade centre)
    float dx = x, dy = y - 0.42f;
    float r = std::sqrt(dx * dx + dy * dy);
    float phi = std::atan2(dx, dy), ap = std::fabs(phi);
    float R = 0.48f - 0.02f * std::cos(phi) + 0.03f * std::cos(2 * phi) + 0.10f * std::exp(-(phi / 0.20f) * (phi / 0.20f)) -
              0.135f * std::exp(-((ap - kPi) / 0.12f) * ((ap - kPi) / 0.12f));
    R *= 1.0f + (side ? 1.0f : -1.0f) * (h01(int(P.seed), 7, 3u) - 0.5f) * 0.06f;
    R += 0.010f * (vn(ap * 7.0f, float(side) * 13.0f, P.seed + 1) - 0.5f);
    if (P.young > 0) R *= 0.97f;
    float edge = R - r;
    // Lateral veins: y0 = height where the vein through (x, y) leaves the midrib.
    // F(y0) = y0 + a * (sl(y0) + c a) is monotonic in y0: solve by bisection.
    auto slf = [](float t) { return lerpf(-0.45f, 0.42f, sstep(-0.02f, 0.36f, t)); };
    float lo = -1.5f, hi = 2.0f;
    for (int it = 0; it < 22; ++it) {
        float mid = 0.5f * (lo + hi);
        if (mid + a * (slf(mid) + 0.30f * a) < y) lo = mid;
        else hi = mid;
    }
    float y0 = 0.5f * (lo + hi);
    float slope = slf(y0) + 0.60f * a;
    float cperp = 1.0f / std::sqrt(1.0f + slope * slope);
    const float sp = 0.088f;
    float q = (y0 - 0.035f) / sp + 0.30f * (vn(y0 * 7.0f, float(side) * 5.0f + 1.0f, P.seed + 3) - 0.5f);
    float k = std::floor(q), f = q - k;
    float dv = std::min(f, 1.0f - f) * sp * cperp;  // distance to the nearest lateral vein
    bool veinsHere = q > -0.3f && y0 < 0.95f;
    float vw = 0.0034f * (1.0f - 0.45f * sstep(0.05f, 0.45f, a));
    if (veinsHere) o.vein = 1.0f - sstep(vw - aa, vw + aa, dv);
    float wmid = 0.0045f + 0.013f * clampf(1.0f - y, 0.0f, 1.0f);
    o.vein *= sstep(wmid, wmid + 0.004f, a);  // laterals start at the midrib edge
    // Fine secondary veins parallel to the laterals (soft, >= 3 texels wide)
    float f4 = f * 4.0f - std::floor(f * 4.0f);
    float d2 = std::min(f4, 1.0f - f4) * sp * cperp * 0.25f;
    if (veinsHere) o.minor = (1.0f - sstep(0.0f, 0.0045f, d2)) * 0.6f * (1.0f - o.vein);
    o.bulge = veinsHere ? std::sin(kPi * f) : 0.5f;
    // Midrib
    if (y > 0.0f && y < 0.99f) {
        float wm = 0.0045f + 0.013f * clampf(1.0f - y, 0.0f, 1.0f);
        o.midrib = 1.0f - sstep(wm - aa, wm + aa, a);
    }
    // Splits from the margin inwards (between two laterals), holes nearer the midrib
    int ki = int(k);
    float yc = 0.035f + (float(ki) + 0.5f) * sp;
    float cut = 1.0f, cutEdge = 1.0f;
    if (veinsHere && ki >= 0 && yc < 0.86f) {
        float hs = h01(ki, side, P.seed + 10), hd = h01(ki, side, P.seed + 11), hw = h01(ki, side, P.seed + 12);
        float dy = (f - 0.5f) * sp * cperp;
        float a0 = P.splitIn + 0.07f * hd + (yc > 0.7f ? 0.06f : 0.0f);
        bool split = hs < P.splitProb && yc > 0.06f && yc < 0.80f;
        if (split) {
            float w = (0.0075f + 0.022f * sstep(a0, a0 + 0.25f, a) * (0.7f + 0.6f * hw)) * P.splitWidth;
            float dxs = std::max(a0 - a, 0.0f);
            float d = std::sqrt(dy * dy + dxs * dxs) - w;
            cut = std::min(cut, sstep(-aa, aa, d));
            cutEdge = std::min(cutEdge, d);
        }
        float hh = h01(ki, side, P.seed + 13);
        if (hh < P.holeProb && yc > 0.10f) {
            float aEnd = split ? a0 - 0.035f : 0.30f;
            float ah = lerpf(0.07f, aEnd, 0.5f + 0.1f * (h01(ki, side, P.seed + 14) - 0.5f));
            float ra = std::max(0.014f, std::min(0.06f, (aEnd - 0.07f) * 0.5f)) * (0.75f + 0.35f * h01(ki, side, P.seed + 15));
            float rb = (0.010f + 0.008f * h01(ki, side, P.seed + 16)) * (P.young > 0 ? 0.75f : 1.0f);
            float ex = (a - ah) / ra, ey = dy / rb;
            float e = std::sqrt(ex * ex + ey * ey);
            float d = (e - 1.0f) * rb;
            cut = std::min(cut, sstep(-aa, aa, d));
            cutEdge = std::min(cutEdge, d);
        }
    }
    o.opacity = sstep(-aa, aa, edge) * cut;
    o.edgeDist = std::min(edge, cutEdge);
    o.outline = edge;
    o.margin = 1.0f - sstep(0.0f, 0.0045f, o.edgeDist);
    return o;
}

constexpr int kTex = 1024;
// Leaf atlas texel -> (variant, leaf x, leaf y)
void atlasToLeaf(float u, float v, int& var, float& x, float& y) {
    int cx = u >= 0.5f ? 1 : 0, cy = v >= 0.5f ? 1 : 0;
    var = cx + 2 * cy;
    float lu = u * 2.0f - float(cx), lv = v * 2.0f - float(cy);
    x = (lu - 0.5f) * 1.2f;
    y = -0.2f + lv * 1.2f;
}

// Strips beside each leaf (x > 0.52, outside every outline): stem textures, mapped
// onto the petioles (cell 0), climbing stem (cell 1) and aerial roots (cell 2).
constexpr float kStripLu = 0.9333f;  // cell-local u where the strip starts
bool stripAt(float u, float v, int& var, float& su, float& sv) {
    int cx = u >= 0.5f ? 1 : 0, cy = v >= 0.5f ? 1 : 0;
    float lu = u * 2.0f - float(cx), lv = v * 2.0f - float(cy);
    if (lu < kStripLu) return false;
    var = cx + 2 * cy;
    su = (lu - kStripLu) / (1.0f - kStripLu);
    sv = lv;
    return true;
}
vec4 stripColour(int var, float su, float sv, float& h) {
    // su wraps around the tube (tileable), sv runs along it (0 base .. 1 tip)
    float streak = vn(su * 11.0f, sv * 36.0f, 811u + uint32_t(var), 11, 0) * 0.6f + 0.4f * vn(su * 5.0f, sv * 14.0f, 812u + uint32_t(var), 5, 0);
    float blot = fbm(su * 4.0f, sv * 20.0f, 813u + uint32_t(var), 3, 4, 0);
    vec3 c;
    float rough;
    h = 0.5f + 0.3f * (streak - 0.5f);
    if (var == 0) {  // petiole: glossy green, pale papery sheath at the base, paler geniculum
        c = mix3(srgb(40, 72, 30), srgb(56, 90, 38), streak);
        c = c * (0.9f + 0.2f * blot);
        float sheath = 1.0f - sstep(0.08f, 0.14f, sv);
        vec3 sh = mix3(srgb(120, 138, 70), srgb(150, 128, 86), sstep(0.45f, 0.7f, blot));
        c = mix3(c, sh, 0.8f * sheath * sstep(0.2f, 0.6f, std::fabs(su - 0.5f) * 2.0f));
        float gen = std::exp(-((sv - 0.955f) / 0.025f) * ((sv - 0.955f) / 0.025f));
        c = mix3(c, srgb(104, 128, 54), 0.6f * gen);
        rough = 0.36f + 0.1f * blot + 0.2f * sheath;
    } else if (var == 1) {  // climbing stem: olive green with corky brown patches
        c = mix3(srgb(60, 84, 40), srgb(80, 100, 50), streak);
        float cork = sstep(0.55f, 0.72f, blot);
        c = mix3(c, mix3(srgb(112, 94, 66), srgb(140, 120, 88), streak), 0.85f * cork);
        rough = 0.45f + 0.35f * cork;
        h += 0.2f * cork;
    } else {  // aerial root: brown, finely wrinkled, paler growing tip
        c = mix3(srgb(78, 58, 40), srgb(112, 86, 60), streak);
        c = c * (0.85f + 0.3f * blot);
        float tip = sstep(0.88f, 0.98f, sv);
        c = mix3(c, srgb(150, 140, 104), 0.7f * tip);
        rough = 0.7f - 0.15f * tip;
    }
    return vec4(c.x, c.y, c.z, rough);
}

vec4 leafColour(int var, float x, float y, const LeafSample& s) {
    const LeafVar& P = kVar[var];
    uint32_t sd = P.seed;
    vec3 dark = srgb(22, 44, 21), mid = srgb(36, 64, 31), vein = srgb(74, 106, 50), rib = srgb(100, 126, 62);
    if (P.young > 0) {
        dark = srgb(24, 54, 22);
        mid = srgb(38, 74, 30);
        vein = srgb(80, 112, 52);
        rib = srgb(104, 130, 64);
    }
    float mott = fbm(x * 9.0f, y * 9.0f, sd + 40, 4);
    float mott2 = fbm(x * 40.0f, y * 40.0f, sd + 41, 2);
    vec3 c = mix3(dark, mid, clampf(0.25f + 0.9f * (mott - 0.5f) + 0.25f * (mott2 - 0.5f), 0.0f, 1.0f));
    c = mix3(c, mid, 0.35f * (1.0f - sstep(0.0f, 0.12f, s.a)));  // paler along the midrib
    float rough = 0.34f + 0.08f * (mott2 - 0.5f);
    c = mix3(c, vein, 0.07f * s.minor);
    c = mix3(c, vein, 0.38f * s.vein);
    c = mix3(c, rib, 0.70f * s.midrib);
    rough += 0.06f * s.vein + 0.08f * s.midrib;
    // Cut edges and margins: a thin lighter rim (the leaf thickness seen at the edge)
    c = mix3(c, srgb(90, 112, 50), 0.30f * s.margin);
    // Yellowing: interveinal, from the margin inwards, veins stay green longest
    if (P.yellow > 0) {
        float yb = fbm(x * 4.0f, y * 4.0f, sd + 50, 4);
        float amt = sstep(0.50f, 0.78f, yb * 0.8f + (0.22f - std::min(s.outline, 0.22f)) * 1.6f + 0.25f * (0.45f - y));
        amt *= 1.0f - 0.7f * std::max(s.vein, s.midrib);
        amt *= sstep(0.03f, 0.10f, s.a);  // stays green along the midrib
        vec3 yel = mix3(srgb(150, 146, 50), srgb(178, 164, 70), fbm(x * 20.0f, y * 20.0f, sd + 51, 3));
        c = mix3(c, mix3(c, srgb(66, 94, 34), 0.7f), 0.8f * P.yellow);  // the whole leaf has lost colour
        c = mix3(c, yel, amt * P.yellow);
        rough += 0.12f * amt;
    }
    // Scorched (dry, brown) spots on the margin, a few per leaf
    if (P.scorch > 0) {
        float ang = std::atan2(x, y - 0.42f);
        float spot = vn(ang * 5.0f, 3.0f, sd + 60);
        float reach = (spot - (1.0f - 0.32f * P.scorch)) * 0.10f;
        float ed = s.outline + 0.006f * (fbm(x * 50.0f, y * 50.0f, sd + 62, 2) - 0.5f);
        float dry = 1.0f - sstep(reach - 0.006f, reach + 0.004f, ed);
        if (reach > 0) {
            vec3 brown = mix3(srgb(112, 78, 44), srgb(160, 128, 82), fbm(x * 30.0f, y * 30.0f, sd + 61, 3));
            float halo = 1.0f - sstep(reach, reach + 0.025f, ed);
            c = mix3(c, srgb(150, 140, 60), 0.5f * halo * (1.0f - dry));
            c = mix3(c, brown, dry);
            rough = lerpf(rough, 0.75f, dry);
        }
    }
    // A faint film of dust on the blade, patchy
    float dust = sstep(0.55f, 0.85f, fbm(x * 6.0f, y * 6.0f, sd + 70, 3));
    c = mix3(c, srgb(128, 128, 116), 0.05f * dust);
    rough += 0.12f * dust;
    return vec4(c.x, c.y, c.z, clampf(rough, 0.2f, 0.9f));
}

// ---- pot / soil / bark / coir atlas (4 regions of 512 x 512) --------------------
// A (u<.5, v<.5): pot glaze (u tileable). B (u>.5, v<.5): soil. C (u<.5, v>.5): pine bark.
// D (u>.5, v>.5): coir pole fibre (tileable in both).
constexpr float kPotProfileLen = 0.57f;  // m of profile mapped to region A's height
constexpr float kGlazeStart = 0.160f;    // m of profile from the underside centre to the glaze line (~25 mm up)

vec4 potRegion(float lu, float lv, float& h) {
    float arc = lv * kPotProfileLen;  // metres along the profile from the underside centre
    // glaze line, wavy, with a thicker bead at the edge
    float line = kGlazeStart + 0.004f * (fbm(lu * 24.0f, 0.5f, 201, 3, 24) - 0.5f) * 2.0f;
    float glaze = sstep(line - 0.0008f, line + 0.0008f, arc);
    float bead = std::exp(-((arc - line - 0.0012f) / 0.0012f) * ((arc - line - 0.0012f) / 0.0012f));
    // raw stoneware foot: toasted, gritty
    float g1 = fbm(lu * 220.0f, lv * 220.0f, 202, 2, 220, 0);
    vec3 clay = mix3(srgb(150, 112, 82), srgb(122, 88, 62), g1);
    clay = clay * (0.9f + 0.2f * fbm(lu * 30.0f, lv * 30.0f, 203, 3, 30, 0));
    // oatmeal satin glaze with iron speckle and thickness variation
    float thick = fbm(lu * 12.0f, lv * 14.0f, 204, 4, 12, 0);
    vec3 gz = mix3(srgb(214, 202, 180), srgb(196, 180, 154), thick);
    // the glaze breaks (thins) over the rim and shows a toasty edge
    float rimBreak = std::exp(-((arc - 0.478f) / 0.008f) * ((arc - 0.478f) / 0.008f));
    gz = mix3(gz, srgb(170, 132, 96), 0.55f * rimBreak);
    gz = mix3(gz, srgb(176, 158, 130), 0.5f * bead);
    float sp1 = sstep(0.86f, 0.93f, vn(lu * 150.0f, lv * 160.0f, 205, 150, 0));
    float sp2 = sstep(0.90f, 0.96f, vn(lu * 70.0f, lv * 75.0f, 206, 70, 0));
    float speck = std::max(sp1, sp2 * 0.9f);
    gz = mix3(gz, srgb(92, 62, 42), 0.8f * speck);
    float pin = sstep(0.93f, 0.97f, vn(lu * 120.0f, lv * 130.0f, 207, 120, 0));
    vec3 c = mix3(clay, gz, glaze);
    float rough = lerpf(0.82f, 0.48f + 0.10f * thick, glaze) + 0.08f * speck;
    // throwing ridges: irregular, low (1D noise along the profile)
    float ridge = fbm(lv * 60.0f, 0.3f, 208, 3);
    h = 0.5f + 0.35f * (ridge - 0.5f) + 0.35f * bead * glaze - 0.25f * pin * glaze + 0.06f * (g1 - 0.5f) * (1 - glaze);
    // a little dust settles on the shoulder; scuffs on the foot
    float dust = sstep(0.55f, 0.8f, fbm(lu * 18.0f, lv * 18.0f, 209, 3, 18, 0)) * std::exp(-((arc - 0.47f) / 0.02f) * ((arc - 0.47f) / 0.02f));
    c = mix3(c, srgb(170, 166, 156), 0.25f * dust);
    rough += 0.2f * dust;
    return vec4(c.x, c.y, c.z, clampf(rough, 0.3f, 0.95f));
}

vec4 soilRegion(float lu, float lv, float& h) {
    float base = fbm(lu * 40.0f, lv * 40.0f, 301, 4);
    vec3 c = mix3(srgb(38, 27, 19), srgb(62, 45, 31), base);
    float lump = fbm(lu * 90.0f, lv * 90.0f, 302, 3);
    c = c * (0.75f + 0.5f * lump);
    h = 0.5f + 0.4f * (lump - 0.5f) + 0.2f * (base - 0.5f);
    float rough = 0.92f;
    // coir fibres / peat bits: elongated lighter brown flecks
    float fw = 5.0f * fbm(lu * 10.0f, lv * 10.0f, 303, 2);
    float fib = std::max(sstep(0.80f, 0.88f, vn(lu * 45.0f + fw, lv * 110.0f, 304)), sstep(0.80f, 0.88f, vn(lu * 110.0f, lv * 45.0f + fw, 309)));
    fib *= sstep(0.4f, 0.6f, vn(lu * 12.0f, lv * 12.0f, 310));
    c = mix3(c, srgb(96, 70, 48), 0.6f * fib);
    // perlite: white irregular grains (3-6 texels)
    float pr = vn(lu * 110.0f, lv * 110.0f, 305) * 0.75f + 0.25f * vn(lu * 260.0f, lv * 260.0f, 306);
    float perl = sstep(0.79f, 0.83f, pr);
    c = mix3(c, srgb(212, 208, 198), perl);
    h += 0.4f * perl;
    rough = lerpf(rough, 0.75f, perl);
    // a few dry pale patches on top
    float dry = sstep(0.6f, 0.75f, fbm(lu * 6.0f, lv * 6.0f, 307, 3));
    c = c * (1.0f + 0.25f * dry);
    return vec4(c.x, c.y, c.z, rough);
}

vec4 barkRegion(float lu, float lv, float& h) {
    // Pine bark: layered plates with dark fissures, reddish brown, flaky lighter edges
    float wx = lu * 10.0f + 1.5f * fbm(lu * 6.0f, lv * 6.0f, 401, 3);
    float wy = lv * 10.0f + 1.5f * fbm(lu * 6.0f + 9.0f, lv * 6.0f, 402, 3);
    float plates = fbm(wx, wy, 403, 4);
    float fiss = 1.0f - sstep(0.02f, 0.10f, std::fabs(plates - 0.5f));
    float layers = fbm(lu * 30.0f, lv * 70.0f, 404, 3);
    vec3 c = mix3(srgb(76, 54, 42), srgb(108, 82, 64), layers);
    c = mix3(c, srgb(40, 27, 20), 0.85f * fiss);
    float fleck = sstep(0.75f, 0.85f, fbm(lu * 50.0f, lv * 50.0f, 405, 2));
    c = mix3(c, srgb(150, 128, 106), 0.45f * fleck);  // grey weathered outer bark
    h = 0.6f + 0.25f * (layers - 0.5f) - 0.5f * fiss;
    return vec4(c.x, c.y, c.z, 0.82f + 0.1f * fiss);
}

vec4 coirRegion(float lu, float lv, float& h) {
    // Fibres along the pole (v), slightly wavy, in bundles; tileable in u and v.
    float warp = fbm(lu * 6.0f, lv * 4.0f, 501, 3, 6, 4);
    float f1 = vn(lu * 110.0f + warp * 9.0f, lv * 6.0f, 502, 110, 6);
    float f2 = vn(lu * 70.0f + warp * 6.0f + 0.37f, lv * 10.0f, 503, 70, 10);
    float fibres = 0.6f * f1 + 0.4f * f2;
    // crossing wrap fibres (circumferential), sparse
    float wrapF = sstep(0.80f, 0.9f, vn(lu * 5.0f, lv * 90.0f + warp * 5.0f, 504, 5, 90));
    float tone = fbm(lu * 8.0f, lv * 8.0f, 505, 3, 8, 8);
    vec3 c = mix3(srgb(96, 72, 50), srgb(152, 120, 86), sstep(0.25f, 0.8f, fibres));
    c = c * (0.8f + 0.4f * tone);
    c = mix3(c, srgb(146, 116, 82), 0.6f * wrapF);
    float gap = 1.0f - sstep(0.18f, 0.35f, fibres);
    c = mix3(c, srgb(40, 28, 20), 0.6f * gap);
    h = 0.3f + 0.6f * fibres + 0.3f * wrapF;
    return vec4(c.x, c.y, c.z, 0.9f);
}

// Coarse agglomerated cork (coaster), carved out of the bark quadrant at lu, lv >= 0.72
// (bark chips never sample there). cu, cv in 0..1 across the coaster disc.
vec4 corkRegion(float cu, float cv, float& h) {
    float w = 0.6f * fbm(cu * 9.0f, cv * 9.0f, 611, 2);
    float g1 = vn(cu * 28.0f + w, cv * 28.0f - w, 612);          // granules ~5 texels
    float g2 = vn(cu * 13.0f - w, cv * 13.0f + w, 613);
    float gran = 0.6f * g1 + 0.4f * g2;
    float pit = 1.0f - sstep(0.12f, 0.22f, gran);                // dark voids between granules
    float tone = fbm(cu * 4.0f, cv * 4.0f, 614, 3);
    vec3 c = mix3(srgb(112, 80, 54), srgb(156, 118, 82), sstep(0.3f, 0.8f, gran));
    c = c * (0.88f + 0.24f * tone);
    c = mix3(c, srgb(70, 48, 32), 0.55f * pit);
    // a pale ring where the wet pot foot has stood (water stain, slightly smoother)
    float r = std::hypot(cu - 0.5f, cv - 0.5f) * 2.0f;
    float ring = sstep(0.70f, 0.76f, r) * (1.0f - sstep(0.80f, 0.86f, r)) * (0.6f + 0.4f * tone);
    c = mix3(c, srgb(92, 66, 46), 0.5f * ring);
    h = 0.35f + 0.5f * gran - 0.35f * pit;
    return vec4(c.x, c.y, c.z, 0.86f + 0.08f * pit - 0.08f * ring);
}

vec4 potAtlas(float u, float v, float& h) {
    bool right = u >= 0.5f, top = v >= 0.5f;
    float lu = u * 2.0f - (right ? 1.0f : 0.0f), lv = v * 2.0f - (top ? 1.0f : 0.0f);
    if (!right && !top) return potRegion(lu, lv, h);
    if (right && !top) return soilRegion(lu, lv, h);
    if (!right && top) {
        if (lu >= 0.72f && lv >= 0.72f) return corkRegion((lu - 0.72f) / 0.28f, (lv - 0.72f) / 0.28f, h);
        return barkRegion(lu, lv, h);
    }
    return coirRegion(lu, lv, h);
}

// ---- geometry helpers ---------------------------------------------------------------
vec3 bez(vec3 p0, vec3 p1, vec3 p2, vec3 p3, float t) {
    float s = 1 - t;
    return p0 * (s * s * s) + p1 * (3 * s * s * t) + p2 * (3 * s * t * t) + p3 * (t * t * t);
}

// Tapered tube along a polyline with per-point radius. uvFn(around 0..1, arc length m).
void sweep(MeshBuilder& b, const std::vector<vec3>& path, const std::vector<float>& rad, int seg, bool capStart, bool capEnd,
           const std::function<vec2(float, float)>& uvFn = nullptr) {
    size_t n = path.size();
    if (n < 2) return;
    std::vector<vec3> tang(n);
    for (size_t i = 0; i < n; ++i) {
        vec3 a = path[i > 0 ? i - 1 : i], c = path[i + 1 < n ? i + 1 : i];
        tang[i] = normalize(c - a);
    }
    vec3 ref = std::fabs(tang[0].y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 nrm = normalize(cross(cross(tang[0], ref), tang[0]));
    uint32_t b0 = uint32_t(b.vertices.size());
    float len = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i > 0) {
            nrm = normalize(nrm - tang[i] * dot(nrm, tang[i]));
            len += length(path[i] - path[i - 1]);
        }
        vec3 bin = cross(tang[i], nrm);
        for (int k = 0; k <= seg; ++k) {
            float an = 2 * kPi * float(k) / float(seg);
            vec3 d = nrm * std::cos(an) + bin * std::sin(an);
            vec3 p = path[i] + d * rad[i];
            vec2 uv = uvFn ? uvFn(float(k) / float(seg), len) : vec2(float(k) / float(seg) * 2 * kPi * rad[i], len);
            b.vertices.push_back({p.x, p.y, p.z, d.x, d.y, d.z, uv.x, uv.y});
        }
    }
    uint32_t ring = uint32_t(seg + 1);
    for (uint32_t i = 0; i + 1 < n; ++i)
        for (uint32_t k = 0; k < uint32_t(seg); ++k) {
            uint32_t a = b0 + i * ring + k, bb = a + 1, c = a + ring, d = c + 1;
            b.indices.insert(b.indices.end(), {a, bb, c, bb, d, c});
        }
    for (int end = 0; end < 2; ++end) {
        if ((end == 0 && !capStart) || (end == 1 && !capEnd)) continue;
        size_t i = end ? n - 1 : 0;
        vec3 nn = end ? tang[i] : tang[i] * -1.0f;
        uint32_t c0 = uint32_t(b.vertices.size());
        vec2 cuv = uvFn ? uvFn(0.5f, end ? len : 0.0f) : vec2(0, 0);
        b.vertices.push_back({path[i].x + nn.x * rad[i] * 0.3f, path[i].y + nn.y * rad[i] * 0.3f, path[i].z + nn.z * rad[i] * 0.3f, nn.x, nn.y, nn.z,
                              cuv.x, cuv.y});
        uint32_t rs = b0 + uint32_t(i) * ring;
        for (int k = 0; k <= seg; ++k) {
            const Vertex v = b.vertices[rs + k];
            vec3 dn = normalize(vec3(v.nx, v.ny, v.nz) * 0.5f + nn);
            b.vertices.push_back({v.px, v.py, v.pz, dn.x, dn.y, dn.z, v.u, v.v});
        }
        for (uint32_t k = 0; k < uint32_t(seg); ++k) {
            if (end) b.indices.insert(b.indices.end(), {c0, c0 + 1 + k, c0 + 2 + k});
            else b.indices.insert(b.indices.end(), {c0, c0 + 2 + k, c0 + 1 + k});
        }
    }
}

// Revolved surface in halves so the texture region (u in [u0, u0 + 0.5]) maps to each
// half; v = arc length along the profile / profileLen * vSpan + v0.
void revolveHalves(MeshBuilder& b, const std::vector<vec2>& prof, int segHalf, float u0, float v0, float vSpan, float profileLen) {
    size_t np = prof.size();
    std::vector<vec2> pn(np);
    std::vector<float> arc(np, 0.0f);
    for (size_t i = 0; i < np; ++i) {
        vec2 a = prof[i > 0 ? i - 1 : i], c = prof[i + 1 < np ? i + 1 : i];
        float dr = c.x - a.x, dh = c.y - a.y, l = std::sqrt(dr * dr + dh * dh);
        pn[i] = l > 0 ? vec2{dh / l, -dr / l} : vec2{1, 0};
        if (i > 0) arc[i] = arc[i - 1] + length(vec3(prof[i].x - prof[i - 1].x, prof[i].y - prof[i - 1].y, 0));
    }
    for (int half = 0; half < 2; ++half) {
        uint32_t b0 = uint32_t(b.vertices.size());
        uint32_t ring = uint32_t(segHalf + 1);
        for (size_t i = 0; i < np; ++i)
            for (int k = 0; k <= segHalf; ++k) {
                float ph = kPi * (float(half) + float(k) / float(segHalf));
                float c = std::cos(ph), s = std::sin(ph);
                vec3 p(prof[i].x * c, prof[i].y, prof[i].x * s);
                vec3 n = normalize(vec3(pn[i].x * c, pn[i].y, pn[i].x * s));
                b.vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, u0 + 0.5f * float(k) / float(segHalf), v0 + vSpan * arc[i] / profileLen});
            }
        for (uint32_t i = 0; i + 1 < np; ++i)
            for (uint32_t k = 0; k < uint32_t(segHalf); ++k) {
                uint32_t a = b0 + i * ring + k, bb = a + 1, c = a + ring, d = c + 1;
                b.indices.insert(b.indices.end(), {a, c, bb, bb, c, d});
            }
    }
}

// Adds a rounded corner (quarter arc) to a profile: from the current direction into the
// corner point `c`, radius r, between incoming direction din and outgoing dout.
void arcCorner(std::vector<vec2>& p, vec2 c, vec2 din, vec2 dout, float r, int n) {
    vec2 a{c.x - din.x * r, c.y - din.y * r}, e{c.x + dout.x * r, c.y + dout.y * r};
    for (int i = 0; i <= n; ++i) {
        float t = float(i) / float(n);
        // quadratic Bezier through the corner: smooth and close to a circular arc
        float s = 1 - t;
        p.push_back({a.x * s * s + c.x * 2 * s * t + e.x * t * t, a.y * s * s + c.y * 2 * s * t + e.y * t * t});
    }
}

struct LeafDef {
    int stem;       // 0 climbing stem, 1 left basal, 2 right basal
    float nodeY;    // m
    float az;       // deg, 0 = +Z
    float pet;      // petiole length m
    float e0, e1;   // petiole elevation at base / at the blade (deg)
    float L;        // blade length m
    float pitch;    // blade tilt below horizontal (deg)
    float roll;     // deg
    int var;        // atlas cell
    float arch, fold, droop;
};

}  // namespace

D3_MODEL(floor_plant, "Monstera on a coir pole in a speckled stoneware planter", 1.05f, 1.45f, 0.90f) {
    using namespace showcase;
    // ---------------- textures ----------------
    std::vector<LeafSample> field(size_t(kTex) * kTex);
    for (int j = 0; j < kTex; ++j)
        for (int i = 0; i < kTex; ++i) {
            int var;
            float x, y;
            atlasToLeaf((float(i) + 0.5f) / kTex, (float(j) + 0.5f) / kTex, var, x, y);
            field[size_t(j) * kTex + i] = leafField(var, x, y);
        }
    auto at = [&](float u, float v) -> const LeafSample& {
        int i = std::min(kTex - 1, int(u * kTex)), j = std::min(kTex - 1, int(v * kTex));
        return field[size_t(j) * kTex + i];
    };
    int leafTex = m.texture(
        "floor_plant/leaf",
        [&](float u, float v) {
            int var;
            float x, y, su, sv, hh;
            if (stripAt(u, v, var, su, sv)) return stripColour(var, su, sv, hh);
            atlasToLeaf(u, v, var, x, y);
            return leafColour(var, x, y, at(u, v));
        },
        [&](float u, float v) {
            int sv0;
            float su, sv, hh;
            if (stripAt(u, v, sv0, su, sv)) {
                stripColour(sv0, su, sv, hh);
                return hh;
            }
            const LeafSample& s = at(u, v);
            float hgt = 0.5f + 0.10f * (s.bulge - 0.5f) - 0.30f * s.vein - 0.10f * s.minor - 0.22f * s.midrib + 0.10f * s.margin;
            int var;
            float x, y;
            atlasToLeaf(u, v, var, x, y);
            return hgt + 0.03f * (fbm(x * 60.0f, y * 60.0f, 77, 2) - 0.5f);
        },
        0.14f, [&](float u, float v) {
            int sv0;
            float su, sv;
            return stripAt(u, v, sv0, su, sv) ? 0.0f : at(u, v).opacity;
        });
    field.clear();
    field.shrink_to_fit();
    int potTex = m.texture(
        "floor_plant/pot", [](float u, float v) { float h; return potAtlas(u, v, h); },
        [](float u, float v) { float h; potAtlas(u, v, h); return h; }, 0.35f);

    Material mt;
    mt.name = "floor_plant/leaf_top";
    mt.albedo = vec3(1.0f);
    mt.albedoTexture = leafTex;
    mt.normalTexture = leafTex;
    mt.alphaMask = true;
    mt.transmission = 0.3f;
    uint32_t leafTop = m.material(mt);
    Material mb = mt;
    mb.name = "floor_plant/leaf_under";
    mb.albedo = vec3(2.0f, 1.7f, 1.8f);
    uint32_t leafUnder = m.material(mb);

    Material ms;
    ms.name = "floor_plant/stem";
    ms.albedo = vec3(1.0f);
    ms.albedoTexture = leafTex;
    ms.normalTexture = leafTex;
    uint32_t stemM = m.material(ms);
    Material mr = ms;
    mr.name = "floor_plant/root";
    mr.albedo = vec3(1.08f, 0.94f, 0.82f);
    uint32_t rootM = m.material(mr);
    // UV into a strip: cell (0 petiole, 1 stem, 2 root), around 0..1, along 0..1
    auto stripUV = [](int cell, float around, float along) {
        float cx = float(cell & 1), cy = float(cell >> 1);
        return vec2(0.5f * cx + 0.5f * (kStripLu + (1.0f - kStripLu) * clampf(around, 0.002f, 0.998f)),
                    0.5f * cy + 0.5f * clampf(along, 0.004f, 0.996f));
    };
    Material mtw;
    mtw.name = "floor_plant/twine";
    mtw.albedo = srgb(168, 140, 98);
    mtw.roughness = 0.92f;
    uint32_t twineM = m.material(mtw);
    Material mp;
    mp.name = "floor_plant/pot";
    mp.albedo = vec3(1.0f);
    mp.albedoTexture = potTex;
    mp.normalTexture = potTex;
    uint32_t potM = m.material(mp);
    Material msoil = mp;
    msoil.name = "floor_plant/soil";
    uint32_t soilM = m.material(msoil);

    // ---------------- pot ----------------
    std::vector<vec2> prof;
    prof.push_back({0.0f, 0.007f});
    prof.push_back({0.06f, 0.007f});
    arcCorner(prof, {0.116f, 0.007f}, {1, 0}, {0.6f, -0.8f}, 0.003f, 2);
    arcCorner(prof, {0.121f, 0.0f}, {0.6f, -0.8f}, {1, 0}, 0.002f, 2);
    arcCorner(prof, {0.131f, 0.0f}, {1, 0}, {0.3f, 0.954f}, 0.003f, 3);
    // body: belly then shoulder (smooth curve)
    for (int i = 1; i <= 14; ++i) {
        float t = float(i) / 14.0f;
        float y = 0.012f + t * 0.300f;
        float r = 0.134f + 0.043f * std::sin(t * kPi * 0.62f) - 0.006f * t * t;
        prof.push_back({r, y});
    }
    // rolled rim
    prof.push_back({0.1745f, 0.318f});
    arcCorner(prof, {0.178f, 0.335f}, {0.2f, 0.98f}, {-1, 0}, 0.006f, 4);
    arcCorner(prof, {0.160f, 0.335f}, {-1, 0}, {0, -1}, 0.004f, 3);
    prof.push_back({0.1595f, 0.318f});
    prof.push_back({0.157f, 0.295f});
    prof.push_back({0.154f, 0.270f});
    revolveHalves(m.b, prof, 28, 0.0f, 0.0f, 0.5f, kPotProfileLen);
    for (Vertex& v : m.b.vertices) {
        float a = std::atan2(v.pz, v.px);
        float k = 1.0f + 0.006f * std::sin(2.0f * a + 0.7f) * sstep(0.02f, 0.3f, v.py) + 0.003f * std::sin(3.0f * a + 2.0f);
        v.px *= k;
        v.pz *= k;
        v.py += 0.0015f * std::sin(a + 1.3f) * sstep(0.25f, 0.33f, v.py);  // rim not quite level
    }
    m.emit(potM);

    // ---------------- soil ----------------
    const float soilY = 0.292f, soilR = 0.1585f;
    auto soilH = [&](float x, float z) {
        float rr = std::sqrt(x * x + z * z) / soilR;
        return soilY + 0.010f * (1.0f - rr * rr) + 0.006f * (fbm(x * 18.0f + 3.0f, z * 18.0f, 901, 3) - 0.5f);
    };
    m.b.sheet(24, 24, [&](float s, float t) {
        float u = t * 2 - 1, v = s * 2 - 1;
        float x = u * std::sqrt(std::max(0.0f, 1.0f - v * v * 0.5f)) * soilR;
        float z = v * std::sqrt(std::max(0.0f, 1.0f - u * u * 0.5f)) * soilR;
        return vec3(x, soilH(x, z), z);
    });
    for (Vertex& v : m.b.vertices) {
        v.u = 0.5f + 0.5f * (0.5f + v.px / (2.0f * 0.17f));
        v.v = 0.5f * (0.5f + v.pz / (2.0f * 0.17f));
    }
    m.emit(soilM);

    // ---------------- pole (coir) ----------------
    const vec3 poleBase(0.0f, 0.24f, -0.065f);
    const float poleH = 0.93f, poleR = 0.023f;
    const vec3 poleDir = normalize(vec3(0.01f, 1.0f, -0.035f));
    {
        const float segLen = 2 * kPi * poleR;  // isotropic mapping of region D
        int nSeg = int(std::ceil(poleH / segLen));
        for (int sgi = 0; sgi < nSeg; ++sgi) {
            float l0 = float(sgi) * segLen, l1 = std::min(poleH, l0 + segLen);
            std::vector<vec3> pth;
            std::vector<float> rr;
            for (int i = 0; i <= 2; ++i) {
                float l = lerpf(l0, l1, float(i) / 2.0f);
                pth.push_back(poleBase + poleDir * l);
                rr.push_back(poleR * (1.0f + 0.04f * (vn(l * 30.0f, 0.5f, 600) - 0.5f)));
            }
            bool last = sgi == nSeg - 1;
            sweep(m.b, pth, rr, 16, false, last, [&](float a, float l) { return vec2(0.5f + 0.5f * a, 0.5f + 0.5f * clampf(l / segLen, 0.0f, 1.0f)); });
        }
        m.emit(potM);
    }
    auto poleAt = [&](float y) { return poleBase + poleDir * ((y - poleBase.y) / poleDir.y); };

    // ---------------- stems ----------------
    // Climbing stem (0) along the front of the pole, two short basal stems (1, 2).
    auto stemPoint = [&](int stem, float y) -> vec3 {
        if (stem == 0) {
            vec3 c = poleAt(y);
            float ang = (25.0f - 70.0f * (y - 0.3f)) * kDegToRad;  // slow spiral around the pole
            float off = poleR + 0.012f;
            return c + vec3(std::sin(ang) * off, 0, std::cos(ang) * off);
        }
        float sx = stem == 1 ? -1.0f : 1.0f;
        float t = clampf((y - 0.27f) / 0.11f, 0.0f, 1.0f);
        return vec3(sx * (0.070f + 0.035f * t * t), y, 0.040f + 0.03f * t * t);
    };
    const float stemTop[3] = {1.07f, 0.375f, 0.385f};
    MeshBuilder green, brown, twine;
    // node positions of the climbing stem (leaf nodes + older bare nodes)
    std::vector<float> nodes = {0.36f, 0.41f, 0.46f, 0.52f, 0.58f, 0.64f, 0.71f, 0.78f, 0.82f, 0.86f, 0.91f, 0.95f, 1.00f, 1.04f};
    for (int st = 0; st < 3; ++st) {
        std::vector<vec3> pth;
        std::vector<float> rr;
        int n = st == 0 ? 56 : 8;
        float y0 = 0.27f;
        for (int i = 0; i <= n; ++i) {
            float y = lerpf(y0, stemTop[st], float(i) / float(n));
            pth.push_back(stemPoint(st, y));
            float r = st == 0 ? lerpf(0.0125f, 0.0085f, (y - y0) / (stemTop[0] - y0)) : lerpf(0.0155f, 0.0125f, float(i) / float(n));
            if (st == 0)
                for (float nd : nodes) r *= 1.0f + 0.16f * std::exp(-((y - nd) / 0.006f) * ((y - nd) / 0.006f));
            else
                for (float nd : {0.315f, 0.35f}) r *= 1.0f + 0.12f * std::exp(-((y - nd) / 0.005f) * ((y - nd) / 0.005f));
            rr.push_back(r);
        }
        sweep(green, pth, rr, 12, false, true, [&](float a, float l) { return stripUV(1, a, l / 0.9f); });
    }
    // the lower part of the climbing stem is older, corky and brown
    {
        std::vector<vec3> pth;
        std::vector<float> rr;
        for (int i = 0; i <= 10; ++i) {
            float y = lerpf(0.27f, 0.40f, float(i) / 10.0f);
            pth.push_back(stemPoint(0, y));
            rr.push_back(0.0131f * (1.0f + 0.16f * std::exp(-((y - 0.36f) / 0.006f) * ((y - 0.36f) / 0.006f))));
        }
        sweep(brown, pth, rr, 12, false, false, [&](float a, float l) { return stripUV(1, a, l / 0.9f); });
    }
    // new leaf, still rolled, at the stem tip
    {
        vec3 tip = stemPoint(0, stemTop[0]);
        std::vector<vec3> pth;
        std::vector<float> rr;
        for (int i = 0; i <= 10; ++i) {
            float t = float(i) / 10.0f;
            pth.push_back(tip + vec3(0.012f * t * t, 0.13f * t, 0.025f * t * t));
            rr.push_back(lerpf(0.0068f, 0.0012f, std::pow(t, 1.4f)));
        }
        sweep(green, pth, rr, 10, false, true, [&](float a, float l) { return stripUV(0, a, 0.3f + 0.6f * l / 0.135f); });
    }

    // ---------------- leaves ----------------
    const LeafDef leaves[] = {
        // stem nodeY   az    pet   e0  e1   L     pitch roll var arch  fold  droop
        {1, 0.365f, -60.0f, 0.27f, 50, 24, 0.34f, 26, -10, 2, 0.22f, 0.10f, 0.34f},
        {2, 0.375f, 44.0f, 0.28f, 55, 30, 0.38f, 28, 8, 0, 0.24f, 0.12f, 0.34f},
        {1, 0.372f, -20.0f, 0.34f, 60, 30, 0.40f, 38, 6, 3, 0.34f, 0.06f, 0.42f},
        {2, 0.383f, 15.0f, 0.38f, 66, 40, 0.44f, 24, -5, 0, 0.26f, 0.14f, 0.36f},
        {0, 0.52f, -48.0f, 0.34f, 64, 40, 0.44f, 18, 7, 1, 0.24f, 0.14f, 0.34f},
        {0, 0.58f, -14.0f, 0.30f, 64, 42, 0.42f, 24, 4, 0, 0.26f, 0.12f, 0.34f},
        {0, 0.64f, 40.0f, 0.32f, 66, 42, 0.46f, 18, -6, 0, 0.26f, 0.14f, 0.34f},
        {0, 0.71f, -128.0f, 0.24f, 66, 44, 0.36f, 18, 0, 2, 0.22f, 0.12f, 0.30f},
        {0, 0.78f, 132.0f, 0.26f, 68, 46, 0.38f, 20, 5, 1, 0.22f, 0.12f, 0.30f},
        {0, 0.82f, 30.0f, 0.30f, 70, 46, 0.44f, 14, -4, 1, 0.24f, 0.14f, 0.32f},
        {0, 0.86f, -6.0f, 0.36f, 72, 46, 0.48f, 12, -3, 0, 0.26f, 0.14f, 0.32f},
        {0, 0.95f, -165.0f, 0.30f, 70, 48, 0.42f, 14, 8, 1, 0.22f, 0.14f, 0.30f},
        {0, 0.91f, 96.0f, 0.28f, 70, 46, 0.40f, 16, -4, 2, 0.24f, 0.12f, 0.32f},
        {0, 1.00f, 62.0f, 0.31f, 74, 52, 0.44f, 6, -6, 0, 0.22f, 0.14f, 0.30f},
        {0, 1.04f, 14.0f, 0.32f, 80, 64, 0.38f, -14, 0, 1, 0.16f, 0.18f, 0.20f},
    };
    MeshBuilder top, under;
    int li = 0;
    for (const LeafDef& L : leaves) {
        ++li;
        float az = L.az * kDegToRad;
        vec3 h(std::sin(az), 0, std::cos(az)), sh(std::cos(az), 0, -std::sin(az));
        vec3 Y(0, 1, 0);
        vec3 node = stemPoint(L.stem, L.nodeY);
        if (L.stem == 0) node = node + h * 0.006f;
        float e0 = float(L.e0) * kDegToRad, e1 = float(L.e1) * kDegToRad, em = 0.5f * (e0 + e1);
        vec3 d0 = h * std::cos(e0) + Y * std::sin(e0), d1 = h * std::cos(e1) + Y * std::sin(e1);
        float wob = (m.rng.uniform() - 0.5f) * 0.08f;
        vec3 P3 = node + (h * std::cos(em) + Y * std::sin(em)) * (L.pet * 0.94f) + sh * (L.pet * wob);
        vec3 P1 = node + d0 * (L.pet * 0.38f), P2 = P3 - d1 * (L.pet * 0.36f);
        {
            std::vector<vec3> pth;
            std::vector<float> rr;
            float rs = 0.65f + 0.75f * L.L;
            for (int i = 0; i <= 12; ++i) {
                float t = float(i) / 12.0f;
                pth.push_back(bez(node, P1, P2, P3, t));
                float r = lerpf(0.0072f, 0.0050f, t) * rs;
                r += 0.0030f * (1.0f - sstep(0.0f, 0.12f, t));                              // sheath at the node
                r += 0.0016f * std::exp(-((t - 0.95f) / 0.035f) * ((t - 0.95f) / 0.035f));  // geniculum
                rr.push_back(r);
            }
            float tot = 0;
            for (size_t i = 1; i < pth.size(); ++i) tot += length(pth[i] - pth[i - 1]);
            sweep(green, pth, rr, 8, true, false, [&](float a, float l) { return stripUV(0, a, l / tot); });
        }
        // blade frame
        float pitch = (float(L.pitch) + (m.rng.uniform() - 0.5f) * 10.0f) * kDegToRad;
        float roll = (float(L.roll) + (m.rng.uniform() - 0.5f) * 12.0f) * kDegToRad;
        float asym = (m.rng.uniform() - 0.5f) * 0.10f;  // one half hangs lower than the other
        vec3 fwd = h * std::cos(pitch) - Y * std::sin(pitch);
        vec3 ex = normalize(cross(fwd, Y));
        vec3 ez = cross(ex, fwd);
        vec3 exr = ex * std::cos(roll) + ez * std::sin(roll), ezr = ez * std::cos(roll) - ex * std::sin(roll);
        vec3 origin = P3 - fwd * (0.035f * L.L) + ezr * 0.003f;
        float twist = (m.rng.uniform() - 0.5f) * 0.25f;
        uint32_t sd = 1000u + uint32_t(li) * 17u;
        int cx = L.var & 1, cy = L.var >> 1;
        int nu = L.L > 0.37f ? 18 : 16, nv = L.L > 0.37f ? 22 : 18;
        size_t v0 = top.vertices.size();
        auto leafPt = [&](float x, float y) {
            float yy = std::max(y, 0.0f);
            float z = L.fold * std::sqrt(x * x + 0.0006f) - L.droop * x * x - L.arch * yy * yy + twist * x * yy;
            z += 0.018f * (fbm(x * 3.0f + 5.0f, y * 3.0f, sd, 3) - 0.5f);
            z += 0.09f * (vn(y * 9.0f, x < 0 ? 0.0f : 7.0f, sd + 1) - 0.5f) * x * x * 4.0f;  // segments droop individually
            z += 0.06f * sstep(0.02f, -0.12f, y) * std::fabs(x);                         // basal lobes lift
            z += asym * x * std::fabs(x) * 2.0f;                                          // lopsided droop
            z += 0.012f * std::sin(y * 23.0f + x * 4.0f + float(li)) * sstep(0.18f, 0.5f, std::fabs(x));  // wavy margin
            return origin + exr * (x * L.L) + fwd * (y * L.L) + ezr * (z * L.L);
        };
        top.sheet(nu, nv, [&](float s, float t) { return leafPt((s - 0.5f) * 1.2f, -0.2f + t * 1.2f); });
        // midrib: a rounded rib, mostly bulging on the underside
        {
            std::vector<vec3> pth;
            std::vector<float> rr;
            for (int i = 0; i <= 10; ++i) {
                float y = lerpf(0.0f, 0.96f, float(i) / 10.0f);
                float r = L.L * (0.0115f * (1.0f - y) + 0.0018f);
                vec3 p = leafPt(0, y);
                vec3 nrm = normalize(cross(leafPt(0.01f, y) - leafPt(-0.01f, y), leafPt(0, y + 0.01f) - leafPt(0, y - 0.01f)));
                pth.push_back(p - nrm * (0.72f * r));
                rr.push_back(r);
            }
            float tot = 0;
            for (size_t i = 1; i < pth.size(); ++i) tot += length(pth[i] - pth[i - 1]);
            sweep(green, pth, rr, 6, false, true, [&](float a, float l) { return stripUV(0, a, 0.2f + 0.7f * l / tot); });
        }
        for (size_t i = v0; i < top.vertices.size(); ++i) {
            size_t k = i - v0;
            int ii = int(k % size_t(nu + 1)), jj = int(k / size_t(nu + 1));
            top.vertices[i].u = 0.5f * float(cx) + 0.5f * float(ii) / float(nu);
            top.vertices[i].v = 0.5f * float(cy) + 0.5f * float(jj) / float(nv);
        }
    }
    // underside layer: 0.5 mm below, flipped
    {
        under.vertices = top.vertices;
        for (Vertex& v : under.vertices) {
            v.px -= v.nx * 0.0005f;
            v.py -= v.ny * 0.0005f;
            v.pz -= v.nz * 0.0005f;
            v.nx = -v.nx;
            v.ny = -v.ny;
            v.nz = -v.nz;
        }
        under.indices.resize(top.indices.size());
        for (size_t i = 0; i + 2 < top.indices.size(); i += 3) {
            under.indices[i] = top.indices[i];
            under.indices[i + 1] = top.indices[i + 2];
            under.indices[i + 2] = top.indices[i + 1];
        }
    }

    // ---------------- aerial roots ----------------
    {
        struct Root { float y, az, out, drop, r; bool soil; };
        const Root roots[] = {
            {0.53f, -35.0f, 0.06f, 0.27f, 0.0058f, true},
            {0.66f, 40.0f, 0.09f, 0.37f, 0.0055f, true},
            {0.76f, -10.0f, 0.10f, 0.12f, 0.0048f, false},
            {0.45f, 70.0f, 0.06f, 0.07f, 0.0045f, false},
            {0.84f, 150.0f, 0.012f, 0.30f, 0.0042f, false},  // clinging to the pole
        };
        for (const Root& rt : roots) {
            float az = rt.az * kDegToRad;
            vec3 h(std::sin(az), 0, std::cos(az));
            vec3 p0 = stemPoint(0, rt.y);
            vec3 p3 = p0 + h * rt.out + vec3(0, -rt.drop, 0);
            if (rt.soil) p3.y = soilY - 0.02f;
            vec3 p1 = p0 + h * (rt.out * 0.55f) + vec3(0, -0.01f, 0);
            vec3 p2 = p3 + vec3(0, std::min(0.16f, rt.drop * 0.6f), 0) - h * 0.005f;
            std::vector<vec3> pth;
            std::vector<float> rr;
            for (int i = 0; i <= 14; ++i) {
                float t = float(i) / 14.0f;
                vec3 p = bez(p0, p1, p2, p3, t);
                float wg = 0.016f * std::sin(t * kPi);
                p = p + vec3(wg * (vn(t * 5.0f, rt.y * 10.0f, 700) - 0.5f), 0, wg * (vn(t * 5.0f, rt.y * 10.0f + 3, 701) - 0.5f));
                pth.push_back(p);
                rr.push_back(rt.r * (rt.soil ? 1.0f : lerpf(1.0f, 0.75f, t)));
            }
            float tot = 0;
            for (size_t i = 1; i < pth.size(); ++i) tot += length(pth[i] - pth[i - 1]);
            sweep(brown, pth, rr, 8, false, !rt.soil, [&](float a, float l) { return stripUV(2, a, (rt.soil ? 0.85f : 1.0f) * l / tot); });
        }
    }

    // ---------------- twine ties (stem to pole) ----------------
    for (float ty : {0.50f, 0.79f}) {
        vec3 pc = poleAt(ty), sc = stemPoint(0, ty);
        vec3 ax = normalize(sc - pc);
        vec3 bx = normalize(cross(vec3(0, 1, 0), ax));
        float half = length(sc - pc) * 0.5f + 0.0125f;
        vec3 mid = (pc + sc) * 0.5f;
        std::vector<vec3> pth;
        std::vector<float> rr;
        for (int i = 0; i <= 28; ++i) {
            float a = 2 * kPi * float(i) / 28.0f;
            float w = poleR + 0.0015f;
            vec3 p = mid + ax * (std::cos(a) * half) + bx * (std::sin(a) * w) + vec3(0, 0.0025f * std::sin(a * 2.0f) + 0.003f * float(i) / 28.0f, 0);
            pth.push_back(p);
            rr.push_back(0.0013f);
        }
        sweep(twine, pth, rr, 5, true, true);
        // knot and two short ends
        vec3 kn = mid + ax * half + vec3(0, 0.003f, 0);
        twine.sphere(kn, 0.0028f, 8, 6);
        for (int e = 0; e < 2; ++e) {
            std::vector<vec3> tail = {kn, kn + ax * 0.008f + vec3(0, -0.006f - 0.004f * float(e), (e ? 0.004f : -0.004f)),
                                      kn + ax * 0.011f + vec3(0, -0.018f - 0.006f * float(e), (e ? 0.006f : -0.005f))};
            sweep(twine, tail, {0.0012f, 0.0011f, 0.0009f}, 6, false, true);
        }
    }

    // ---------------- bark chips on the soil ----------------
    MeshBuilder chips;
    int placed = 0;
    for (int tries = 0; tries < 400 && placed < 34; ++tries) {
        float a = m.rng.uniform() * 2 * kPi, rr = std::sqrt(m.rng.uniform()) * 0.14f;
        float x = std::cos(a) * rr, z = std::sin(a) * rr;
        bool clash = false;
        for (int st = 0; st < 3; ++st) {
            vec3 sp = stemPoint(st, soilY);
            if (std::hypot(x - sp.x, z - sp.z) < 0.022f) clash = true;
        }
        vec3 pp = poleAt(soilY);
        if (std::hypot(x - pp.x, z - pp.z) < 0.032f) clash = true;
        if (clash) continue;
        // pine bark nugget: flat irregular plate (displaced flattened sphere)
        float sx = 0.008f + 0.010f * m.rng.uniform(), sz = 0.006f + 0.006f * m.rng.uniform(), sy = 0.0018f + 0.0014f * m.rng.uniform();
        MeshBuilder c;
        c.sphere({0, 0, 0}, 1.0f, 9, 5);
        float cu = 0.15f + 0.4f * m.rng.uniform(), cv = 0.15f + 0.4f * m.rng.uniform();  // stay clear of the cork patch
        float curl = (m.rng.uniform() < 0.5f ? 1.0f : -1.0f) * (2.0f + 4.0f * m.rng.uniform());
        uint32_t cs = 800u + uint32_t(placed) * 7u;
        for (Vertex& v : c.vertices) {
            float ang = std::atan2(v.pz, v.px);
            float rad = 0.75f + 0.5f * vn(ang * 1.6f + 10.0f, 0.5f, cs);  // irregular outline
            float yy = v.py;
            // flat top and bottom, rounded broken edge
            float flat = std::copysign(std::pow(std::fabs(yy), 0.45f), yy);
            v.px *= sx * rad;
            v.pz *= sz * rad;
            v.py = flat * sy * (0.8f + 0.4f * vn(v.px * 300.0f, v.pz * 300.0f, cs + 1));
            v.py += v.px * v.px * curl;  // chips are curved, not flat boards
            vec3 nn = normalize(vec3(v.nx / (sx * rad), v.ny / sy, v.nz / (sz * rad)));
            v.nx = nn.x;
            v.ny = nn.y;
            v.nz = nn.z;
            v.u = 0.5f * (cu + v.px / 0.12f);
            v.v = 0.5f + 0.5f * (cv + v.pz / 0.12f);
        }
        float y = soilH(x, z) + sy * 0.2f;
        c.transform(translate({x, y, z}) * rotateY(m.rng.uniform() * 2 * kPi) * rotX((m.rng.uniform() - 0.5f) * 30.0f) *
                    rotZ((m.rng.uniform() - 0.5f) * 30.0f));
        chips.append(c);
        ++placed;
    }

    // ---------------- small details (life around the pot) ----------------
    Material mck;
    mck.name = "floor_plant/cork";
    mck.albedo = vec3(1.0f);
    mck.albedoTexture = potTex;
    mck.normalTexture = potTex;
    uint32_t corkM = m.material(mck);
    Material mpl;
    mpl.name = "floor_plant/plastic";
    mpl.albedo = srgb(226, 224, 214);
    mpl.roughness = 0.42f;
    uint32_t plasticM = m.material(mpl);
    Material mpr;
    mpr.name = "floor_plant/perlite";
    mpr.albedo = srgb(220, 218, 208);
    mpr.roughness = 0.95f;
    uint32_t perliteM = m.material(mpr);
    Material mdl;
    mdl.name = "floor_plant/dry_leaf";
    mdl.albedo = srgb(136, 110, 76);  // papery tan, not orange
    mdl.roughness = 0.82f;
    mdl.transmission = 0.25f;
    uint32_t dryM = m.material(mdl);
    MeshBuilder cork, plastic, perlite, crumbs, dry;
    // 1. cork coaster under the pot (the pot foot sits 4 mm into it), bevelled edges
    {
        std::vector<vec2> cp = {{0.0f, 0.0f}, {0.180f, 0.0f}, {0.184f, 0.0012f}, {0.1855f, 0.0030f}, {0.184f, 0.0048f},
                                {0.180f, 0.0055f}, {0.0f, 0.0055f}};
        cork.lathe({0, 0, 0}, cp, 48, false, false);
        for (Vertex& v : cork.vertices) {
            float a = std::atan2(v.pz, v.px);
            float k = 1.0f + 0.004f * std::sin(3.0f * a + 1.0f);  // pressed cork, not a perfect disc
            v.px *= k;
            v.pz *= k;
        }
        for (Vertex& v : cork.vertices) {  // planar top-down map onto the cork patch
            float cu = 0.5f + v.px / 0.38f, cv = 0.5f + v.pz / 0.38f;
            v.u = 0.5f * (0.72f + 0.28f * clampf(cu, 0.002f, 0.998f));
            v.v = 0.5f + 0.5f * (0.72f + 0.28f * clampf(cv, 0.002f, 0.998f));
        }
        cork.transform(translate({0.006f, 0, -0.004f}));
    }
    // 2. perlite grains in the soil (white, porous lumps)
    for (int i = 0; i < 46; ++i) {
        float a = m.rng.uniform() * 2 * kPi, rr = std::sqrt(m.rng.uniform()) * 0.15f;
        float x = std::cos(a) * rr, z = std::sin(a) * rr;
        float s = 0.0014f + 0.0016f * m.rng.uniform();
        MeshBuilder g;
        g.sphere({0, 0, 0}, 1.0f, 6, 4);
        uint32_t gs = 1200u + uint32_t(i) * 5u;
        for (Vertex& v : g.vertices) {
            float k = 0.75f + 0.5f * vn(v.px * 3.0f + 5.0f, v.pz * 3.0f + v.py * 2.0f, gs);
            v.px *= s * k;
            v.py *= s * k * 0.8f;
            v.pz *= s * k;
        }
        g.transform(translate({x, soilH(x, z) + s * 0.2f, z}) * rotateY(m.rng.uniform() * 6.0f));
        perlite.append(g);
    }
    // 3. soil crumbs spilled on the cork and on the floor (repotting / watering)
    for (int i = 0; i < 16; ++i) {
        float a = (-40.0f + 110.0f * m.rng.uniform()) * kDegToRad;
        float rr = (i < 10 ? 0.185f + 0.05f * m.rng.uniform() : 0.19f + 0.10f * m.rng.uniform());
        if (i < 6) rr = 0.150f + 0.025f * m.rng.uniform();  // on the cork, around the foot
        float x = std::sin(a) * rr, z = std::cos(a) * rr;
        float y = rr < 0.183f ? 0.0055f : 0.0f;
        float s = 0.0022f + 0.0030f * m.rng.uniform();
        MeshBuilder c;
        c.sphere({0, 0, 0}, 1.0f, 6, 4);
        uint32_t cs = 1500u + uint32_t(i) * 3u;
        for (Vertex& v : c.vertices) {
            float k = 0.7f + 0.6f * vn(v.px * 2.5f + 9.0f, v.pz * 2.5f + v.py * 2.0f, cs);
            v.px *= s * k;
            v.py = (v.py * 0.6f + 0.25f) * s * k;
            v.pz *= s * k;
            v.u = 0.75f + v.px * 2.0f;
            v.v = 0.25f + v.pz * 2.0f;
        }
        c.transform(translate({x, y, z}));
        crumbs.append(c);
    }
    // 4. plant label stake (blank white plastic, weathered), pushed in at a slant
    {
        MeshBuilder lb;
        lb.roundedBox({-0.0075f, -0.035f, -0.0006f}, {0.0075f, 0.068f, 0.0006f}, 0.0005f, 2);
        lb.transform(translate({0.085f, soilY, 0.095f}) * rotateY(0.6f) * rotX(-12.0f));
        plastic.append(lb);
    }
    // 5. two fertiliser spikes, tops showing
    for (int i = 0; i < 2; ++i) {
        float x = i ? -0.11f : 0.04f, z = i ? -0.02f : -0.12f;
        MeshBuilder sp;
        sp.roundedBox({-0.0035f, -0.04f, -0.0035f}, {0.0035f, 0.024f, 0.0035f}, 0.0012f);
        sp.transform(translate({x, soilH(x, z), z}) * rotZ(i ? 8.0f : -6.0f) * rotX(i ? 5.0f : -9.0f));
        plastic.append(sp);
    }
    // 6. soft plastic plant clip holding the climbing stem to the pole
    {
        float cy = 0.655f;
        vec3 pc = poleAt(cy), sc = stemPoint(0, cy);
        vec3 ax = normalize(sc - pc), bx = normalize(cross(vec3(0, 1, 0), ax));
        vec3 mid = (pc + sc) * 0.5f;
        float half = length(sc - pc) * 0.5f + 0.012f;
        std::vector<vec3> pth;
        for (int i = 0; i <= 24; ++i) {
            float a = 2 * kPi * float(i) / 24.0f;
            pth.push_back(mid + ax * (std::cos(a) * half) + bx * (std::sin(a) * (poleR + 0.0022f)));
        }
        std::vector<float> rr(pth.size(), 0.0018f);
        sweep(plastic, pth, rr, 6, false, false);
        MeshBuilder tmp;  // latch
        tmp.roundedBox({-0.004f, -0.0035f, -0.0025f}, {0.004f, 0.0035f, 0.0025f}, 0.001f);
        vec3 lp = mid - ax * half;
        tmp.transform(translate(lp) * rotateY(std::atan2(ax.x, ax.z)));
        plastic.append(tmp);
    }
    // 7. pruned petiole stub on the old stem, callused brown cut
    {
        vec3 p0 = stemPoint(0, 0.43f);
        vec3 out = normalize(vec3(p0.x - poleAt(0.43f).x, 0.0f, p0.z - poleAt(0.43f).z));
        std::vector<vec3> pth = {p0, p0 + out * 0.012f + vec3(0, 0.008f, 0), p0 + out * 0.022f + vec3(0, 0.017f, 0)};
        sweep(green, pth, {0.0058f, 0.0052f, 0.0049f}, 10, false, false, [&](float a, float l) { return stripUV(0, a, 0.05f + l); });
        MeshBuilder cap;
        cap.sphere({0, 0, 0}, 0.0049f, 10, 4);
        for (Vertex& v : cap.vertices) v.py *= 0.35f;
        vec3 d = normalize(pth[2] - pth[1]);
        cap.transform(translate(pth[2]) * rotateY(std::atan2(d.x, d.z)) * rotX(90.0f - std::asin(clampf(d.y, -1.0f, 1.0f)) / kDegToRad));
        for (Vertex& v : cap.vertices) {
            vec2 uv = stripUV(2, 0.5f, 0.9f);
            v.u = uv.x;
            v.v = uv.y;
        }
        brown.append(cap);
    }
    // 8. a fallen juvenile leaf on the floor, dried, curled at the edges
    {
        const float L = 0.13f, Wd = 0.10f;
        auto leafPt = [&](float s, float t) {
            // heart-shaped juvenile blade: t along the midrib, s across
            float w = Wd * 0.5f * std::sin(kPi * std::pow(t, 0.75f)) * (1.0f + 0.25f * (1.0f - t));
            float x = (s * 2 - 1) * w;
            float z = t * L - 0.018f * (1.0f - std::fabs(s * 2 - 1)) * (t < 0.12f ? 1.0f : 0.0f);
            float curl = 0.007f * (s * 2 - 1) * (s * 2 - 1) + 0.006f * t * t + 0.002f * std::sin(t * 9.0f + s * 4.0f);
            return vec3(x, 0.0015f + curl, z);
        };
        dry.sheet(10, 14, leafPt);
        std::vector<vec3> pet = {{0, 0.0016f, 0.0f}, {0.004f, 0.003f, -0.04f}, {0.012f, 0.0016f, -0.085f}};
        sweep(dry, pet, {0.0026f, 0.0022f, 0.0019f}, 6, false, true);
        // raised dry veins: midrib and curved side veins, slightly darker (root material)
        MeshBuilder veins;
        const vec3 up(0, 0.0005f, 0);
        std::vector<vec3> mid;
        std::vector<float> mr;
        for (int i = 1; i <= 10; ++i) {
            float t = 0.08f + 0.88f * float(i - 1) / 9.0f;
            mid.push_back(leafPt(0.5f, t) + up);
            mr.push_back(0.0013f * (1.0f - 0.7f * t));
        }
        sweep(veins, mid, mr, 4, false, true);
        for (int k = 0; k < 5; ++k) {
            float t0 = 0.18f + 0.15f * float(k);
            for (float sd : {-1.0f, 1.0f}) {
                std::vector<vec3> vp;
                std::vector<float> vr;
                for (int i = 0; i <= 5; ++i) {
                    float a = float(i) / 5.0f;
                    vp.push_back(leafPt(0.5f + sd * 0.42f * a, t0 + 0.12f * a * a) + up);
                    vr.push_back(0.0006f * (1.0f - 0.6f * a));
                }
                sweep(veins, vp, vr, 3, false, true);
            }
        }
        veins.transform(translate({0.27f, 0, 0.17f}) * rotateY(2.3f));
        brown.append(veins);
        dry.transform(translate({0.27f, 0, 0.17f}) * rotateY(2.3f));
    }
    // 9. an offcut of twine dropped on the cork
    {
        std::vector<vec3> pth;
        std::vector<float> rr;
        for (int i = 0; i <= 12; ++i) {
            float t = float(i) / 12.0f;
            pth.push_back(vec3(0.13f + 0.05f * t, 0.0068f, 0.10f + 0.03f * std::sin(t * 5.0f) - 0.02f * t));
            rr.push_back(0.0012f);
        }
        sweep(twine, pth, rr, 5, true, true);
    }

    // ---------------- emit ----------------
    m.b = std::move(cork);
    m.emit(corkM);
    m.b = std::move(plastic);
    m.emit(plasticM);
    m.b = std::move(perlite);
    m.emit(perliteM);
    m.b = std::move(crumbs);
    m.emit(soilM);
    m.b = std::move(dry);
    m.emit(dryM, true);
    m.b = std::move(top);
    m.emit(leafTop);
    m.b = std::move(under);
    m.emit(leafUnder);
    m.b = std::move(green);
    m.emit(stemM);
    m.b = std::move(brown);
    m.emit(rootM);
    m.b = std::move(twine);
    m.emit(twineM);
    m.b = std::move(chips);
    m.emit(potM);
}
