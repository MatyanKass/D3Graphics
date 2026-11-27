// Hand-knotted wool rug, 2.00 x 1.40 m, berber style (our own design): undyed cream
// wool with wobbly charcoal lattice lines, a border of hand-drawn lines and "teeth",
// small terracotta accents. Real pile strands near the camera (m.pile), a pile body with
// rolled, overcast long edges, flat-woven (kilim) strips at the short ends with knotted
// warp fringes lying on the floor. Slight ripples, a lifted corner, traffic wear.
//
// Frame: origin at the floor centre, x = length (short ends with fringes at x = +-1),
// z = width. Fringes reach ~7 cm beyond the short ends.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kL = 1.0f;       // half length (x)
constexpr float kW = 0.70f;      // half width (z)
constexpr float kBody = 0.011f;  // pile body thickness (strands go on top)
constexpr float kKilimH = 0.0042f;
constexpr float kKilim = 0.026f;  // flat-woven strip at the short ends
constexpr float kEdgeR = 0.0045f; // rolled long edge (overcast selvedge)
constexpr float kEndR = 0.0018f;
constexpr float kSelv = 0.010f;   // selvedge band width on top (no pile)

float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
uint32_t hashi(int a, int b, uint32_t s) {
    uint32_t h = uint32_t(a) * 374761393u + uint32_t(b) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float hash01(int a, int b, uint32_t s) { return float(hashi(a, b, s) & 0xffffffu) / 16777216.0f; }

// ---- Ripples / lift of the rug body off the floor (m) ----
float ridge(float x, float z, vec2 a, vec2 b, float h, float w, float bend) {
    vec2 ab{b.x - a.x, b.y - a.y};
    float len = std::sqrt(ab.x * ab.x + ab.y * ab.y);
    vec2 d{ab.x / len, ab.y / len};
    float px = x - a.x, pz = z - a.y;
    float t = (px * d.x + pz * d.y) / len;
    float across = -px * d.y + pz * d.x - bend * std::sin(clampf(t, 0.0f, 1.0f) * kPi);
    float along = sstep(-0.25f, 0.02f, t) * (1.0f - sstep(0.45f, 1.0f, t));
    return h * along * std::exp(-(across * across) / (w * w));
}
float lift(float x, float z) {
    float l = 0.0f;
    // a ridge pushed in from the window-side long edge (chair traffic)
    l += ridge(x, z, {0.32f, 0.74f}, {0.60f, 0.08f}, 0.0095f, 0.075f, 0.06f);
    // a smaller one near the door side
    l += ridge(x, z, {-0.50f, -0.74f}, {-0.30f, -0.26f}, 0.0060f, 0.055f, -0.03f);
    // the corner by the bed curls up a little
    float dc = std::sqrt((x + kL) * (x + kL) + (z - kW) * (z - kW));
    float c = std::fmax(0.0f, 1.0f - dc / 0.24f);
    l += 0.0120f * c * c;
    // long edges: hand-knotted rugs wave a little where the selvedge is pulled tighter
    float ez = sstep(kW - 0.10f, kW, std::fabs(z));
    l += ez * 0.0030f * std::fmax(0.0f, std::sin(x * 7.3f + (z > 0 ? 1.1f : 4.0f)) + 0.25f * std::sin(x * 17.0f));
    // very soft undulation of a rug that is not perfectly flat
    l += 0.0022f * sstep(0.56f, 0.82f, fbm2(x * 2.2f + 3.0f, z * 2.2f + 7.0f, 731, 3));
    return l;
}
// ---- Pattern (in rug metres X along length, Z across) ----
struct Pat {
    float dark = 0, terra = 0, wear = 0;
};
float lineM(float dist, float hw) { return 1.0f - sstep(hw - 0.0052f, hw + 0.0058f, std::fabs(dist)); }
float wob(float t, float k, uint32_t s) { return (fbm2(t * 5.0f, k * 3.7f, s, 3) - 0.5f) * 0.012f; }
float widthJ(float t, float k, uint32_t s) { return 0.0062f + 0.0030f * (noise2(t * 9.0f, k * 5.1f, s) - 0.5f) * 2.0f + 0.0016f * (noise2(t * 41.0f, k * 7.3f, s + 1) - 0.5f) * 2.0f; }

Pat pattern(float X, float Z) {
    Pat p;
    float ax = std::fabs(X), az = std::fabs(Z);
    float sx = X < 0 ? -1.0f : 1.0f, sz = Z < 0 ? -1.0f : 1.0f;
    // Border: one wobbly line all round
    const float bX = 0.895f, bZ = 0.622f;
    {
        float dX = ax - bX + wob(Z, sx * 3.0f, 11), dZ = az - bZ + wob(X, sz * 5.0f, 12);
        float mX = lineM(dX, widthJ(Z, sx, 13)) * (1.0f - sstep(bZ + 0.004f, bZ + 0.012f, az));
        float mZ = lineM(dZ, widthJ(X, sz + 4.0f, 13)) * (1.0f - sstep(bX + 0.004f, bX + 0.012f, ax));
        p.dark = std::fmax(p.dark, std::fmax(mX, mZ));
    }
    // Long sides: dashed inner line
    {
        float dZ = az - 0.585f + wob(X, sz * 7.0f, 14);
        float ph = X / 0.092f + 0.3f + sz * 0.21f;
        float f = ph - std::floor(ph);
        float dash = sstep(0.02f, 0.06f, f) * (1.0f - sstep(0.52f, 0.57f, f));
        p.dark = std::fmax(p.dark, lineM(dZ, 0.0046f) * dash * (1.0f - sstep(0.73f, 0.745f, ax)));
    }
    // Short ends: band of teeth between the border and an inner line
    const float iX = 0.745f;
    {
        float dX = ax - iX + wob(Z, sx * 9.0f, 15);
        p.dark = std::fmax(p.dark, lineM(dX, widthJ(Z, sx + 9.0f, 16)) * (1.0f - sstep(bZ + 0.004f, bZ + 0.012f, az)));
        if (ax > iX && ax < bX && az < bZ - 0.012f) {
            const float P = 0.1135f;
            float k = std::round(Z / P);
            float zc = Z - k * P;
            float w = (ax - iX) / (bX - iX);  // 0 inner .. 1 outer
            float hw = 0.036f * clampf((w - 0.16f) / 0.74f, 0.0f, 1.0f) + 0.004f * (hash01(int(k), int(sx), 17) - 0.5f);
            float tooth = (1.0f - sstep(hw - 0.0025f, hw + 0.0025f, std::fabs(zc + 0.003f * std::sin(w * 5.0f + k)))) *
                          sstep(0.12f, 0.17f, w) * (1.0f - sstep(0.86f, 0.9f, w));
            p.dark = std::fmax(p.dark, tooth);
            // small terracotta diamond between teeth
            float zc2 = Z - (std::floor(Z / P) + 0.5f) * P;
            float dd = std::fabs(zc2) / 0.020f + std::fabs(w - 0.62f) * (bX - iX) / 0.024f;
            p.terra = std::fmax(p.terra, 1.0f - sstep(0.82f, 1.05f, dd));
        }
    }
    // Field: lattice of elongated diamonds
    const float fa = 0.46f, fb = 0.355f;
    if (ax < iX - 0.012f && az < 0.585f - 0.010f) {
        float edgeFade = (1.0f - sstep(iX - 0.03f, iX - 0.012f, ax)) * (1.0f - sstep(0.555f, 0.575f, az));
        float g = std::sqrt(1.0f / (fa * fa) + 1.0f / (fb * fb));
        float pp = X / fa + Z / fb, qq = X / fa - Z / fb;
        float kp = std::round(pp), kq = std::round(qq);
        float along = X * 0.6f - Z * 0.8f;
        float along2 = X * 0.6f + Z * 0.8f;
        float dp = (pp - kp) / g + wob(along2, kp, 21);
        float dq = (qq - kq) / g + wob(along, kq + 40.0f, 22);
        float lp = lineM(dp, widthJ(along2, kp, 23)), lq = lineM(dq, widthJ(along, kq + 40.0f, 23));
        // some lines are doubled with a thin companion (hand knotted irregularity)
        if (hash01(int(kp), 3, 24) < 0.35f) lp = std::fmax(lp, lineM(dp - 0.020f, 0.0034f));
        if (hash01(int(kq), 4, 24) < 0.35f) lq = std::fmax(lq, lineM(dq + 0.020f, 0.0034f));
        // node at the crossings
        float node = 1.0f - sstep(0.85f, 1.1f, (std::fabs(pp - kp) + std::fabs(qq - kq)) / g / 0.022f);
        p.dark = std::fmax(p.dark, std::fmax(std::fmax(lp, lq), node) * edgeFade);
        // accents in the cells
        float cp = std::floor(pp), cq = std::floor(qq);
        float h = hash01(int(cp), int(cq), 25);
        float up = pp - cp - 0.5f, uq = qq - cq - 0.5f;   // -0.5..0.5 inside the cell
        float cx = (up + uq) * 0.5f * fa, cz = (up - uq) * 0.5f * fb;  // metres from the cell centre
        if (h < 0.34f) {   // terracotta diamond with a cream eye
            float d = std::fabs(cx) / 0.050f + std::fabs(cz) / 0.040f;
            float m = (1.0f - sstep(0.9f, 1.05f, d)) * sstep(0.32f, 0.45f, d);
            p.terra = std::fmax(p.terra, m * edgeFade);
        } else if (h < 0.55f) {   // small charcoal cross
            float r = std::fabs(cx) + std::fabs(cz);
            float arm = lineM(cx - cz * 0.75f, 0.0040f);
            float arm2 = lineM(cx + cz * 0.75f, 0.0040f);
            p.dark = std::fmax(p.dark, std::fmax(arm, arm2) * (1.0f - sstep(0.040f, 0.048f, r)) * edgeFade);
        } else if (h < 0.68f) {   // four terracotta dots
            float m = 0;
            for (int i = 0; i < 4; ++i) {
                float ox = (i == 0 ? 0.035f : i == 1 ? -0.035f : 0.0f), oz = (i == 2 ? 0.028f : i == 3 ? -0.028f : 0.0f);
                float d = std::sqrt((cx - ox) * (cx - ox) + (cz - oz) * (cz - oz));
                m = std::fmax(m, 1.0f - sstep(0.0085f, 0.0125f, d));
            }
            p.terra = std::fmax(p.terra, m * edgeFade);
        }
    }
    // Traffic wear: getting out of bed (-x end) and the way to the door (-z side)
    {
        float d1 = ((X + 0.62f) * (X + 0.62f)) / (0.30f * 0.30f) + ((Z - 0.05f) * (Z - 0.05f)) / (0.42f * 0.42f);
        // lane from there towards the door corner
        vec2 a{-0.55f, 0.0f}, b{0.35f, -0.72f};
        float t = clampf(((X - a.x) * (b.x - a.x) + (Z - a.y) * (b.y - a.y)) / ((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)), 0.0f, 1.0f);
        float lx = X - (a.x + (b.x - a.x) * t), lz = Z - (a.y + (b.y - a.y) * t);
        float d2 = (lx * lx + lz * lz) / (0.24f * 0.24f);
        float w = std::fmax(std::exp(-d1 * 1.2f), 0.8f * std::exp(-d2 * 1.5f));
        w *= 0.65f + 0.7f * fbm2(X * 4.0f, Z * 4.0f, 26, 3);
        p.wear = clampf(w, 0.0f, 1.0f);
    }
    return p;
}

// Hand-knotted look: the motif is set knot by knot (6 mm knots), softened by the pile.
Pat knotted(float X, float Z) {
    const float k = 0.006f;
    float qx = (std::floor(X / k) + 0.5f) * k, qz = (std::floor(Z / k) + 0.5f) * k;
    Pat q = pattern(qx, qz), r = pattern(X, Z);
    Pat o;
    o.dark = 0.55f * q.dark + 0.45f * r.dark;
    o.terra = 0.55f * q.terra + 0.45f * r.terra;
    // ragged edges: each knot on a motif edge goes one way or the other
    int ix = int(std::floor(X / k)), iz = int(std::floor(Z / k));
    float hk = hash01(ix, iz, 77) - 0.5f;
    o.dark = clampf(o.dark + hk * 1.2f * o.dark * (1.0f - o.dark) * 4.0f * 0.35f, 0.0f, 1.0f);
    float hk2 = hash01(ix, iz, 78) - 0.5f;
    o.terra = clampf(o.terra + hk2 * 1.2f * o.terra * (1.0f - o.terra) * 4.0f * 0.35f, 0.0f, 1.0f);
    o.wear = r.wear;
    return o;
}

vec4 rugAlbedo(float u, float v) {
    float X = u * 2.0f * kL - kL, Z = v * 2.0f * kW - kW;
    float ax = std::fabs(X), az = std::fabs(Z);
    // Natural wool: slightly varying cream, abrash bands across the length
    vec3 cream = srgb(226, 205, 168);
    float abr = noise2(X * 3.1f, 0.5f, 41) - 0.5f + 0.5f * (noise2(X * 9.0f, 1.5f, 42) - 0.5f);
    vec3 c = cream * vec3(1.0f + 0.05f * abr, 1.0f + 0.035f * abr, 1.0f + 0.01f * abr);
    float fleck = fbm2(X * 70.0f, Z * 70.0f, 43, 3);
    c = c * (0.93f + 0.12f * fleck);
    // large soft mottling of a hand-spun, hand-washed rug
    float mot = fbm2(X * 1.6f + 11.0f, Z * 1.6f, 49, 3);
    c = c * (0.95f + 0.09f * mot);
    // sparse darker natural fibres
    float sp = noise2(X * 160.0f, Z * 160.0f, 44);
    if (sp > 0.86f) c = c * (1.0f - 0.25f * sstep(0.86f, 0.95f, sp));
    float rough = 0.93f + 0.04f * (fleck - 0.5f);

    Pat p = knotted(X, Z);
    // charcoal: natural brown-black wool, a little uneven; faded towards the window side (+Z)
    float fade = sstep(0.1f, 0.7f, Z) * 0.18f;
    float dv = fbm2(X * 6.0f, Z * 6.0f, 45, 3);
    vec3 dark = srgb(60, 52, 46) * (0.85f + 0.35f * dv);
    dark = dark * (1.0f - fade) + srgb(110, 102, 95) * fade;
    vec3 terra = srgb(170, 92, 64) * (0.9f + 0.22f * fbm2(X * 8.0f, Z * 8.0f, 46, 3));
    terra = terra * (1.0f - fade) + srgb(188, 128, 104) * fade;
    c = c * (1.0f - p.terra) + terra * p.terra;
    c = c * (1.0f - p.dark) + dark * p.dark;

    // Selvedge (overcast long edges): dark wrapped wool; kilim strips: flat cream weave
    float selv = sstep(kW - kSelv - 0.0015f, kW - kSelv + 0.0015f, az);
    vec3 sc = srgb(96, 86, 76) * (0.80f + 0.4f * fbm2(X * 40.0f, Z * 200.0f, 48, 2));
    // wrapped edge yarn is not solid black: cream warp peeks through, colour varies along it
    sc = sc * (0.85f + 0.3f * fbm2(X * 3.0f, Z, 49, 2));
    c = c * (1.0f - 0.85f * selv) + sc * (0.85f * selv);

    // Wear (greyer, slightly darker, flatter fibres) and dust at the edges
    float g = (c.x + c.y + c.z) / 3.0f;
    float w = p.wear * 0.55f;
    c = c * (1.0f - 0.10f * w) * (1.0f - 0.35f * w) + vec3(g * 0.92f, g * 0.92f, g * 0.9f) * (0.35f * w);
    rough -= 0.05f * w;
    float edge = std::fmin(kL - ax, kW - az);
    c = c * (0.93f + 0.07f * sstep(0.0f, 0.06f, edge));
    // crushed / brushed pile: irregular patches where the fibres lean the other way read
    // lighter or darker (shading like a brushed velvet), with soft domain-warped borders
    float wx = X + 0.12f * fbm2(X * 2.0f, Z * 2.0f, 53, 2), wz = Z + 0.12f * fbm2(X * 2.0f + 7.0f, Z * 2.0f, 54, 2);
    float shade = sstep(0.42f, 0.62f, fbm2(wx * 2.4f, wz * 2.4f, 55, 3));
    c = c * (0.91f + 0.16f * shade);
    rough += 0.03f * (0.5f - shade);
    // foot traffic: a soft greyish soiling across the walking line (towards the door, -Z)
    float traffic = std::exp(-((Z + 0.25f) * (Z + 0.25f)) / 0.08f) * (0.6f + 0.6f * fbm2(X * 3.0f, Z * 5.0f, 56, 3));
    float gg = (c.x + c.y + c.z) / 3.0f;
    c = c * (1.0f - 0.10f * traffic) + vec3(gg * 0.8f, gg * 0.78f, gg * 0.74f) * (0.10f * traffic);
    rough -= 0.04f * traffic;  // matted fibres are a touch glossier
    // an old, well-washed tea stain: faint ring darker at its rim
    {
        float dx = X - 0.42f, dz = Z - 0.18f;
        float rr = std::sqrt(dx * dx * 1.3f + dz * dz) + 0.025f * fbm2(X * 18.0f, Z * 18.0f, 57, 2);
        float body = 1.0f - sstep(0.06f, 0.085f, rr);
        float rim = std::exp(-((rr - 0.08f) * (rr - 0.08f)) / 0.00008f);
        float stain = 0.05f * body + 0.08f * rim;
        c = c * vec3(1.0f - stain * 0.8f, 1.0f - stain, 1.0f - stain * 1.4f);
    }
    // fine dust settled into the pile near the long edges and corners (grey, rough)
    float dust = (1.0f - sstep(0.0f, 0.10f, edge)) * fbm2(X * 30.0f, Z * 30.0f, 58, 2);
    c = c * (1.0f - 0.10f * dust) + vec3(0.36f, 0.35f, 0.33f) * (0.10f * dust);
    rough += 0.03f * dust;
    // individual knots: a faint per-knot value shift (6 mm, ~3 texels) gives the hand-made grain
    {
        int ix = int(std::floor(X / 0.006f)), iz = int(std::floor(Z / 0.006f));
        c = c * (0.965f + 0.07f * hash01(ix, iz, 79));
    }
    return vec4(c.x, c.y, c.z, clampf(rough, 0.0f, 1.0f));
}

float rugHeight(float u, float v) {
    float X = u * 2.0f * kL - kL, Z = v * 2.0f * kW - kW;
    // tuft clumps (~1.5 cm) on bigger lumps; worn areas flatter
    float t = fbm2(X * 55.0f, Z * 55.0f, 51, 3);
    float l = fbm2(X * 14.0f, Z * 14.0f, 52, 2);
    Pat p = pattern(X, Z);
    float h = 0.55f * t + 0.35f * l - 0.08f * p.dark;
    h = 0.5f + (h - 0.5f) * (1.0f - 0.5f * p.wear);
    return h;
}

// ---- Fringe yarn: two-ply cotton cord ----
vec4 cordAlbedo(float u, float v) {
    // u: around the cord (one turn per tile), v: along (tile = 0.5 m)
    float ph = 2.0f * u + 100.0f * v;  // two plies, 5 mm pitch
    float f = ph - std::floor(ph);
    float groove = std::fabs(2.0f * f - 1.0f);
    float tint = fbm2(u * 2.0f, v * 24.0f, 61, 3, 24);
    // each pass of yarn is spun a little differently
    float pass = hash01(int(std::floor(ph)), 5, 65) - 0.5f;
    vec3 c = srgb(222, 212, 190) * (0.90f + 0.12f * tint + 0.16f * pass) * (1.0f - 0.26f * sstep(0.6f, 1.0f, groove));
    // a little grime along some lengths
    float grime = sstep(0.55f, 0.8f, fbm2(u * 1.0f, v * 6.0f, 62, 2, 6));
    c = c * (1.0f - 0.12f * grime);
    return vec4(c.x, c.y, c.z, 0.9f);
}
float cordHeight(float u, float v) {
    float ph = 2.0f * u + 100.0f * v;
    float f = ph - std::floor(ph);
    float x = 2.0f * f - 1.0f;
    return std::sqrt(std::fmax(0.0f, 1.0f - x * x)) * 0.8f + 0.2f * fbm2(u * 8.0f, v * 400.0f, 63, 2, 400);
}

// Grid line across one axis: plan position, uv position, drop below the top, side param.
struct GLine {
    float plan, uv, drop, side;
};
std::vector<GLine> axisLines(float half, float rollR, int nInterior, float innerFlat, int nFlat, float uvBand) {
    std::vector<GLine> out;
    // -side: vertical face from the floor up, then the roll, then flat
    auto edgePart = [&](float sgn, std::vector<GLine>& o) {
        const int nRoll = 4;
        // side face (bottom to top)
        o.push_back({sgn * half, sgn * half, rollR, 1.0f});
        o.push_back({sgn * half, sgn * half, rollR, 0.45f});
        for (int i = nRoll; i >= 0; --i) {
            float ph = 0.5f * kPi * float(i) / nRoll;
            float pl = half - rollR + rollR * std::sin(ph);
            // uv: compress the roll and the side into the outer band
            float uvp = half - uvBand + uvBand * (0.55f + 0.45f * float(i) / nRoll);
            o.push_back({sgn * pl, sgn * std::fmin(uvp, half), rollR * (1.0f - std::cos(ph)), 0.0f});
        }
        (void)innerFlat;
    };
    std::vector<GLine> lo;
    edgePart(-1.0f, lo);
    out.insert(out.end(), lo.begin(), lo.end());
    float a = half - rollR;
    // flat lines from the roll start to innerFlat, then uniform interior
    for (int i = 1; i <= nFlat; ++i) {
        float pl = a - (a - innerFlat) * float(i) / nFlat;
        out.push_back({-pl, -pl, 0.0f, 0.0f});
    }
    for (int i = 1; i < nInterior; ++i) {
        float pl = -innerFlat + 2.0f * innerFlat * float(i) / nInterior;
        out.push_back({pl, pl, 0.0f, 0.0f});
    }
    for (int i = nFlat; i >= 1; --i) {
        float pl = a - (a - innerFlat) * float(i) / nFlat;
        out.push_back({pl, pl, 0.0f, 0.0f});
    }
    std::vector<GLine> hi;
    edgePart(1.0f, hi);
    for (auto it = hi.rbegin(); it != hi.rend(); ++it) out.push_back(*it);
    return out;
}

}  // namespace

