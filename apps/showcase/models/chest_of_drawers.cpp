// Solid beech chest of five drawers (owner's room, by the door wall): 0.95 x 0.80 x 0.48 m.
// Lacquered orange-golden beech glued up from narrow strips, plinth, top that overhangs
// on all sides with rounded edges, and a carved finger-grip scoop along the top of every
// drawer front. One drawer stands slightly open and shows its box. y = 0 is the floor,
// the front faces +Z.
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

// Value noise with independent periods along both axes (tileable and stretchable).
float pnoise(float x, float y, int px, int py, uint32_t seed) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - float(xi), fy = y - float(yi);
    auto wx = [&](int a) { return ((a % px) + px) % px; };
    auto wy = [&](int a) { return ((a % py) + py) % py; };
    auto h = [&](int a, int b) { return float(ihash(wx(a), wy(b), seed) & 0xffff) / 65535.0f; };
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    float a = h(xi, yi), b = h(xi + 1, yi), c = h(xi, yi + 1), d = h(xi + 1, yi + 1);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}

constexpr int kStrips = 8;  // glued strips per tile (tile = 0.6 m -> 7.5 cm strips)

// Grain runs along u; strips are stacked along v. Returns glue-line factor in `seam`.
vec4 beechSample(float u, float v, float& height) {
    float sv = v * float(kStrips);
    int strip = int(std::floor(sv));
    float sf = sv - float(strip);
    uint32_t sh = ihash(((strip % kStrips) + kStrips) % kStrips, 7, 4401);
    float tone = float(sh & 0xff) / 255.0f;           // per-strip tone
    float shift = float((sh >> 8) & 0xff) / 255.0f;   // per-strip grain phase

    // long soft streaks (growth rings seen tangentially) and fine pores
    float ring = pnoise(u * 3.0f + shift * 3.0f, v * 90.0f, 3, 90, 4402);
    float ring2 = pnoise(u * 6.0f + shift * 6.0f, v * 210.0f, 6, 210, 4403);
    float pore = pnoise(u * 90.0f, v * 420.0f, 90, 420, 4404);
    float wave = 0.5f + 0.5f * std::sin((v * 160.0f + ring * 5.0f + shift * 6.0f) * 1.0f);
    // medullary flecks: short dark dashes typical of beech
    float fleck = pnoise(u * 70.0f + shift * 70.0f, v * 34.0f, 70, 34, 4405);
    float fl = smooth(0.80f, 0.93f, fleck);
    float cloud = pnoise(u * 3.0f, v * 3.0f, 3, 3, 4406);  // large soft colour variation

    vec3 light = srgb(214, 146, 70), dark = srgb(180, 106, 44), fleckc = srgb(146, 86, 38);
    float k = clampf(0.34f + 0.28f * wave + 0.30f * (ring - 0.5f) + 0.12f * (ring2 - 0.5f) + 0.16f * (tone - 0.5f), 0.0f, 1.0f);
    vec3 c = light * (1.0f - k) + dark * k;
    c = c * (1.0f - 0.35f * fl) + fleckc * (0.35f * fl);
    c = c * (0.93f + 0.14f * cloud) * (0.97f + 0.06f * pore);

    // glue lines: hair-thin, slightly darker and glossier
    float seam = 1.0f - smooth(0.0f, 0.012f, std::fmin(sf, 1.0f - sf));
    c = c * (1.0f - 0.09f * seam);

    // worn lacquer: dull rubbed patches
    float wear = smooth(0.62f, 0.85f, pnoise(u * 6.0f, v * 6.0f, 6, 6, 4407) * 0.7f + pnoise(u * 24.0f, v * 24.0f, 24, 24, 4408) * 0.3f);
    // hairline scratches in the lacquer: short pale streaks along the grain in a few areas
    float scr = smooth(0.90f, 0.985f, pnoise(u * 16.0f, v * 700.0f, 16, 700, 4409)) * smooth(0.45f, 0.75f, pnoise(u * 4.0f, v * 4.0f, 4, 4, 4410));
    c = c * (1.0f + 0.10f * scr);
    float rough = 0.34f + 0.12f * scr + 0.08f * (1.0f - wave) + 0.16f * wear + 0.04f * pore;
    height = clampf(0.55f + 0.035f * (pore - 0.5f) - 0.30f * seam + 0.012f * (wave - 0.5f) + 0.02f * (ring - 0.5f), 0.0f, 1.0f);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.2f, 0.9f));
}
vec4 beechA(float u, float v) { float h; return beechSample(u, v, h); }
float beechAH(float u, float v) { float h; beechSample(u, v, h); return h; }
// Box turned about Y so that the grain (texture u) of its faces runs horizontally.
// mode 0: plain; +1 / -1: built in a frame rotated by +-90 degrees.
void woodBox(MeshBuilder& dst, vec3 mn, vec3 mx, float r, int seg, int mode) {
    MeshBuilder t;
    if (mode == 0) {
        t.roundedBox(mn, mx, r, seg);
    } else if (mode > 0) {
        t.roundedBox({-mx.z, mn.y, mn.x}, {-mn.z, mx.y, mx.x}, r, seg);
        t.transform(rotateY(0.5f * kPi));
    } else {
        t.roundedBox({mn.z, mn.y, -mx.x}, {mx.z, mx.y, -mn.x}, r, seg);
        t.transform(rotateY(-0.5f * kPi));
    }
    dst.append(t);
}

