// Two-section laminated wardrobe (owner's room, corner by the window wall): 0.80 x 2.20 x
// 0.58 m. Light alder-coloured chipboard laminate with a subtle vertical wood print:
// two small doors above, two tall doors below, thin edge banding around every door,
// small steel bow handles, recessed plinth. y = 0 is the floor, the front faces +Z.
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

// Printed alder grain: the pattern repeats (a real laminate is a printed foil), grain
// runs along v (vertical on a standing board). `seed` gives a second, different cut.
vec4 laminate(float u, float v, uint32_t seed, float& height) {
    float broad = pnoise(u * 4.0f, v * 2.0f, 4, 2, seed + 1);                 // soft tonal bands
    float ring = pnoise(u * 14.0f, v * 3.0f, 14, 3, seed + 2);               // long cathedral streaks
    float rays = pnoise(u * 90.0f, v * 6.0f, 90, 6, seed + 3);               // vertical fibres
    float fine = pnoise(u * 150.0f, v * 16.0f, 150, 16, seed + 4);           // hair-thin grain lines
    float fleck = smooth(0.84f, 0.95f, pnoise(u * 60.0f, v * 40.0f, 60, 40, seed + 5));
    float wave = pnoise(u * 40.0f + 2.0f * ring, v * 2.0f, 40, 2, seed + 7);  // soft grain lines, no sin()
    vec3 light = srgb(228, 176, 122), mid = srgb(217, 158, 102), dark = srgb(200, 136, 86);
    float k = clampf(0.42f + 0.10f * (wave - 0.5f) + 0.22f * (ring - 0.5f) + 0.18f * (broad - 0.5f) + 0.08f * (rays - 0.5f), 0.0f, 1.0f);
    vec3 c = k < 0.5f ? light * (1.0f - 2.0f * k) + mid * (2.0f * k) : mid * (2.0f - 2.0f * k) + dark * (2.0f * k - 1.0f);
    c = c * (0.96f + 0.08f * fine) * (1.0f - 0.06f * fleck);
    // satin melamine: smooth with slightly rougher worn areas
    float wear = smooth(0.60f, 0.86f, pnoise(u * 5.0f, v * 7.0f, 5, 7, seed + 6));
    float rough = 0.40f + 0.06f * rays + 0.12f * wear + 0.03f * fine;
    height = clampf(0.5f + 0.12f * (fine - 0.5f) + 0.10f * (wave - 0.5f), 0.0f, 1.0f);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.25f, 0.8f));
}
vec4 lamA(float u, float v) { float h; return laminate(u, v, 5100, h); }
float lamAH(float u, float v) { float h; laminate(u, v, 5100, h); return h; }
vec4 lamB(float u, float v) { float h; return laminate(u, v, 5200, h); }
float lamBH(float u, float v) { float h; laminate(u, v, 5200, h); return h; }

// Box turned so that texture v runs along the model's Y on its +-X faces too.
void panel(MeshBuilder& dst, vec3 mn, vec3 mx, float r, int seg, int mode) {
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

// Satin-steel bow handle standing off the door (door surface at z = 0), length along y.
// The bow is an arch with a flat top; each end sits on a round rosette with a screw head.
void bowHandle(MeshBuilder& dst, vec3 at, float len) {
    float h = len * 0.5f, off = 0.024f;
    std::vector<vec3> path;
    const int n = 18;
    for (int i = 0; i <= n; ++i) {
        float a = float(i) / float(n);
        path.push_back({0.0f, -h + 2.0f * h * a, off * std::pow(std::sin(kPi * a), 0.42f)});
    }
    MeshBuilder t;
    t.tube(path, 0.0048f, 12, true);
    for (int s = -1; s <= 1; s += 2) {  // rosettes; cylinders stand along +Y, so turn them to +Z
        MeshBuilder c;
        c.cylinder({0, 0, 0}, 0.0105f, 0.0030f, 16);
        c.transform(translate({0, s * h, 0}) * rotX(90.0f));
        t.append(c);
        MeshBuilder d;  // low dome over the screw
        d.sphere({0, 0, 0}, 0.0062f, 10, 5);
        d.transform(translate({0, s * h, 0.0030f}) * scale({1.0f, 1.0f, 0.35f}));
        t.append(d);
    }
    t.transform(translate(at));
    dst.append(t);
}

// Shifts the texture coordinates of everything in `mb` so each part gets a different cut of
// the printed grain (a real wardrobe is cut from several boards).
void shiftUv(MeshBuilder& mb, float du, float dv) {
    for (auto& v : mb.vertices) { v.u += du; v.v += dv; }
}
}  // namespace

