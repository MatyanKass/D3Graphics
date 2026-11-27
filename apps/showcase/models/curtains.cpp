// Window curtains: a 2.80 m double curtain rod in brushed antique brass (25 mm front rod
// with ball finials, 16 mm back rod, three double brackets on wall rosettes), two ivory
// voile sheers drawn across the window (weighted-cord hem 0.90 m above the floor, heading
// tape, small rings and hooks), and two heavier natural linen drapes stacked at the sides
// on clip rings, reaching the floor with deep gravity folds.
// Origin: floor point below the rod centre; the wall is at z = -0.17, the front (+Z) faces
// into the room. The radiators stand behind the sheers (z > -0.11), the sill sticks out to
// z = -0.07: everything hangs in front of z = 0.
#include "model.h"

namespace {
using namespace showcase;

float smooth(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t ihash(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// Value noise with independent periods along both axes (0 = not periodic).
float pnoise(float x, float y, int px, int py, uint32_t seed) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - xi, fy = y - yi;
    auto wx = [&](int a) { return px > 0 ? ((a % px) + px) % px : a; };
    auto wy = [&](int a) { return py > 0 ? ((a % py) + py) % py : a; };
    auto h = [&](int a, int b) { return float(ihash(wx(a), wy(b), seed) & 0xffff) / 65535.0f; };
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    float a = h(xi, yi), b = h(xi + 1, yi), c = h(xi, yi + 1), d = h(xi + 1, yi + 1);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}

float pfbm(float x, float y, int px, int py, uint32_t seed, int oct) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; ++i) {
        s += amp * pnoise(x, y, px, py, seed + uint32_t(i) * 131u);
        norm += amp;
        x *= 2; y *= 2; px *= 2; py *= 2;
        amp *= 0.5f;
    }
    return s / norm;
}

// ---- Layout -------------------------------------------------------------------------
constexpr float kWallZ = -0.17f;
constexpr float kRodY = 2.50f;
constexpr float kFrontZ = 0.105f, kFrontR = 0.0125f, kFrontHalf = 1.40f;
constexpr float kBackZ = 0.035f, kBackR = 0.008f, kBackHalf = 1.15f;
constexpr float kBracketX = 1.09f;
// Sheers
constexpr int kPleats = 11;                    // ring-to-ring pleats per panel
constexpr float kSheerIn = 0.034f, kSheerOut = 1.064f;
constexpr float kSheerTop = 2.474f, kSheerHem = 0.90f;
// Drapes
constexpr int kFronts = 5;                     // forward folds; clip rings between them
constexpr float kDrapeLead = 1.130f, kDrapeSpan = 0.190f;
constexpr float kDrapeTop = 2.452f, kDrapeFloor = 0.004f;
constexpr float kDrapeFlat = 1.10f;            // flat fabric width of one drape, m
constexpr float kLinenTile = 0.40f;