// One point of a drawer-front cross-section: depth behind the front plane, height above the
// bottom edge, and whether the finger groove fades out towards the ends of the front.
struct ProfPt { float d, y; bool groove; };

// Cross-section of a drawer front, bottom to top: bottom face, rounded corner, flat front,
// the finger groove (a half-ellipse cove), the rounded lip and the top face.
std::vector<ProfPt> frontSection(float thick, float h, float grooveY, float grooveH, float grooveD) {
    std::vector<ProfPt> p;
    p.push_back({thick - 0.002f, 0.0f, false});
    p.push_back({0.010f, 0.0f, false});
    const float rb = 0.0045f;
    for (int i = 0; i <= 4; ++i) {
        float a = 0.5f * kPi * float(i) / 4.0f;
        p.push_back({rb * (1.0f - std::sin(a)), rb * (1.0f - std::cos(a)), false});
    }
    p.push_back({0.0f, grooveY * 0.5f, false});
    for (int i = 0; i <= 16; ++i) {
        float th = (-0.5f + float(i) / 16.0f) * kPi;
        p.push_back({grooveD * std::cos(th), grooveY + 0.5f * grooveH * (1.0f + std::sin(th)), true});
    }
    const float rt = 0.0065f, yt = h - rt;
    p.push_back({0.0f, yt - 0.003f, false});
    for (int i = 0; i <= 5; ++i) {
        float a = 0.5f * kPi * float(i) / 5.0f;
        p.push_back({rt * (1.0f - std::cos(a)), yt + rt * std::sin(a), false});
    }
    p.push_back({thick - 0.002f, h, false});
    return p;
}

