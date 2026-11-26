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

    vec3 light = srgb(212, 150, 78), dark = srgb(184, 116, 52), fleckc = srgb(150, 92, 44);
    float k = clampf(0.30f + 0.35f * wave + 0.35f * (ring - 0.5f) + 0.15f * (ring2 - 0.5f) + 0.25f * (tone - 0.5f), 0.0f, 1.0f);
    vec3 c = light * (1.0f - k) + dark * k;
    c = c * (1.0f - 0.35f * fl) + fleckc * (0.35f * fl);
    c = c * (0.93f + 0.14f * cloud) * (0.97f + 0.06f * pore);

    // glue lines: hair-thin, slightly darker and glossier
    float seam = 1.0f - smooth(0.0f, 0.012f, std::fmin(sf, 1.0f - sf));
    c = c * (1.0f - 0.18f * seam);

    // worn lacquer: dull rubbed patches
    float wear = smooth(0.62f, 0.85f, pnoise(u * 6.0f, v * 6.0f, 6, 6, 4407) * 0.7f + pnoise(u * 24.0f, v * 24.0f, 24, 24, 4408) * 0.3f);
    float rough = 0.34f + 0.08f * (1.0f - wave) + 0.16f * wear + 0.04f * pore;
    height = clampf(0.55f + 0.20f * (pore - 0.5f) - 0.30f * seam + 0.10f * (wave - 0.5f), 0.0f, 1.0f);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.2f, 0.9f));
}
vec4 beechA(float u, float v) { float h; return beechSample(u, v, h); }
float beechAH(float u, float v) { float h; beechSample(u, v, h); return h; }
// Same wood with the grain along v (for parts whose mesh UV runs the other way).
vec4 beechB(float u, float v) { float h; return beechSample(v, u, h); }
float beechBH(float u, float v) { float h; beechSample(v, u, h); return h; }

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

// Profile (p = depth, 0 at the front face and negative inwards; q = height) extruded across x.
void profileBox(MeshBuilder& dst, const std::vector<vec2>& prof, float width, float x0, float y0, float zFront) {
    MeshBuilder t;
    t.extrude(prof, 0.0f, width);
    mat4 mm = mat4::identity();
    mm.c[0] = {0, 0, 1, 0};
    mm.c[1] = {1, 0, 0, 0};
    mm.c[2] = {0, 1, 0, 0};
    mm.c[3] = {x0, y0, zFront, 1};
    t.transform(mm);
    dst.append(t);
}

void arc(std::vector<vec2>& out, vec2 centre, float rx, float ry, float a0, float a1, int n) {
    for (int i = 0; i <= n; ++i) {
        float a = (a0 + (a1 - a0) * float(i) / float(n)) * kDegToRad;
        out.push_back({centre.x + rx * std::cos(a), centre.y + ry * std::sin(a)});
    }
}

// Drawer front: rounded outline with a concave finger scoop in the top front edge.
std::vector<vec2> frontProfile(float t, float h) {
    const float rc = 0.0035f;       // edge rounding
    const float sa = 0.0155f;       // scoop depth (into the thickness)
    const float sb = 0.030f;        // scoop height
    std::vector<vec2> p;
    arc(p, {-t + rc, rc}, rc, rc, 180.0f, 270.0f, 3);             // bottom back corner
    arc(p, {-rc, rc}, rc, rc, 270.0f, 360.0f, 3);                 // bottom front corner
    for (int i = 0; i <= 14; ++i) {                               // front face ends in the elliptic scoop
        float a = 0.5f * kPi * float(i) / 14.0f;
        p.push_back({-sa * std::sin(a), h - sb * std::cos(a)});
    }
    arc(p, {-t + rc, h - rc}, rc, rc, 90.0f, 180.0f, 3);          // top back corner
    return p;
}

}  // namespace

D3_MODEL(chest_of_drawers, "Solid beech chest of five drawers with finger-grip scoops", 0.95f, 0.80f, 0.48f) {
    using namespace showcase;
    const float W = 0.95f, H = 0.80f;
    (void)W;

    Material mA;
    mA.name = "chest_of_drawers/beech";
    mA.albedo = vec3(1.0f);
    mA.albedoTexture = m.texture("chest_of_drawers/beech", beechA, beechAH, 0.10f);
    mA.normalTexture = mA.albedoTexture;
    mA.uvScaleU = mA.uvScaleV = 1.0f / 0.6f;
    uint32_t wood = m.material(mA);

    Material mB = mA;
    mB.name = "chest_of_drawers/beech_v";
    mB.albedoTexture = m.texture("chest_of_drawers/beech_v", beechB, beechBH, 0.10f);
    mB.normalTexture = mB.albedoTexture;
    uint32_t woodV = m.material(mB);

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
    m.emit(rawWood);

    // ---- drawers -------------------------------------------------------------------
    const float thick = 0.022f;
    const int openIdx = 2;           // third from the bottom stands open
    const float openBy = 0.075f;
    for (int i = 0; i < 5; ++i) {
        float y0 = yBase + pitch * float(i) + 0.0015f;
        float h = pitch - 0.003f;
        float jitter = (i == openIdx) ? openBy : m.rng.range(-0.0012f, 0.0006f);
        float zf = zF + jitter;
        const float fw = 0.8775f * 2.0f;  // front width: +-0.4375
        (void)fw;
        profileBox(m.b, frontProfile(thick, h), 0.875f, -0.4375f, y0, zf);
        m.emit(woodV);

        // scoop ends: solid blocks so the groove is a carved slot with rounded ends
        for (int s = -1; s <= 1; s += 2) {
            float xa = s * 0.392f, xb = s * 0.4375f;
            float x0 = std::fmin(xa, xb), x1 = std::fmax(xa, xb);
            woodBox(m.b, {x0, y0 + h - 0.0305f, zf - thick}, {x1, y0 + h, zf + 0.0003f}, 0.0035f, 3, 0);
            m.emit(wood);
        }
    }
    // the open drawer's box: sides, back and bottom in raw plywood
    {
        float y0 = yBase + pitch * float(openIdx) + 0.0015f;
        float zf = zF + openBy - thick;       // back face of the front
        float zr = zB + 0.03f + openBy;       // rear end of the box
        float xo = 0.4275f, ti = 0.012f;
        float yb = y0 + 0.018f, yt = y0 + pitch - 0.028f;
        m.b.roundedBox({-xo, yb, zr}, {-xo + ti, yt, zf + 0.001f}, 0.002f, 2);
        m.b.roundedBox({xo - ti, yb, zr}, {xo, yt, zf + 0.001f}, 0.002f, 2);
        m.b.roundedBox({-xo, yb, zr}, {xo, yt, zr + ti}, 0.002f, 2);
        m.b.roundedBox({-xo, yb - 0.004f, zr}, {xo, yb + 0.006f, zf + 0.001f}, 0.002f, 2);
        m.emit(rawWood);
    }
}