// ---- Textures -----------------------------------------------------------------------
// Voile sheer: one tile = one whole panel (u across its 2 m flat width, v from the top to
// the hem), so the hems and the heading tape sit where they belong. ~2 mm / 1.5 mm per
// texel: the weave itself is far below that, what shows is yarn density (slubs) and the
// double layers of the hems.
struct SheerSample { vec3 c; float rough; float opacity; float h; };
SheerSample sheerSample(float u, float v) {
    // weft slubs: horizontal streaks 2-6 cm long, 3+ texels tall
    float weft = pnoise(u * 60.0f, v * 300.0f, 60, 300, 301);
    float warp = pnoise(u * 300.0f, v * 24.0f, 300, 24, 302);
    float cloud = pfbm(u * 6.0f, v * 5.0f, 6, 5, 303, 3);
    float slub = smooth(0.72f, 0.94f, weft) * 0.45f + smooth(0.74f, 0.95f, warp) * 0.35f;
    float op = 0.46f + 0.10f * (cloud - 0.5f) + 0.16f * slub;
    float h = 0.5f + 0.25f * slub + 0.1f * (cloud - 0.5f);
    // side hems (2.5 cm double fold) at both edges
    float side = std::fmin(u, 1.0f - u) * 2.0f;  // metres (2 m flat width)
    float sideHem = 1.0f - smooth(0.022f, 0.026f, side);
    // heading tape at the top (8 cm) with two pull cords
    float top = v * 1.574f;                      // metres from the top
    float tape = 1.0f - smooth(0.076f, 0.082f, top);
    float cord = std::fmax(1.0f - smooth(0.0f, 0.0035f, std::fabs(top - 0.018f)), 1.0f - smooth(0.0f, 0.0035f, std::fabs(top - 0.058f)));
    // hem: 7 cm double fold, the weighted cord in its bottom 6 mm
    float bot = (1.0f - v) * 1.574f;             // metres from the hem
    // hand-pressed hem: the fold line wanders by a few mm along the width
    float hemW = 0.070f + 0.006f * (pfbm(u * 14.0f, 0.5f, 14, 2, 311, 3) - 0.5f) * 2.0f;
    float hem = 1.0f - smooth(hemW - 0.003f, hemW + 0.002f, bot);
    // stitch line 5 mm above the fold, dashes ~4 mm
    float stitch = (1.0f - smooth(0.0f, 0.004f, std::fabs(bot - (hemW - 0.008f)))) * smooth(0.35f, 0.55f, pnoise(u * 250.0f, 0.3f, 250, 1, 312));
    float hemCord = 1.0f - smooth(0.004f, 0.007f, bot);
    op = op + (1.0f - op) * 0.55f * sideHem;
    op = op + (1.0f - op) * 0.68f * hem;
    op = op + (1.0f - op) * 0.80f * hemCord;
    op = op * (1.0f - tape) + (0.88f + 0.06f * cord) * tape;
    // warp-density bands from the loom: soft vertical stripes 1-3 cm wide
    float bands = pfbm(u * 70.0f, v * 2.0f, 70, 2, 313, 2);
    op += 0.06f * (bands - 0.5f);
    op = op + (1.0f - op) * 0.35f * stitch;
    h += 0.15f * hem + 0.2f * tape * cord + 0.15f * stitch;
    vec3 c = srgb(236, 232, 220) * (0.97f + 0.05f * cloud + 0.02f * slub + 0.02f * (bands - 0.5f));
    // the hem greys a little from the sill and the radiator draft (dust lodges in the fold)
    float grime = (1.0f - smooth(0.0f, 0.12f, bot)) * (0.5f + 0.5f * cloud);
    c = c * (1.0f - 0.07f * grime) * (1.0f + 0.03f * hem);
    c = c * (1.0f - tape) + srgb(240, 238, 230) * tape * (1.0f - 0.06f * cord);
    return {c, 0.88f - 0.04f * slub, clampf(op, 0.0f, 1.0f), clampf(h, 0.0f, 1.0f)};
}

// Natural washed linen, 0.40 m tile (0.39 mm per texel): irregular slub yarns in both
// directions (>= 3 texels wide), mottled flax tone, a faint cross-hatch in the height.
struct LinenSample { vec3 c; float rough; float h; };
LinenSample linenSample(float u, float v) {
    // domain warp so the yarns wander a little
    float wu = 0.8f * (pnoise(u * 12.0f, v * 12.0f, 12, 12, 401) - 0.5f);
    float wv = 0.8f * (pnoise(u * 12.0f + 5.3f, v * 12.0f, 12, 12, 402) - 0.5f);
    float weftY = pnoise(u * 18.0f + wu, v * 300.0f + wv * 8.0f, 18, 300, 403);    // horizontal yarns
    float warpY = pnoise(u * 300.0f + wu * 8.0f, v * 14.0f + wv, 300, 14, 404);    // vertical yarns
    float slubH = smooth(0.66f, 0.90f, pnoise(u * 9.0f + wu, v * 220.0f, 9, 220, 405));
    float slubV = smooth(0.70f, 0.92f, pnoise(u * 220.0f, v * 7.0f + wv, 220, 7, 406));
    float mott = pfbm(u * 5.0f, v * 5.0f, 5, 5, 407, 4);
    float fine = pfbm(u * 128.0f, v * 128.0f, 128, 128, 408, 2);
    vec3 base = srgb(196, 176, 142);
    vec3 light = srgb(212, 195, 164), dark = srgb(162, 142, 110);
    float t = 0.5f + 0.9f * (mott - 0.5f) + 0.25f * (fine - 0.5f);
    vec3 c = base * (1.0f - std::fabs(t - 0.5f)) + (t > 0.5f ? light : dark) * std::fabs(t - 0.5f);
    c = c * (1.0f + 0.14f * slubH - 0.08f * slubV + 0.08f * (weftY - 0.5f) + 0.06f * (warpY - 0.5f));
    // washed linen never hangs smooth: soft crinkle creases, mostly running downwards
    float cw = pnoise(u * 4.0f, v * 4.0f, 4, 4, 409);
    float cr1 = 1.0f - std::fabs(2.0f * pfbm(u * 7.0f + cw * 1.5f, v * 3.0f, 7, 3, 410, 3) - 1.0f);
    float cr2 = 1.0f - std::fabs(2.0f * pfbm(u * 5.0f, v * 9.0f + cw, 5, 9, 411, 3) - 1.0f);
    float crease = 0.65f * cr1 * cr1 + 0.35f * cr2 * cr2;
    c = c * (0.97f + 0.05f * crease);
    float h = 0.5f + 0.10f * (weftY - 0.5f) + 0.10f * (warpY - 0.5f) + 0.12f * slubH + 0.1f * slubV + 0.35f * (crease - 0.5f);
    // pilling: small fibre balls (2-4 mm, >= 5 texels), slightly lighter and raised
    float pill = smooth(0.80f, 0.90f, pnoise(u * 140.0f, v * 140.0f, 140, 140, 412)) * smooth(0.45f, 0.7f, mott);
    c = c * (1.0f + 0.06f * pill);
    h += 0.12f * pill;
    return {c, 0.86f + 0.08f * fine - 0.05f * slubH + 0.04f * pill, clampf(h, 0.0f, 1.0f)};
}