// Builds a drawer front as one lofted surface: the groove has soft, rounded run-outs at both
// ends, like a ball-end router cut. The surface is closed from behind by the caller.
void drawerFront(MeshBuilder& dst, float halfW, float y0, float zFront, float thick, float h, float xShift,
                 float uOff, float vOff) {
    const float grooveY = 0.097f, grooveH = 0.028f, grooveD = 0.0175f;
    std::vector<ProfPt> pr = frontSection(thick, h, grooveY, grooveH, grooveD);
    // columns: dense towards the ends where the groove fades out
    const float colAbs[] = {0.0f, 0.18f, 0.32f, 0.366f, 0.382f, 0.395f, 0.407f, 0.419f, 0.4285f};
    std::vector<float> cols;
    for (int i = 8; i >= 1; --i) cols.push_back(-colAbs[i]);
    for (int i = 0; i <= 8; ++i) cols.push_back(colAbs[i]);
    cols.front() = -halfW;
    cols.back() = halfW;
    const int nu = int(cols.size()) - 1, nv = int(pr.size()) - 1;
    const float xe0 = 0.372f, xe1 = 0.428f;
    MeshBuilder t;
    t.sheet(nu, nv, [&](float s, float q) {
        float fi = s * float(nu), fj = q * float(nv);
        int i = std::min(nu - 1, int(std::floor(fi + 1e-4f))), j = std::min(nv - 1, int(std::floor(fj + 1e-4f)));
        float fx = clampf(fi - float(i), 0.0f, 1.0f), fy = clampf(fj - float(j), 0.0f, 1.0f);
        float x = cols[size_t(i)] + (cols[size_t(i) + 1] - cols[size_t(i)]) * fx;
        auto fade = [&](float xx) { float k = clampf((std::fabs(xx) - xe0) / (xe1 - xe0), 0.0f, 1.0f); return 1.0f - k * k * (3.0f - 2.0f * k); };
        const ProfPt& A = pr[size_t(j)];
        const ProfPt& B = pr[size_t(j) + 1];
        float dA = A.groove ? A.d * fade(x) : A.d, dB = B.groove ? B.d * fade(x) : B.d;
        float d = dA + (dB - dA) * fy, y = A.y + (B.y - A.y) * fy;
        return vec3(x + xShift, y0 + y, zFront - d);
    });
    for (auto& v : t.vertices) { v.u += uOff; v.v += vOff; }
    dst.append(t);
}

}  // namespace