D3_MODEL(rug, "Hand-knotted berber-style wool rug with fringes", 2.14f, 0.02f, 1.40f) {
    using namespace showcase;
    // ---------------- materials ----------------
    Material wool;
    wool.name = "rug/wool";
    wool.albedo = vec3(1.0f);
    wool.albedoTexture = m.texture("rug/wool", rugAlbedo, rugHeight, 0.35f);
    wool.normalTexture = wool.albedoTexture;
    wool.uvScaleU = 1.0f;
    wool.uvScaleV = 1.0f;
    wool.roughness = 0.93f;
    wool.albedo = vec3(0.92f);  // the base is the shadowed bottom of the pile
    uint32_t woolM = m.material(wool);
    Material pileMat = wool;
    pileMat.name = "rug/pile";
    pileMat.albedo = vec3(1.0f);  // strand tips: the shader darkens towards the roots
    uint32_t pileM = m.material(pileMat);

    const float cordR = 0.0017f;
    Material cord;
    cord.name = "rug/cord";
    cord.albedo = vec3(1.0f);
    cord.albedoTexture = m.texture("rug/cord", cordAlbedo, cordHeight, 0.25f);
    cord.normalTexture = cord.albedoTexture;
    cord.uvScaleU = 1.0f / (2.0f * kPi * cordR);
    cord.uvScaleV = 1.0f / 0.5f;
    cord.roughness = 0.9f;
    cord.albedo = vec3(0.90f, 0.85f, 0.77f);  // kilim weft: warm, a little grubby
    uint32_t cordM = m.material(cord);
    // loose fringe threads: same yarn, lit from all sides (thin cords look darker than they are)
    Material fr = cord;
    fr.name = "rug/fringe";
    fr.albedo = vec3(1.12f, 1.10f, 1.06f);
    uint32_t fringeM = m.material(fr);

    // ---------------- rug body (top, rolled edges, sides) ----------------
    // The knotted pile body ends a little inside the short ends; the flat-woven kilim
    // strip (own mesh, cord material with weft ridges) runs under its end.
    const float pileEnd = kL - kKilim + 0.003f;
    std::vector<GLine> xs = axisLines(pileEnd, kEndR, 64, pileEnd - 0.012f, 5, 0.004f);
    std::vector<GLine> zs = axisLines(kW, kEdgeR, 44, kW - kSelv - 0.004f, 4, 0.006f);
    const int nx = int(xs.size()), nz = int(zs.size());
    auto pos = [&](int i, int j) {
        const GLine& a = xs[size_t(i)];
        const GLine& b = zs[size_t(j)];
        float x = a.plan, z = b.plan;
        float yb = lift(x, z);
        float yt = yb + kBody;
        float drop = std::fmin(a.drop + b.drop, kBody * 0.9f);
        float side = std::fmax(a.side, b.side);
        float y = lerpf(yt - drop, yb + 0.0004f, side);
        // hand-made outline: not a perfect rectangle (slightly wavy sides, one end wider)
        z *= 1.0f + 0.004f * (x / kL);
        z += (std::fabs(z) / kW) * 0.0035f * (noise2(x * 2.6f, z > 0 ? 3.0f : 9.0f, 733) - 0.5f) * 2.0f;
        x += (std::fabs(x) / kL) * 0.003f * (noise2(z * 3.1f, x > 0 ? 5.0f : 11.0f, 734) - 0.5f) * 2.0f;
        return vec3(x, y, z);
    };
    {
        MeshBuilder& mb = m.b;
        uint32_t base = uint32_t(mb.vertices.size());
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                vec3 p = pos(i, j);
                vec3 du = pos(std::min(i + 1, nx - 1), j) - pos(std::max(i - 1, 0), j);
                vec3 dv = pos(i, std::min(j + 1, nz - 1)) - pos(i, std::max(j - 1, 0));
                vec3 n = cross(dv, du);
                float ln = length(n);
                n = ln > 1e-12f ? n * (1.0f / ln) : vec3(0, 1, 0);
                if (xs[size_t(i)].side > 0.0f && zs[size_t(j)].side == 0.0f) n = vec3(xs[size_t(i)].plan > 0 ? 1.0f : -1.0f, 0, 0);
                if (zs[size_t(j)].side > 0.0f && xs[size_t(i)].side == 0.0f) n = vec3(0, 0, zs[size_t(j)].plan > 0 ? 1.0f : -1.0f);
                float u = (xs[size_t(i)].uv + kL) / (2.0f * kL), v = (zs[size_t(j)].uv + kW) / (2.0f * kW);
                mb.vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, u, v});
            }
        for (int j = 0; j + 1 < nz; ++j)
            for (int i = 0; i + 1 < nx; ++i) {
                uint32_t a = base + uint32_t(j * nx + i), b = a + 1, c = a + uint32_t(nx), d = c + 1;
                mb.indices.insert(mb.indices.end(), {a, c, d, a, d, b});
            }
        // underside (the back of a hand-knotted rug shows the pattern), coarse
        const int bx = 24, bz = 16;
        uint32_t b2 = uint32_t(mb.vertices.size());
        for (int j = 0; j <= bz; ++j)
            for (int i = 0; i <= bx; ++i) {
                float x = -kL + 2.0f * kL * float(i) / bx, z = -kW + 2.0f * kW * float(j) / bz;
                mb.vertices.push_back({x, lift(x, z) + 0.0004f, z, 0, -1, 0, float(i) / bx, float(j) / bz});
            }
        for (int j = 0; j < bz; ++j)
            for (int i = 0; i < bx; ++i) {
                uint32_t a = b2 + uint32_t(j * (bx + 1) + i), b = a + 1, c = a + uint32_t(bx + 1), d = c + 1;
                mb.indices.insert(mb.indices.end(), {a, b, d, a, d, c});
            }
    }
    m.emit(woolM);

    // ---------------- pile strands ----------------
    {
        d3::gfx::PileSurface p;
        p.placement = translate({0.0f, kBody - 0.0050f, 0.0f});  // roots sink into the pile body
        p.sizeX = 2.0f * (pileEnd - 0.003f);
        p.sizeZ = 2.0f * (kW - kSelv);
        p.material = pileM;
        p.uvU = vec3(0.5f / kL, 0.0f, 0.5f);
        p.uvV = vec3(0.0f, 0.5f / kW, 0.5f);
        p.height = 0.0125f;
        p.strandWidth = 0.0010f;
        p.density = 80000.0f;
        p.lean = 0.32f;
        m.pile(p);
    }

    // ---------------- kilim strips (flat weave) at the short ends ----------------
    {
        const float xi = kL - kKilim - 0.002f, xo = kL, h = kKilimH, r = 0.0017f;
        std::vector<vec2> prof;  // (x, y), inner bottom -> top -> outer bottom
        prof.push_back({xi, 0.0003f});
        for (int k = 0; k <= 3; ++k) {
            float a = 0.5f * kPi * float(k) / 3.0f;
            prof.push_back({xi + r - r * std::cos(a), h - r + r * std::sin(a)});
        }
        for (int k = 0; k <= 4; ++k) {
            float a = 0.5f * kPi * float(k) / 4.0f;
            prof.push_back({xo - r + r * std::sin(a), h - r + r * std::cos(a)});
        }
        prof.push_back({xo, 0.0003f});
        const int nu = int(prof.size()) - 1, nv = 120;
        const float z0 = -kW + 0.0035f;
        for (int end = 0; end < 2; ++end) {
            float sgn = end ? 1.0f : -1.0f;
            MeshBuilder kb;
            kb.sheet(nu, nv, [&](float s, float t) {
                float fi = s * float(nu);
                int i = std::min(int(fi), nu - 1);
                float f = fi - float(i);
                float x = prof[size_t(i)].x + (prof[size_t(i + 1)].x - prof[size_t(i)].x) * f;
                float y = prof[size_t(i)].y + (prof[size_t(i + 1)].y - prof[size_t(i)].y) * f;
                float z = end ? -z0 + 2.0f * z0 * t : z0 - 2.0f * z0 * t;
                x *= sgn;
                // a slightly irregular weave edge
                float wv = (0.0006f * (noise2(z * 40.0f, float(end), 71) - 0.5f) + 0.0030f * (noise2(z * 5.0f, float(end) + 7.0f, 75) - 0.5f) * float(i >= nu / 2)) * (f > 0.0f || i > 0 ? 1.0f : 0.0f);
                // the flat weave follows the rug's waves and buckles softly on its own
                float rip = 0.0026f * std::fmax(0.0f, std::sin(z * 9.0f + 2.3f * float(end)) + 0.3f * std::sin(z * 23.0f + float(end))) +
                            0.0008f * (noise2(z * 6.0f, 3.0f + float(end), 74) - 0.5f);
                return vec3(x + sgn * wv, y + lift(x, z) + rip * (y > 0.001f ? 1.0f : 0.7f), z);
            });
            for (auto& vtx : kb.vertices) {
                float arc = vtx.u;
                vtx.u = vtx.pz * 0.01f;
                // weft beaten in a little unevenly: wavy ridges
                vtx.v = arc / 0.6f + 0.13f * float(end) + 0.0045f * (fbm2(vtx.pz * 9.0f, float(end) * 5.0f, 72, 3) - 0.5f);
            }
            // caps at both z ends
            for (int c = 0; c < 2; ++c) {
                float z = c ? -z0 : z0;
                float nzc = c ? 1.0f : -1.0f;
                uint32_t b0 = uint32_t(kb.vertices.size());
                float cx = sgn * 0.5f * (xi + xo);
                kb.vertices.push_back({cx, 0.5f * h + lift(cx, z), z, 0, 0, nzc, z * 0.01f, 0.0f});
                for (int i = 0; i <= nu; ++i) {
                    float x = sgn * prof[size_t(i)].x;
                    kb.vertices.push_back({x, prof[size_t(i)].y + lift(x, z), z, 0, 0, nzc, z * 0.01f, float(i) * 0.004f});
                }
                for (int i = 0; i < nu; ++i) {
                    uint32_t a = b0 + 1 + uint32_t(i), b = a + 1;
                    // outward normal +-z; winding depends on the mirrored profile
                    bool flip = (c == 1) != (end == 1);
                    if (flip) kb.indices.insert(kb.indices.end(), {b0, a, b});
                    else kb.indices.insert(kb.indices.end(), {b0, b, a});
                }
            }
            m.b.append(kb);
        }
        m.emit(cordM);
    }

    // ---------------- fringes: knotted warp groups lying on the floor ----------------
    {
        const int groups = 62;
        for (int end = 0; end < 2; ++end) {
            float sgn = end ? 1.0f : -1.0f;
            float comb = m.rng.range(-0.12f, 0.12f);  // the fringe is combed a bit to one side
            for (int g = 0; g < groups; ++g) {
                float z = -kW + 0.016f + (2.0f * kW - 0.032f) * (float(g) + 0.5f) / groups + m.rng.range(-0.003f, 0.003f);
                float x0 = sgn * kL;
                float kx = sgn * (kL + m.rng.range(0.0030f, 0.0055f));
                float ky = std::fmax(0.0029f, lift(x0, z) + 0.0029f);
                MeshBuilder knot;
                knot.sphere({0, 0, 0}, 1.0f, 6, 4);
                float ks = m.rng.range(0.85f, 1.15f);
                knot.transform(translate({kx, ky, z}) * rotateY(m.rng.range(-0.5f, 0.5f)) * scale(vec3(0.0055f, 0.0028f, 0.0050f) * ks));
                for (auto& vtx : knot.vertices) { vtx.u *= 0.01f; vtx.v *= 0.01f; }
                m.b.append(knot);
                // three threads per knot, falling to the floor and wandering a little
                float baseAng = comb + m.rng.range(-0.15f, 0.15f);
                float glen = m.rng.range(0.056f, 0.074f);
                for (int t = 0; t < 4; ++t) {
                    float len = glen * m.rng.range(0.9f, 1.08f);
                    float ang = baseAng + (float(t) - 1.5f) * m.rng.range(0.04f, 0.12f);
                    float yl = cordR + 0.0001f + 0.0012f * float((t * 3 + g) % 4 == 0);
                    float sd = float(g * 7 + t * 3 + end * 131);
                    std::vector<vec3> pts;
                    const int np = 5;
                    float px = kx, pz = z + (float(t) - 1.5f) * 0.0013f;
                    for (int i = 0; i < np; ++i) {
                        float s = float(i) / (np - 1);
                        if (i > 0) {
                            float step = len / (np - 1);
                            float a = ang + 1.6f * (noise2(sd * 0.37f + s * 1.8f, sd * 0.11f, 64) - 0.5f) * s;
                            px += sgn * std::cos(a) * step;
                            pz += std::sin(a) * step;
                        }
                        float y = lerpf(ky, yl, sstep(0.0f, 0.32f, s));
                        pts.push_back({px, y, pz});
                    }
                    MeshBuilder tb;
                    tb.tube(pts, cordR, 4, true);
                    float off = m.rng.uniform();
                    for (auto& vtx : tb.vertices) vtx.v += off * 0.5f;
                    m.b.append(tb);
                    // frayed tip: the plies come apart into a thin, splayed wisp
                    {
                        vec3 e = pts[size_t(np - 1)], d = pts[size_t(np - 1)] - pts[size_t(np - 2)];
                        float dl = length(d);
                        d = d * (1.0f / std::fmax(dl, 1e-6f));
                        float sp = m.rng.range(-0.6f, 0.6f);
                        vec3 side(-d.z, 0.0f, d.x);
                        float fl = m.rng.range(0.006f, 0.014f);
                        std::vector<vec3> w = {e - d * 0.002f, e + (d + side * sp * 0.5f) * (fl * 0.5f) + vec3(0, 0.0004f, 0),
                                               e + (d + side * sp) * fl + vec3(0, -0.0006f, 0)};
                        w[2].y = std::fmax(w[2].y, 0.0006f);
                        MeshBuilder fb;
                        fb.tube(w, cordR * 0.45f, 3, false);
                        m.b.append(fb);
                    }
                }
            }
        }
        m.emit(fringeM);
    }
    // ---------------- life on the rug: stray fibres, lint, things put down ----------------
    auto onTop = [&](float x, float z) { return lift(x, z) + kBody + 0.0085f; };
    {
        // loose tufts pulled up from the pile and stray yarn bits lying on it
        for (int k = 0; k < 14; ++k) {
            float x = m.rng.range(-0.85f, 0.85f), z = m.rng.range(-0.6f, 0.6f);
            float a = m.rng.range(0.0f, 6.28f), len = m.rng.range(0.012f, 0.035f);
            std::vector<vec3> w;
            for (int i = 0; i < 4; ++i) {
                float t = float(i) / 3.0f;
                float aa = a + 1.2f * t * t;
                float xx = x + std::cos(aa) * len * t, zz = z + std::sin(aa) * len * t;
                w.push_back({xx, onTop(xx, zz) + 0.0015f * std::sin(kPi * t), zz});
            }
            MeshBuilder tb;
            tb.tube(w, 0.0006f, 3, true);
            m.b.append(tb);
        }
        // the edge ends of the overcast selvedge: a pulled loop sticking out of one long side
        {
            float x0 = 0.42f, z0 = kW + 0.001f;
            std::vector<vec3> w;
            for (int i = 0; i <= 6; ++i) {
                float t = float(i) / 6.0f;
                w.push_back({x0 + 0.010f * t, 0.004f + 0.006f * std::sin(kPi * t), z0 + 0.008f * std::sin(kPi * t)});
            }
            MeshBuilder tb;
            tb.tube(w, 0.0012f, 4, true);
            m.b.append(tb);
        }
        m.emit(fringeM);
    }
    {
        // lint / fluff balls in the pile near the edges (grey dust and fibre)
        Material lint;
        lint.name = "rug/lint";
        lint.albedo = srgb(168, 162, 156);
        lint.roughness = 0.98f;
        uint32_t lintM = m.material(lint);
        for (int k = 0; k < 9; ++k) {
            float x = (k % 2 ? 1.0f : -1.0f) * m.rng.range(0.6f, 0.95f), z = m.rng.range(-0.66f, 0.66f);
            if (k > 5) { x = m.rng.range(-0.9f, 0.9f); z = (k % 2 ? 1.0f : -1.0f) * m.rng.range(0.58f, 0.66f); }
            MeshBuilder sb;
            sb.sphere({0, 0, 0}, 1.0f, 8, 5);
            float r = m.rng.range(0.0015f, 0.0035f);
            for (auto& v : sb.vertices) {
                float n = 0.75f + 0.5f * noise3(v.px * 3.0f, v.py * 3.0f, v.pz * 3.0f, uint32_t(90 + k));
                v.px *= n; v.py *= n * 0.7f; v.pz *= n;
            }
            sb.transform(translate({x, onTop(x, z) - 0.002f, z}) * scale(vec3(r)));
            m.b.append(sb);
        }
        m.emit(lintM);
    }
    {
        // a coin dropped near the pouf side (worn, bevelled rim)
        Material coin;
        coin.name = "rug/coin";
        coin.albedo = vec3(0.90f, 0.72f, 0.50f) * 0.85f;
        coin.metallic = 1.0f;
        coin.roughness = 0.38f;
        uint32_t coinM = m.material(coin);
        std::vector<vec2> pr = {{0.0f, 0.0f}, {0.0098f, 0.0f}, {0.0108f, 0.0004f}, {0.0110f, 0.0010f}, {0.0108f, 0.0016f},
                                {0.0098f, 0.0019f}, {0.0094f, 0.0016f}, {0.0060f, 0.0015f}, {0.0040f, 0.0016f}, {0.0f, 0.0016f}};
        m.b.lathe({0, 0, 0}, pr, 28, false, false);
        float x = 0.78f, z = -0.38f;
        // half sunk in the pile, tilted on the strands
        m.b.transform(translate({x, onTop(x, z) - 0.0035f, z}) * rotX(9.0f) * rotZ(-5.0f));
        m.emit(coinM);
    }
    {
        // a small note folded in four, dropped and half opened
        Material paper;
        paper.name = "rug/paper";
        paper.albedo = srgb(226, 222, 210);
        paper.roughness = 0.85f;
        uint32_t paperM = m.material(paper);
        const float pw = 0.105f, ph = 0.074f;
        float x0 = -0.30f, z0 = 0.30f;
        m.b.sheet(16, 12, [&](float s, float t) {
            float px = (s - 0.5f) * pw, pz = (t - 0.5f) * ph;
            // centre fold rises (tent), the half-open quarter fold curls up a little
            float y = 0.0060f * (1.0f - std::fabs(s - 0.5f) * 2.0f) + 0.0035f * std::pow(std::fabs(t - 0.5f) * 2.0f, 2.0f) * s;
            float c = std::cos(0.45f), sn = std::sin(0.45f);
            float wx = x0 + px * c - pz * sn, wz = z0 + px * sn + pz * c;
            return vec3(wx, onTop(wx, wz) - 0.002f + y, wz);
        });
        m.emit(paperM, true);
    }
    {
        // a dry leaf fallen from the window plant
        Material leaf;
        leaf.name = "rug/leaf";
        leaf.albedo = srgb(140, 104, 58);
        leaf.roughness = 0.7f;
        uint32_t leafM = m.material(leaf);
        float x0 = 0.55f, z0 = 0.48f, L = 0.062f;
        m.b.sheet(14, 6, [&](float s, float t) {
            float w = 0.024f * std::sin(kPi * std::pow(s, 0.8f)) * (1.0f - 0.25f * s);
            float a = (t - 0.5f) * 2.0f;
            float px = (s - 0.5f) * L, pz = a * w;
            // dried: edges curl up, tip twists, midrib sags
            float y = 0.007f * a * a + 0.004f * s * s * a + 0.002f * std::sin(kPi * s);
            float c = std::cos(-0.9f), sn = std::sin(-0.9f);
            float wx = x0 + px * c - pz * sn, wz = z0 + px * sn + pz * c;
            return vec3(wx, onTop(wx, wz) - 0.0025f + y, wz);
        });
        // stalk
        {
            float c = std::cos(-0.9f), sn = std::sin(-0.9f);
            std::vector<vec3> st;
            for (int i = 0; i < 3; ++i) {
                float px = -0.5f * L - 0.007f * float(i), pz = 0.0015f * float(i * i);
                float wx = x0 + px * c - pz * sn, wz = z0 + px * sn + pz * c;
                st.push_back({wx, onTop(wx, wz) - 0.0010f + 0.0012f * float(i), wz});
            }
            m.b.tube(st, 0.0008f, 4, true);
        }
        m.emit(leafM, true);
    }
    {
        // a fabric hair tie lying where it was pulled off
        Material ht;
        ht.name = "rug/hairtie";
        ht.albedo = srgb(52, 58, 82);
        ht.roughness = 0.75f;
        uint32_t htM = m.material(ht);
        float x0 = -0.62f, z0 = -0.18f;
        std::vector<vec3> w;
        for (int i = 0; i <= 36; ++i) {
            float a = 2.0f * kPi * float(i) / 36.0f;
            float R = 0.0135f * (1.0f + 0.12f * std::sin(2.0f * a + 0.7f));
            float x = x0 + R * std::cos(a) * 1.15f, z = z0 + R * std::sin(a);
            w.push_back({x, onTop(x, z) - 0.0012f + 0.0018f * std::max(0.0f, std::sin(a * 2.0f)), z});
        }
        w.back() = w.front();
        m.b.tube(w, 0.0024f, 8, false);
        m.emit(htM);
    }
}