// ---- Geometry helpers ---------------------------------------------------------------
// Ring around the X axis (a rod ring, a bracket collar): torus of major radius R.
void ringX(MeshBuilder& b, vec3 c, float R, float r, int n, int seg) {
    std::vector<vec3> p;
    for (int i = 0; i <= n; ++i) {
        float a = 2.0f * kPi * float(i) / n;
        p.push_back(c + vec3(0.0f, R * std::cos(a), R * std::sin(a)));
    }
    b.tube(p, r, seg, false);
}
// Small ring in the XY plane (an eyelet under a rod ring).
void ringZ(MeshBuilder& b, vec3 c, float R, float r, int n, int seg) {
    std::vector<vec3> p;
    for (int i = 0; i <= n; ++i) {
        float a = 2.0f * kPi * float(i) / n;
        p.push_back(c + vec3(R * std::cos(a), R * std::sin(a), 0.0f));
    }
    b.tube(p, r, seg, false);
}

// ---- Sheer folds --------------------------------------------------------------------
// s: 0 at the panel's inner (centre) edge, 1 at the outer edge; d: 0 top, 1 hem.
// Pleats are set by the heading tape at the top (regular, pinched at the hooks) and relax
// downwards: their phase drifts, depth varies pleat to pleat, a second harmonic breaks the
// symmetry, and the lower half billows slightly.
vec3 sheerPoint(float s, float d, float side, uint32_t seed) {
    float ramp = smooth(0.03f, 0.40f, d);
    float ph0 = s * kPleats;
    float warp = ramp * 0.80f * (pfbm(s * 3.2f + seed * 0.37f, d * 2.0f, 0, 0, seed + 11u, 3) - 0.5f) * 2.0f;
    float th = 2.0f * kPi * (ph0 + warp);
    float g = 0.5f - 0.5f * std::cos(th);
    float p = 0.55f + 0.45f * ramp;
    float shape = std::pow(std::fmax(g, 0.0f), p);
    float depthN = pnoise(ph0 * 0.9f + 3.0f + seed, d * 2.6f, 0, 0, seed + 12u);
    float A = (0.022f + 0.020f * ramp) * (0.55f + 0.9f * depthN);
    float harm = 0.16f * ramp * std::sin(2.0f * th + 6.0f * pnoise(s * 4.0f, d * 3.0f, 0, 0, seed + 13u));
    float billow = 0.010f * ramp * ramp * (pfbm(s * 1.6f, d * 1.3f, 0, 0, seed + 14u, 2) - 0.35f);
    float z = kBackZ - 0.010f * ramp + A * (shape + harm) + billow;
    float x = kSheerIn + (kSheerOut - kSheerIn) * s + 0.004f * ramp * (pnoise(s * 2.0f, d * 2.0f, 0, 0, seed + 15u) - 0.5f);
    float y = kSheerTop - d * (kSheerTop - kSheerHem);
    y += 0.004f * std::pow(d, 6.0f) * (pnoise(s * 9.0f, 0.5f, 0, 0, seed + 16u) - 0.5f);
    return vec3(side * x, y, z);
}