D3_MODEL(chest_of_drawers, "Solid beech chest of five drawers with finger-grip scoops", 0.95f, 0.80f, 0.48f) {
    using namespace showcase;
    const float W = 0.95f, H = 0.80f;
    (void)W;

    Material mA;
    mA.name = "chest_of_drawers/beech";
    mA.albedo = vec3(1.0f);
    mA.albedoTexture = m.texture("chest_of_drawers/beech", beechA, beechAH, 0.06f);
    mA.normalTexture = mA.albedoTexture;
    mA.uvScaleU = mA.uvScaleV = 1.0f / 0.6f;
    uint32_t wood = m.material(mA);

    Material raw;
    raw.name = "chest_of_drawers/raw";
    raw.albedo = srgb(186, 146, 96);
    raw.roughness = 0.72f;
    uint32_t rawWood = m.material(raw);

    Material back;
    back.name = "chest_of_drawers/hardboard";
    back.albedo = srgb(120, 92, 62);
    back.roughness = 0.85f;
    uint32_t hard = m.material(back);

    Material jm;
    jm.name = "chest_of_drawers/jersey";
    jm.albedo = srgb(46, 48, 54);
    jm.roughness = 0.95f;
    uint32_t jersey = m.material(jm);

    Material sh;
    sh.name = "chest_of_drawers/shelf_edge";
    sh.albedo = srgb(58, 38, 22);
    sh.roughness = 0.7f;
    uint32_t shelfEdge = m.material(sh);

    // ---- carcass -----------------------------------------------------------------
    const float yBase = 0.06f, yTop = 0.775f;
    const float zF = 0.225f, zB = -0.225f;
    const float xs = 0.462f, xi = 0.440f;
    // plinth
    woodBox(m.b, {-0.452f, 0.0f, -0.215f}, {0.452f, yBase + 0.004f, zF - 0.012f}, 0.004f, 2, 0);
    m.emit(wood);
    // sides (grain horizontal)
    woodBox(m.b, {-xs, yBase, zB}, {-xi, yTop + 0.004f, zF}, 0.004f, 2, -1);
    woodBox(m.b, {xi, yBase, zB}, {xs, yTop + 0.004f, zF}, 0.004f, 2, +1);
    m.emit(wood);
    // top board: overhangs 13 mm at the sides and 15 mm front and back, rounded edges
    woodBox(m.b, {-0.475f, yTop, -0.24f}, {0.475f, H, 0.24f}, 0.009f, 4, +1);
    m.emit(wood);
    // inner structure: hardboard back, shelves between drawers, runner side rails
    m.b.box({-xi, yBase, zB}, {xi, yTop, zB + 0.008f});
    m.emit(hard);
    const float pitch = (yTop - yBase) / 5.0f;
    for (int i = 0; i <= 5; ++i) {
        float y = yBase + pitch * float(i);
        float t = (i == 0 || i == 5) ? 0.012f : 0.010f;
        m.b.box({-xi, y - t * 0.5f, zB + 0.008f}, {xi, y + t * 0.5f, zF - 0.026f});
    }
    m.emit(shelfEdge);

    // ---- drawers -------------------------------------------------------------------
    const float thick = 0.022f;
    const int openIdx = 2;           // third from the bottom stands open
    const float openBy = 0.048f;
    float frontZ[5];
    for (int i = 0; i < 5; ++i) {
        float y0 = yBase + pitch * float(i) + 0.0025f + m.rng.range(-0.0005f, 0.0005f);
        float h = pitch - 0.005f;
        float jitter = (i == openIdx) ? openBy : m.rng.range(-0.0013f, 0.0005f);
        float xj = m.rng.range(-0.0008f, 0.0008f);
        float zf = zF + jitter;
        frontZ[i] = zf;
        const float halfW = 0.4375f;
        // lofted skin (front, groove, lip, top and bottom faces); every drawer has its own grain
        drawerFront(m.b, halfW, y0, zf, thick, h, xj, m.rng.range(0.0f, 0.6f), m.rng.range(0.0f, 0.6f));
        m.emit(wood);
        // solid core behind the skin: behind the groove, the flat lower part and the end blocks
        const float eps = 0.0007f;
        woodBox(m.b, {-halfW + xj, y0 + 0.002f, zf - thick + 0.0006f}, {halfW + xj, y0 + h - 0.002f, zf - 0.0175f - eps}, 0.0015f, 1, 0);
        woodBox(m.b, {-halfW + xj, y0 + 0.002f, zf - thick + 0.0006f}, {halfW + xj, y0 + 0.095f, zf - eps}, 0.0015f, 1, 0);
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            float xa = sgn * 0.414f + xj, xb = sgn * halfW + xj;
            woodBox(m.b, {std::fmin(xa, xb), y0 + 0.0015f, zf - thick + 0.0006f}, {std::fmax(xa, xb), y0 + h - 0.0015f, zf - eps}, 0.0018f, 1, 0);
        }
        m.emit(wood);
    }
    // the open drawer's box: plywood sides, back and bottom, with two folded dark T-shirts
    {
        float y0 = yBase + pitch * float(openIdx) + 0.0025f;
        float zf = frontZ[openIdx] - thick;       // back face of the front
        float zr = zB + 0.03f + openBy;           // rear end of the box
        float xo = 0.4275f, ti = 0.012f;
        float yb = y0 + 0.014f, yt = y0 + pitch - 0.030f;
        m.b.roundedBox({-xo, yb, zr}, {-xo + ti, yt, zf + 0.001f}, 0.002f, 2);
        m.b.roundedBox({xo - ti, yb, zr}, {xo, yt, zf + 0.001f}, 0.002f, 2);
        m.b.roundedBox({-xo, yb, zr}, {xo, yt, zr + ti}, 0.002f, 2);
        m.b.roundedBox({-xo + ti, yb + 0.004f, zr + ti}, {xo - ti, yb + 0.0095f, zf + 0.001f}, 0.0015f, 1);
        m.emit(rawWood);
        // dark jersey, soft folded stacks
        m.b.roundedBox({-0.36f, yb + 0.0095f, zf - 0.30f}, {-0.08f, yb + 0.075f, zf - 0.02f}, 0.025f, 4);
        m.b.roundedBox({-0.03f, yb + 0.0095f, zf - 0.28f}, {0.30f, yb + 0.060f, zf - 0.03f}, 0.022f, 4);
        m.b.transform(translate({0.0f, 0.0f, 0.0f}) * rotateY(0.05f));
        m.emit(jersey);
    }
}