D3_MODEL(wardrobe, "Two-section alder-laminate wardrobe, four doors with bow handles", 0.80f, 2.20f, 0.58f) {
    using namespace showcase;
    const float W = 0.80f, H = 2.20f, D = 0.58f;
    const float zF = D * 0.5f, zB = -D * 0.5f;

    Material ma;
    ma.name = "wardrobe/lamA";
    ma.albedo = vec3(1.0f);
    ma.albedoTexture = m.texture("wardrobe/lamA", lamA, lamAH, 0.04f);
    ma.normalTexture = ma.albedoTexture;
    ma.uvScaleU = ma.uvScaleV = 1.0f / 0.8f;
    uint32_t lamAm = m.material(ma);
    Material mb = ma;
    mb.name = "wardrobe/lamB";
    mb.albedoTexture = m.texture("wardrobe/lamB", lamB, lamBH, 0.04f);
    mb.normalTexture = mb.albedoTexture;
    uint32_t lamBm = m.material(mb);

    Material band;
    band.name = "wardrobe/banding";
    band.albedo = srgb(150, 98, 60);
    band.roughness = 0.5f;
    uint32_t bandM = m.material(band);

    Material plain;
    plain.name = "wardrobe/carcass";
    plain.albedo = srgb(204, 150, 100);
    plain.roughness = 0.6f;
    uint32_t carc = m.material(plain);

    Material backM;
    backM.name = "wardrobe/back";
    backM.albedo = srgb(150, 124, 92);
    backM.roughness = 0.85f;
    uint32_t backId = m.material(backM);

    Material steel;
    steel.name = "wardrobe/steel";
    steel.albedo = vec3(0.66f, 0.66f, 0.64f);
    steel.metallic = 1.0f;
    steel.roughness = 0.30f;
    uint32_t steelM = m.material(steel);

    const float t = 0.018f;                 // board thickness
    const float zDoor = zF - t;             // back face of the doors
    const float yPlinth = 0.035f;

    // ---- carcass ---------------------------------------------------------------------
    panel(m.b, {-W / 2, 0.0f, zB}, {-W / 2 + t, H, zDoor}, 0.0025f, 2, -1);
    shiftUv(m.b, 0.13f, 0.41f);
    m.emit(lamAm);
    panel(m.b, {W / 2 - t, 0.0f, zB}, {W / 2, H, zDoor}, 0.0025f, 2, +1);
    shiftUv(m.b, 0.47f, 0.05f);
    m.emit(lamBm);
    // top, bottom and the board between the sections (plain), plinth kick recessed
    m.b.roundedBox({-W / 2 + t, H - t, zB}, {W / 2 - t, H, zDoor}, 0.002f, 1);
    m.b.roundedBox({-W / 2 + t, yPlinth, zB}, {W / 2 - t, yPlinth + t, zDoor}, 0.002f, 1);
    m.b.roundedBox({-W / 2 + t, 1.610f, zB}, {W / 2 - t, 1.610f + t, zDoor}, 0.002f, 1);
    m.emit(carc);
    // plinth: a recessed kick board
    m.b.roundedBox({-W / 2 + t, 0.0f, zF - 0.075f}, {W / 2 - t, yPlinth + 0.002f, zF - 0.055f}, 0.002f, 1);
    m.emit(carc);
    // dark interior seen through the door gaps
    Material sh;
    sh.name = "wardrobe/gap";
    sh.albedo = srgb(30, 22, 16);
    sh.roughness = 0.9f;
    m.b.box({-W / 2 + t, yPlinth + t, zDoor - 0.004f}, {W / 2 - t, H - t, zDoor - 0.002f});
    m.emit(m.material(sh));
    m.b.box({-W / 2 + t, yPlinth + t, zB}, {W / 2 - t, H - t, zB + 0.006f});
    m.emit(backId);

    // ---- doors -----------------------------------------------------------------------
    struct Door { float x0, x1, y0, y1; bool useB; };
    const float gap = 0.0036f;
    const float yLow0 = yPlinth + 0.002f, yLow1 = 1.612f, yUp0 = 1.622f, yUp1 = H - 0.004f;
    Door doors[4] = {
        {-W / 2, -gap * 0.5f, yLow0, yLow1, false}, {gap * 0.5f, W / 2, yLow0, yLow1, true},
        {-W / 2, -gap * 0.5f, yUp0, yUp1, true},    {gap * 0.5f, W / 2, yUp0, yUp1, false},
    };
    const float bw = 0.0022f;  // visible banding width on the door face (the edge strip itself)
    float doorZ[4];
    for (int i = 0; i < 4; ++i) {
        Door d = doors[i];
        // hanging tolerance: slight offsets and a hair of tilt, so the doors are not machine-perfect
        float dy = m.rng.range(-0.0010f, 0.0010f);
        float dz = m.rng.range(-0.0008f, 0.0006f);
        float tilt = m.rng.range(-0.10f, 0.10f);
        doorZ[i] = dz;
        d.y0 += dy; d.y1 += dy;
        float z0 = zDoor, z1 = zF;
        float cx = 0.5f * (d.x0 + d.x1), cy = 0.5f * (d.y0 + d.y1);
        mat4 hang = translate({cx, cy, dz}) * rotZ(tilt) * translate({-cx, -cy, 0.0f});
        // banded edge frame (the door's cut edges) and the laminate face inside it
        m.b.roundedBox({d.x0, d.y0, z0}, {d.x1, d.y1, z1 - 0.0004f}, 0.0015f, 2);
        m.b.transform(hang);
        m.emit(bandM);
        panel(m.b, {d.x0 + bw, d.y0 + bw, z0}, {d.x1 - bw, d.y1 - bw, z1}, 0.0008f, 1, 0);
        shiftUv(m.b, 0.17f * float(i) + 0.05f, 0.31f * float(i));
        m.b.transform(hang);
        m.emit(d.useB ? lamBm : lamAm);
    }

    // ---- handles ---------------------------------------------------------------------
    const float hx = 0.036f;
    const float yLowH = 1.020f, yUpH = 1.715f;
    for (int i = 0; i < 4; ++i) {
        bool lower = i < 2, left = (i % 2) == 0;
        float x = left ? -hx : hx, y = lower ? yLowH : yUpH;
        MeshBuilder hb;
        bowHandle(hb, {0, 0, 0}, lower ? 0.105f : 0.090f);
        hb.transform(translate({x, y, zF + doorZ[i]}));
        m.b.append(hb);
    }
    m.emit(steelM);
}