// ---- Drape folds --------------------------------------------------------------------
// s: 0 at the leading edge (towards the window centre), 1 at the outer edge; d: 0 top,
// 1 floor. In plan the stacked linen is a meander of half-loops: big rounded folds that
// belly forward (F) alternating with smaller folds behind the ring line (B), where the
// clip rings grip. At the top the stiff header pinches the back folds; lower down they
// open, every fold drifts in width, depth and lean along the height, and the stack fans
// out towards the floor.
constexpr int kLoops = 2 * kFronts - 1;        // F B F B ... F
constexpr float kWF = 1.5f, kWB = 1.0f;        // parameter share of front / back loops
inline float loopParamTotal() { return kFronts * kWF + (kFronts - 1) * kWB; }
// Parameter s at the centre of loop i (rings sit at the back loops' centres).
float loopCentreS(int i) {
    float acc = 0;
    for (int j = 0; j < i; ++j) acc += (j % 2 == 0) ? kWF : kWB;
    acc += 0.5f * ((i % 2 == 0) ? kWF : kWB);
    return acc / loopParamTotal();
}
vec3 drapePoint(float s, float d, float side, uint32_t seed) {
    float ramp = smooth(0.03f, 0.40f, d);
    float flare = smooth(0.50f, 1.0f, d);
    // locate the loop and the phase inside it
    float q = clampf(s, 0.0f, 1.0f) * loopParamTotal();
    int i = 0;
    float acc = 0;
    for (; i < kLoops - 1; ++i) {
        float w = (i % 2 == 0) ? kWF : kWB;
        if (q < acc + w) break;
        acc += w;
    }
    float wi = (i % 2 == 0) ? kWF : kWB;
    float ph = clampf((q - acc) / wi, 0.0f, 1.0f);
    // loop widths along x (vary with the height), normalised to the stack width
    float wsum = 0, wx[kLoops], x0 = 0;
    for (int j = 0; j < kLoops; ++j) {
        bool front = (j % 2 == 0);
        float n = pnoise(j * 1.9f + seed * 0.17f, d * 3.4f, 0, 0, seed + 21u) - 0.5f;
        float n2 = pnoise(j * 2.7f + 11.0f, d * 8.0f, 0, 0, seed + 25u) - 0.5f;
        // front folds widen downwards (the header holds them narrow), back folds open
        // each fold has its own character below the header (some narrow, some wide)
        float own = float(ihash(j, 7, seed) & 0xffff) / 65535.0f - 0.5f;
        wx[j] = (front ? 0.026f + 0.010f * d : 0.014f + 0.007f * ramp) * (1.0f + ramp * (0.9f * own + 0.8f * n + 0.35f * n2));
        wsum += wx[j];
        if (j < i) x0 += wx[j];
    }
    // the stack fans out towards the window below the sill (sheers end at 0.90 m), its
    // outer edge stays within x = 1.33 (the desk stands next to it on one side)
    float span = kDrapeSpan + 0.055f * flare;
    float lead = kDrapeLead - 0.045f * flare + 0.007f * ramp * (pnoise(d * 2.5f, 3.3f, 0, 0, seed + 24u) - 0.5f);
    float k = span / wsum;
    bool front = (i % 2 == 0);
    // skew: the crest of each loop leans to one side, differently along the height
    float skew = 1.4f * ramp * (pnoise(i * 3.1f + 1.0f, d * 2.6f, 0, 0, seed + 23u) - 0.5f);
    float phs = clampf(ph + skew * ph * (1.0f - ph), 0.0f, 1.0f);
    float x = lead + k * (x0 + wx[i] * (0.5f - 0.5f * std::cos(kPi * ph)));
    float depthN = pnoise(i * 2.3f + 7.0f + seed * 0.11f, d * 3.0f, 0, 0, seed + 22u);
    float D = front ? (0.046f + 0.012f * ramp - 0.010f * flare) * (0.62f + 0.76f * depthN)
                    : (0.006f + 0.018f * ramp + 0.004f * flare) * (0.70f + 0.60f * depthN);
    if (i == 0 || i == kLoops - 1) D *= 0.85f;  // the hemmed edges hang a little flatter
    float p = front ? 0.62f + 0.10f * ramp : 0.85f;
    float bulge = std::pow(std::fmax(std::sin(kPi * phs), 0.0f), p);
    float z = kFrontZ + 0.009f + (front ? D : -D) * bulge;
    float y = kDrapeTop - d * (kDrapeTop - kDrapeFloor);
    // the top edge sags a little between the clips (scalloped heading)
    if (front) y -= 0.006f * bulge * (1.0f - smooth(0.0f, 0.03f, d));
    // the hem lifts a few millimetres where it bends round a crest
    y += 0.004f * flare * bulge * (front ? 1.0f : 0.3f) * smooth(0.9f, 1.0f, d);
    // the hem just kisses the floor: the last few centimetres break forward on the crests
    // and the back folds tuck in, so the fabric reads as resting, not hovering
    float brk = smooth(0.955f, 1.0f, d);
    z += brk * (front ? 0.014f * bulge : -0.004f * bulge);
    // gravity: the whole stack swings a little out of plumb, the leading edge drifts
    // towards the wall as it falls (the header holds it forward)
    z -= 0.010f * ramp * (1.0f - s) * d;
    return vec3(side * x, y, z);
}

}  // namespace

D3_MODEL(curtains, "Double brass curtain rod, ivory voile sheers, natural linen side drapes", 2.94f, 2.53f, 0.33f) {
    using namespace showcase;
    // ---- Materials ----
    Material brass;
    brass.name = "curtains/brass";
    brass.albedo = vec3(0.90f, 0.68f, 0.34f);
    brass.metallic = 1.0f;
    brass.roughness = 0.30f;
    uint32_t brassM = m.material(brass);

    Material sheer;
    sheer.name = "curtains/voile";
    sheer.albedo = vec3(1.0f);
    sheer.albedoTexture = m.texture(
        "curtains/voile",
        [](float u, float v) { SheerSample s = sheerSample(u, v); return vec4(s.c.x, s.c.y, s.c.z, s.rough); },
        [](float u, float v) { return sheerSample(u, v).h; }, 0.12f,
        [](float u, float v) { return sheerSample(u, v).opacity; });
    sheer.normalTexture = sheer.albedoTexture;
    sheer.alphaMask = true;
    sheer.transmission = 0.5f;
    sheer.uvScaleU = 1.0f;
    sheer.uvScaleV = 1.0f;
    uint32_t sheerM = m.material(sheer);

    Material cord;
    cord.name = "curtains/voile-cord";
    cord.albedo = srgb(232, 228, 216);
    cord.roughness = 0.8f;
    cord.transmission = 0.35f;
    uint32_t cordM = m.material(cord);

    Material linen;
    linen.name = "curtains/linen";
    linen.albedo = vec3(1.0f);
    linen.albedoTexture = m.texture(
        "curtains/linen",
        [](float u, float v) { LinenSample s = linenSample(u, v); return vec4(s.c.x, s.c.y, s.c.z, s.rough); },
        [](float u, float v) { return linenSample(u, v).h; }, 0.35f);
    linen.normalTexture = linen.albedoTexture;
    linen.transmission = 0.28f;
    linen.uvScaleU = 1.0f / kLinenTile;
    linen.uvScaleV = 1.0f / kLinenTile;
    uint32_t linenM = m.material(linen);

    // ---- Rods ----
    m.b.tube({{-kFrontHalf, kRodY, kFrontZ}, {kFrontHalf, kRodY, kFrontZ}}, kFrontR, 20, false);
    m.b.tube({{-kBackHalf, kRodY, kBackZ}, {kBackHalf, kRodY, kBackZ}}, kBackR, 14, false);
    // back rod end caps: small domed caps
    for (int e = 0; e < 2; ++e) {
        float sx = e ? 1.0f : -1.0f;
        MeshBuilder cap;
        cap.lathe({0, 0, 0}, {{0.0f, -0.002f}, {kBackR + 0.0012f, -0.002f}, {kBackR + 0.0012f, 0.006f}, {kBackR * 0.8f, 0.0095f},
                              {kBackR * 0.35f, 0.0112f}, {0.0f, 0.0115f}}, 16);
        cap.transform(translate({sx * kBackHalf, kRodY, kBackZ}) * rotZ(-sx * 90.0f));
        m.b.append(cap);
    }
    // ---- Finials: collar, neck, ball, small tip (turned) ----
    for (int e = 0; e < 2; ++e) {
        float sx = e ? 1.0f : -1.0f;
        std::vector<vec2> prof = {{0.0f, -0.004f}, {0.0150f, -0.004f}, {0.0160f, -0.001f}, {0.0160f, 0.007f},
                                  {0.0150f, 0.010f}, {0.0110f, 0.012f}, {0.0085f, 0.017f}, {0.0080f, 0.021f}};
        const float bc = 0.046f, br = 0.024f;  // ball centre and radius
        for (int i = 0; i <= 10; ++i) {
            float a = -kPi * 0.5f + kPi * float(i) / 10.0f;
            float a0 = std::asin(0.0080f / br);
            float aa = -kPi * 0.5f + a0 + (kPi - 2.0f * a0) * float(i) / 10.0f;
            (void)a;
            prof.push_back({br * std::cos(aa), bc + br * std::sin(aa)});
        }
        prof.push_back({0.0045f, bc + br + 0.003f});
        prof.push_back({0.0050f, bc + br + 0.007f});
        prof.push_back({0.0030f, bc + br + 0.0105f});
        prof.push_back({0.0f, bc + br + 0.0115f});
        MeshBuilder fin;
        fin.lathe({0, 0, 0}, prof, 20);
        fin.transform(translate({sx * kFrontHalf, kRodY, kFrontZ}) * rotZ(-sx * 90.0f));
        m.b.append(fin);
    }
    // ---- Brackets: wall rosette, arm under the rods, collars around both rods ----
    const float armY = kRodY - 0.034f;
    for (int i = 0; i < 3; ++i) {
        float x = (i - 1) * kBracketX;
        MeshBuilder ros;
        ros.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.029f, 0.0f}, {0.030f, 0.002f}, {0.0295f, 0.005f}, {0.026f, 0.008f},
                              {0.018f, 0.0105f}, {0.010f, 0.012f}, {0.0075f, 0.013f}, {0.0075f, 0.018f}, {0.0f, 0.018f}}, 20);
        ros.transform(translate({x, armY, kWallZ}) * rotX(90.0f));
        m.b.append(ros);
        m.b.tube({{x, armY, kWallZ + 0.016f}, {x, armY, kFrontZ + 0.010f}}, 0.0058f, 12, true);
        m.b.sphere({x, armY, kFrontZ + 0.012f}, 0.0078f, 10, 6);
        // collars and the stems up to them
        float fR = kFrontR + 0.0042f, bR = kBackR + 0.0040f;
        ringX(m.b, {x, kRodY, kFrontZ}, fR, 0.0034f, 16, 6);
        ringX(m.b, {x, kRodY, kBackZ}, bR, 0.0030f, 14, 6);
        m.b.tube({{x, armY, kFrontZ}, {x, kRodY - fR - 0.002f, kFrontZ}}, 0.0040f, 10, false);
        m.b.tube({{x, armY, kBackZ}, {x, kRodY - bR - 0.002f, kBackZ}}, 0.0036f, 10, false);
        // grub screw under the front collar
        m.b.cylinder({x, kRodY - fR - 0.0055f, kFrontZ + 0.0035f}, 0.0018f, 0.0018f, 8);
    }

    // ---- Rings, hooks and clips (brass, emitted with the rod) ----
    uint32_t sheerSeed[2], drapeSeed[2];
    for (int k = 0; k < 2; ++k) {
        sheerSeed[k] = 100u + 37u * uint32_t(k) + (m.rng.next() % 50u);
        drapeSeed[k] = 300u + 41u * uint32_t(k) + (m.rng.next() % 50u);
    }
    for (int pnl = 0; pnl < 2; ++pnl) {
        float side = pnl ? 1.0f : -1.0f;
        // sheer: small rings on the back rod, wire hooks into the heading tape pockets
        for (int k = 0; k <= kPleats; ++k) {
            vec3 top = sheerPoint(float(k) / kPleats, 0.0f, side, sheerSeed[pnl]);
            float x = top.x;
            float ringR = kBackR + 0.0052f, ringr = 0.0017f;
            float cy = kRodY + kBackR - (ringR - ringr);
            ringX(m.b, {x, cy, kBackZ}, ringR, ringr, 12, 4);
            float yb = cy - ringR - ringr;
            m.b.tube({{x, yb + 0.0025f, kBackZ}, {x, yb - 0.003f, kBackZ}, {x, kSheerTop - 0.004f, top.z + 0.0025f},
                      {x, kSheerTop - 0.016f, top.z + 0.0025f}}, 0.0010f, 4, true);
        }
        // drape: clip rings on the front rod at the valleys
        for (int k = 0; k <= kFronts; ++k) {
            float rs = k == 0 ? 0.0f : (k == kFronts ? 1.0f : loopCentreS(2 * k - 1));
            vec3 top = drapePoint(rs, 0.0f, side, drapeSeed[pnl]);
            float x = top.x;
            float ringR = kFrontR + 0.0080f, ringr = 0.0030f;
            float cy = kRodY + kFrontR - (ringR - ringr);
            ringX(m.b, {x, cy, kFrontZ}, ringR, ringr, 14, 5);
            float yb = cy - ringR - ringr;
            ringZ(m.b, {x, yb - 0.0035f, kFrontZ}, 0.0042f, 0.0011f, 8, 3);
            // spring clip: two jaws gripping the top hem, a small round head
            float cy0 = kDrapeTop - 0.012f, cy1 = yb - 0.0072f;
            m.b.roundedBox({x - 0.0050f, cy0, top.z - 0.0030f}, {x + 0.0050f, cy1, top.z + 0.0052f}, 0.0016f, 1);
            m.b.sphere({x, cy1 + 0.0005f, kFrontZ}, 0.0020f, 6, 4);
        }
    }
    // ---- Small brass details ----
    for (int i = 0; i < 3; ++i) {
        float x = (i - 1) * kBracketX;
        // two slotted screw heads in each rosette (slot direction differs per screw)
        for (int k = 0; k < 2; ++k) {
            float dy = k ? 0.0185f : -0.0185f;
            MeshBuilder sh;
            sh.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0032f, 0.0f}, {0.0031f, 0.0007f}, {0.0022f, 0.0016f}, {0.0f, 0.0019f}}, 10, false, false);
            sh.transform(translate({x, armY + dy, kWallZ + 0.0035f}) * rotX(90.0f));
            m.b.append(sh);
        }
    }
    for (int e = 0; e < 2; ++e) {
        float sx = e ? 1.0f : -1.0f;
        // stop rings on the front rod outside the outer brackets (keep the clip rings in)
        ringX(m.b, {sx * (kBracketX + 0.028f), kRodY, kFrontZ}, kFrontR + 0.0020f, 0.0022f, 16, 5);
        // tie-back hook on the wall at the outer edge, about 1.05 m up
        float hx = sx * (kFrontHalf - 0.05f);
        MeshBuilder hk;
        hk.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0110f, 0.0f}, {0.0112f, 0.0015f}, {0.0080f, 0.0040f}, {0.0040f, 0.0055f}, {0.0f, 0.0058f}}, 16);
        hk.transform(translate({hx, 1.05f, kWallZ}) * rotX(90.0f));
        m.b.append(hk);
        std::vector<vec3> arm;
        for (int i = 0; i <= 10; ++i) {
            float a = float(i) / 10.0f * 2.6f;
            arm.push_back({hx, 1.05f + 0.018f * (1.0f - std::cos(a)) * 0.6f, kWallZ + 0.005f + 0.026f * std::sin(std::fmin(a, 1.5707f)) + 0.004f * std::fmax(0.0f, a - 1.5707f)});
        }
        m.b.tube(arm, 0.0022f, 6, true);
        // D ring of the tie-back strap
        ringZ(m.b, {hx, 1.032f, kWallZ + 0.030f}, 0.0085f, 0.0014f, 12, 4);
    }
    // the draw rod (baton) hanging from the leading clip ring of the right drape
    {
        vec3 top = drapePoint(0.0f, 0.0f, 1.0f, drapeSeed[1]);
        float x = top.x - 0.012f;
        m.b.tube({{x, kRodY - 0.030f, kFrontZ + 0.012f}, {x + 0.006f, kRodY - 0.80f, kFrontZ + 0.030f}}, 0.0042f, 10, true);
        m.b.sphere({x, kRodY - 0.030f, kFrontZ + 0.012f}, 0.0052f, 8, 6);
        m.b.sphere({x + 0.006f, kRodY - 0.80f, kFrontZ + 0.030f}, 0.0060f, 8, 6);
    }
    m.emit(brassM);

    // ---- Sheers ----
    const int snu = 112, snv = 25;
    auto dOfS = [](float t) { return std::pow(t, 1.22f); };
    for (int pnl = 0; pnl < 2; ++pnl) {
        float side = pnl ? 1.0f : -1.0f;
        uint32_t seed = sheerSeed[pnl];
        uint32_t b0 = uint32_t(m.b.vertices.size());
        m.b.sheet(snu, snv, [&](float s, float t) {
            // s runs from the outer edge on the left panel, from the inner edge on the right
            // one, so both sheets have the same winding
            float ss = pnl ? s : 1.0f - s;
            return sheerPoint(ss, dOfS(t), side, seed);
        });
        for (int j = 0; j <= snv; ++j)
            for (int i = 0; i <= snu; ++i) {
                d3::gfx::Vertex& v = m.b.vertices[b0 + uint32_t(j * (snu + 1) + i)];
                v.u = float(i) / snu;  // left panel: mirrored weave
                v.v = dOfS(float(j) / snv);
            }
    }
    m.emit(sheerM, true);
    // weighted cord in the hem of each sheer
    for (int pnl = 0; pnl < 2; ++pnl) {
        float side = pnl ? 1.0f : -1.0f;
        std::vector<vec3> path;
        for (int i = 0; i <= snu / 2; ++i) {
            vec3 p = sheerPoint(float(i) / (snu / 2), 1.0f, side, sheerSeed[pnl]);
            path.push_back(p + vec3(0.0f, 0.0026f, 0.0f));
        }
        m.b.tube(path, 0.0021f, 5, true);
    }
    m.emit(cordM);

    // ---- Linen drapes ----
    const int dnu = 80, dnv = 38;
    auto dOfD = [](float t) { return std::pow(t, 1.3f); };
    for (int pnl = 0; pnl < 2; ++pnl) {
        float side = pnl ? 1.0f : -1.0f;
        uint32_t seed = drapeSeed[pnl];
        uint32_t b0 = uint32_t(m.b.vertices.size());
        m.b.sheet(dnu, dnv, [&](float s, float t) {
            float ss = pnl ? s : 1.0f - s;
            return drapePoint(ss, dOfD(t), side, seed);
        });
        const float L = kDrapeTop - kDrapeFloor;
        float off = pnl ? 0.37f : 0.11f;  // per-panel region of the weave
        for (int j = 0; j <= dnv; ++j)
            for (int i = 0; i <= dnu; ++i) {
                d3::gfx::Vertex& v = m.b.vertices[b0 + uint32_t(j * (dnu + 1) + i)];
                v.u = off + float(i) / dnu * kDrapeFlat;
                v.v = off * 0.7f + dOfD(float(j) / dnv) * L;
            }
        // hem thickness: rolled leading edge, side hem and bottom hem
        std::vector<vec3> lead, outer, hem;
        for (int j = 0; j <= dnv; ++j) {
            float d = dOfD(float(j) / dnv);
            vec3 a = drapePoint(0.0f, d, side, seed), b = drapePoint(1.0f, d, side, seed);
            lead.push_back(a + vec3(0.0f, 0.0f, 0.0010f));
            outer.push_back(b);
        }
        for (int i = 0; i <= dnu / 2; ++i) hem.push_back(drapePoint(float(i) / (dnu / 2), 1.0f, side, seed) + vec3(0.0f, 0.0026f, 0.0f));
        lead.front().y -= 0.004f;
        m.b.tube(lead, 0.0030f, 6, true);
        m.b.tube(outer, 0.0020f, 5, true);
        m.b.tube(hem, 0.0024f, 5, true);
    }
    // tie-back straps hanging loose from the wall hooks (linen, double-folded, stitched)
    for (int e = 0; e < 2; ++e) {
        float sx = e ? 1.0f : -1.0f;
        float hx = sx * (kFrontHalf - 0.05f);
        std::vector<vec3> st;
        for (int i = 0; i <= 14; ++i) {
            float t = float(i) / 14.0f;
            st.push_back({hx + sx * 0.010f * std::sin(t * 3.0f), 1.025f - 0.23f * t + 0.03f * t * t, kWallZ + 0.030f + 0.012f * std::sin(t * kPi)});
        }
        MeshBuilder s2;
        s2.tube(st, 0.0060f, 8, true);
        s2.transform(translate({hx, 0, kWallZ + 0.03f}) * scale(vec3(3.4f, 1.0f, 0.45f)) * translate({-hx, 0, -kWallZ - 0.03f}));
        m.b.append(s2);
    }
    // a hem stitch line 3 cm above the floor hem of each drape and a loose thread end
    for (int pnl = 0; pnl < 2; ++pnl) {
        float side = pnl ? 1.0f : -1.0f;
        std::vector<vec3> sl;
        const float d = 1.0f - 0.034f / (kDrapeTop - kDrapeFloor);
        for (int i = 0; i <= dnu / 2; ++i) sl.push_back(drapePoint(float(i) / (dnu / 2), d, side, drapeSeed[pnl]) + vec3(0.0f, 0.0f, 0.0013f));
        m.b.tube(sl, 0.0006f, 4, true);
        vec3 c = drapePoint(0.02f, 1.0f, side, drapeSeed[pnl]);
        m.b.tube({c + vec3(0, 0.003f, 0.002f), c + vec3(0.004f * side, -0.002f, 0.010f), c + vec3(0.010f * side, -0.0015f, 0.024f)}, 0.0004f, 4, true);
    }
    m.emit(linenM, true);

    // care label sewn into the back of the left drape's bottom hem (plain, no text), and
    // the hem weights' little sewn-in pockets on the sheers
    {
        vec3 c = drapePoint(0.96f, 1.0f, -1.0f, drapeSeed[0]);
        m.b.roundedBox({c.x - 0.012f, c.y + 0.004f, c.z - 0.006f}, {c.x + 0.012f, c.y + 0.050f, c.z - 0.0045f}, 0.0006f, 1);
        for (int pnl = 0; pnl < 2; ++pnl) {
            float side = pnl ? 1.0f : -1.0f;
            for (float s : {0.0f, 1.0f}) {
                vec3 q = sheerPoint(s, 1.0f, side, sheerSeed[pnl]);
                m.b.roundedBox({q.x - 0.007f, q.y + 0.003f, q.z - 0.0016f}, {q.x + 0.007f, q.y + 0.015f, q.z + 0.0016f}, 0.0014f, 2);
            }
        }
    }
    m.emit(cordM);
}
