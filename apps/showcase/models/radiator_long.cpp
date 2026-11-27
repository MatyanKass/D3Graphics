// Long white aluminium sectional radiator (under the window): 13 sections of
// 80 mm, 580 mm tall, 80 mm deep. Flat front plates separated by dark slits, an open
// lattice band with louvre slats under hooded half-cylinder caps (the top collector is cut
// per section), angular tabs at the back, a thermostatic angle valve with a white ribbed
// head and grey ring, a lock-shield return fitting, blind plugs and an air vent on the
// other end.
// The valve end is at -X: with the room's 180-degree turn it ends up at the outer (window
// wall right-hand) end, as is common.
// Origin: bottom centre of the body (placed 12 cm above the floor; pipes reach y = -0.12).
#include <algorithm>

#include "model.h"

namespace {
using namespace showcase;

constexpr int kSections = 13;
constexpr float kPitch = 0.08f;
constexpr float kHeight = 0.58f;
constexpr float kPlateHalf = 0.0388f;

float aniso(float u, float v, int fu, int fv, uint32_t seed, int period) {
    return noise2(u * float(fu), v * float(fv), seed, period);
}

// Factory powder coat: warm white, two-scale orange peel (~2 mm and ~5 mm), slow yellowing,
// faint vertical convection streaks, greasy satin smudges (touch marks), dull dusty mottling
// and rare primer-grey chips. Opacity channel = an uneven, domain-warped dust film mask used
// by the alpha-masked dust layer on the hood tops (the paint itself ignores it).
float peelH(float u, float v) {
    return 0.65f * fbm2(u * 100.0f, v * 100.0f, 8101, 3, 100) + 0.35f * noise2(u * 256.0f, v * 256.0f, 8108, 256);
}
float chipMask(float u, float v) {
    float chip = noise2(u * 150.0f, v * 150.0f, 8106, 150);
    chip = chip * 0.7f + 0.3f * noise2(u * 600.0f, v * 600.0f, 8107, 600);
    return clampf((chip - 0.87f) * 12.0f, 0.0f, 0.6f);
}
vec4 paintAlbedo(float u, float v) {
    float peel = peelH(u, v);
    float grime = fbm2(u * 6.0f, v * 6.0f, 8102, 4, 6);
    float fine = noise2(u * 256.0f, v * 256.0f, 8103, 256);
    float streak = aniso(u, v, 48, 6, 8104, 6) * 0.6f + aniso(u, v, 96, 12, 8105, 12) * 0.4f;
    float smudge = fbm2(u * 20.0f + 0.4f * grime, v * 20.0f, 8109, 3, 20);
    float mottle = fbm2(u * 40.0f, v * 40.0f, 8110, 3, 40);
    vec3 c = srgb(232, 231, 226);
    vec3 yel = srgb(224, 214, 188);
    float y = clampf((grime - 0.46f) * 1.6f, 0.0f, 1.0f);
    c = c * (1.0f - 0.32f * y) + yel * (0.32f * y);
    float dust = clampf((streak - 0.56f) * 2.2f, 0.0f, 1.0f);
    vec3 grey = srgb(196, 192, 184);
    c = c * (1.0f - 0.10f * dust) + grey * (0.10f * dust);
    c = c * (0.965f + 0.03f * peel + 0.015f * fine + 0.02f * (mottle - 0.5f));
    float sm = clampf((smudge - 0.60f) * 4.0f, 0.0f, 1.0f);   // greasy satin touch marks
    float rough = 0.36f + 0.10f * peel + 0.08f * y + 0.14f * dust + 0.06f * (mottle - 0.5f) - 0.12f * sm;
    float k = chipMask(u, v);
    c = c * (1.0f - k) + vec3(0.42f, 0.42f, 0.43f) * k;
    rough = rough * (1.0f - k) + 0.65f * k;
    return vec4(c.x, c.y, c.z, clampf(rough, 0.18f, 0.8f));
}
float paintHeight(float u, float v) {
    float h = 0.5f + 0.55f * (peelH(u, v) - 0.5f);
    h -= 0.25f * chipMask(u, v);
    return h;
}
float dustOpacity(float u, float v) {
    float w = fbm2(u * 8.0f, v * 8.0f, 8121, 3, 8);
    float d = fbm2(u * 30.0f + 1.5f * w, v * 30.0f + 1.5f * w, 8122, 4, 30);
    float f = noise2(u * 180.0f, v * 180.0f, 8123, 180);
    return clampf((d - 0.53f) * 7.0f + 0.4f * (f - 0.5f), 0.0f, 1.0f);
}

// Nickel-plated brass valve fittings: pale yellow, tarnish blotches, turning marks around
// the axis (v runs along lathe parts), duller on the worn spots.
vec4 brassAlbedo(float u, float v) {
    float blot = fbm2(u * 8.0f, v * 8.0f, 8111, 4, 8);
    float ring = noise2(u * 48.0f, v * 400.0f, 8112, 48);
    float scr = noise2(u * 256.0f, v * 256.0f, 8113, 256);
    float spot = fbm2(u * 24.0f, v * 24.0f, 8114, 3, 24);
    vec3 c = vec3(0.80f, 0.74f, 0.60f);
    float t = clampf((blot - 0.42f) * 1.8f, 0.0f, 1.0f);
    c = c * (1.0f - 0.25f * t) + vec3(0.55f, 0.48f, 0.38f) * (0.25f * t);
    float pol = clampf((spot - 0.62f) * 4.0f, 0.0f, 1.0f);   // thumb-polished spots
    c = c * (0.93f + 0.07f * ring + 0.03f * scr + 0.04f * pol);
    return vec4(c.x, c.y, c.z, clampf(0.24f + 0.26f * t + 0.12f * ring - 0.12f * pol, 0.1f, 0.7f));
}
float brassHeight(float u, float v) {
    return 0.5f + 0.35f * (noise2(u * 48.0f, v * 400.0f, 8112, 48) - 0.5f) + 0.15f * (noise2(u * 256.0f, v * 256.0f, 8113, 256) - 0.5f);
}

// Lathe along +X (dir = 1) or -X (dir = -1) starting at `at`; profile = (radius, offset).
void latheX(MeshBuilder& dst, vec3 at, const std::vector<vec2>& prof, int seg, float dir = 1.0f, bool cb = false, bool ct = false) {
    MeshBuilder t;
    t.lathe(vec3(0), prof, seg, cb, ct);
    t.transform(translate(at) * rotZ(-90.0f * dir));
    dst.append(t);
}
void hexNutX(MeshBuilder& dst, vec3 at, float r, float len, float dir = 1.0f) {
    MeshBuilder t;
    t.cylinder(vec3(0), r, len, 6);
    t.transform(translate(at) * rotZ(-90.0f * dir));
    dst.append(t);
}

// Hooded cap: the part of the top collector that belongs to one section. Profile is an
// arc of a thin shell (outer radius R, wall w) seen from the end, extruded along X.
void hoodX(MeshBuilder& dst, float x0, float x1, float yc, float zc, float R, float w, float a0, float a1, int n, bool flip) {
    std::vector<vec2> poly;
    for (int i = 0; i <= n; ++i) {
        float a = lerpf(a0, a1, float(i) / n) * kDegToRad;
        poly.push_back(vec2(zc + R * std::cos(a), yc + R * std::sin(a)));
    }
    for (int i = n; i >= 0; --i) {
        float a = lerpf(a0, a1, float(i) / n) * kDegToRad;
        poly.push_back(vec2(zc + (R - w) * std::cos(a), yc + (R - w) * std::sin(a)));
    }
    if (flip) std::reverse(poly.begin(), poly.end());
    MeshBuilder t;
    t.extrude(poly, x0, x1);
    mat4 p = mat4::identity();  // (px, y, pz) -> (x = y, y = pz, z = px)
    p.c[0] = {0, 0, 1, 0};
    p.c[1] = {1, 0, 0, 0};
    p.c[2] = {0, 1, 0, 0};
    t.transform(p);
    dst.append(t);
}
}  // namespace

D3_MODEL(radiator_long, "13-section white aluminium radiator with thermostatic valve", 1.04f, 0.58f, 0.08f) {
    using namespace showcase;
    Material paintM;
    paintM.name = "radiator_long/paint";
    paintM.albedo = vec3(1.0f);
    paintM.albedoTexture = m.texture("radiator_long/paint", paintAlbedo, paintHeight, 0.03f, dustOpacity);
    paintM.normalTexture = paintM.albedoTexture;
    paintM.uvScaleU = paintM.uvScaleV = 1.0f / 0.5f;
    uint32_t paint = m.material(paintM);

    Material brassM;
    brassM.name = "radiator_long/brass";
    brassM.albedo = vec3(1.0f);
    brassM.metallic = 1.0f;
    brassM.albedoTexture = m.texture("radiator_long/brass", brassAlbedo, brassHeight, 0.25f);
    brassM.normalTexture = brassM.albedoTexture;
    brassM.uvScaleU = brassM.uvScaleV = 1.0f / 0.25f;
    uint32_t brass = m.material(brassM);

    Material darkM;
    darkM.name = "radiator_long/dark";
    darkM.albedo = srgb(52, 52, 54);
    darkM.roughness = 0.8f;
    uint32_t dark = m.material(darkM);

    Material whiteM;  // thermostat head plastic
    whiteM.name = "radiator_long/plastic";
    whiteM.albedo = srgb(228, 228, 224);
    whiteM.roughness = 0.38f;
    uint32_t plastic = m.material(whiteM);

    Material greyM;
    greyM.name = "radiator_long/ring";
    greyM.albedo = srgb(122, 124, 128);
    greyM.roughness = 0.45f;
    uint32_t ring = m.material(greyM);

    const float W = kSections * kPitch, hx = W * 0.5f;
    const float vd = -1.0f;                // side of the valve end (-X)
    const float fd = -vd;                  // the free end
    const float portTop = 0.540f, portBot = 0.040f;
    const float plateTop = 0.455f;
    const float hoodR = 0.030f, hoodZc = 0.010f;
    auto X = [&](float o) { return vd * (hx + o); };   // x at offset `o` past the valve end
    auto XF = [&](float o) { return fd * (hx + o); };  // same at the free end

    // ---- sections ------------------------------------------------------------
    for (int i = 0; i < kSections; ++i) {
        float cx = -hx + (i + 0.5f) * kPitch;
        float j1 = (noise2(float(i) * 3.7f, 1.3f, 8201) - 0.5f) * 0.0012f;  // casting tolerance
        float j2 = (noise2(float(i) * 5.1f, 7.9f, 8202) - 0.5f) * 0.0010f;
        // front plate, rear plate
        const float jz = (noise2(float(i) * 2.3f, 4.1f, 8203) - 0.5f) * 0.0009f;  // assembly wobble
        m.b.roundedBox({cx - kPlateHalf, 0.036f + j2, 0.024f + jz}, {cx + kPlateHalf, plateTop + j1, 0.0385f + jz}, 0.0045f, 2);
        // shallow crowned centre of the front face and the two side flanges that step back
        // into the slit (cast fins), so the gaps read deep instead of painted lines
        m.b.roundedBox({cx - kPlateHalf + 0.006f, 0.046f + j2, 0.0375f + jz}, {cx + kPlateHalf - 0.006f, plateTop + j1 - 0.008f, 0.0410f + jz}, 0.0016f, 2);
        m.b.box({cx - kPlateHalf + 0.0004f, 0.040f, 0.004f}, {cx - kPlateHalf + 0.0022f, plateTop - 0.004f, 0.026f});
        m.b.box({cx + kPlateHalf - 0.0022f, 0.040f, 0.004f}, {cx + kPlateHalf - 0.0004f, plateTop - 0.004f, 0.026f});
        m.b.box({cx - kPlateHalf, 0.036f, -0.040f}, {cx + kPlateHalf, 0.55f, -0.034f});
        // inner walls seen from the end: three more thin webs between the plates
        m.b.box({cx - 0.036f, 0.06f, 0.0090f}, {cx + 0.036f, 0.50f, 0.0125f});
        m.b.box({cx - 0.036f, 0.06f, -0.0020f}, {cx + 0.036f, 0.50f, 0.0010f});
        m.b.box({cx - 0.036f, 0.06f, -0.0140f}, {cx + 0.036f, 0.50f, -0.0110f});
        // foot: the lower collector that ties the sections together
        m.b.roundedBox({cx - 0.0385f, 0.0f, -0.034f}, {cx + 0.0385f, 0.072f, 0.033f}, 0.011f, 2);
        // cast drip nose under the front plate (rounded bottom of the section)
        m.b.roundedBox({cx - 0.0375f, 0.020f, 0.012f}, {cx + 0.0375f, 0.060f, 0.0345f}, 0.009f, 2);
        // lattice band between plate top and hood: one rib per section, four louvre slats
        m.b.box({cx - kPlateHalf, 0.450f, -0.030f}, {cx - kPlateHalf + 0.0050f, 0.535f, 0.037f});
        for (int k = 0; k < 5; ++k) {
            MeshBuilder s;
            s.box({-0.0335f, -0.0020f, 0.0f}, {0.0335f, 0.0020f, 0.0370f});
            s.transform(translate({cx + 0.0025f, 0.4720f + 0.0120f * k, -0.001f}) * rotX(12.0f));
            m.b.append(s);
        }
        // rear lip of the cap: one wide tab per section
        m.b.roundedBox({cx - 0.0355f, 0.545f, -0.044f}, {cx + 0.0355f, 0.578f, -0.036f}, 0.0015f, 1);
        // hooded cap
        hoodX(m.b, cx - kPlateHalf, cx + kPlateHalf, portTop, hoodZc, hoodR, 0.003f, -28.0f, 125.0f, 8, false);
    }
    // closing rib at the free end of the lattice
    m.b.box({hx - 0.0062f, 0.450f, -0.030f}, {hx - 0.0012f, 0.535f, 0.037f});
    m.emit(paint);

    // wall brackets: steel hooks behind the top collector and lower rests, plugs in the wall
    for (float bx : {-hx + 0.16f, hx - 0.16f}) {
        m.b.roundedBox({bx - 0.012f, 0.500f, -0.0595f}, {bx + 0.012f, 0.560f, -0.0560f}, 0.0012f, 1);  // wall plate
        m.b.roundedBox({bx - 0.004f, 0.538f, -0.0580f}, {bx + 0.004f, 0.548f, -0.040f}, 0.0012f, 1);  // hook arm
        m.b.roundedBox({bx - 0.004f, 0.548f, -0.048f}, {bx + 0.004f, 0.562f, -0.042f}, 0.0012f, 1);  // hook lip
        m.b.roundedBox({bx - 0.010f, 0.010f, -0.0595f}, {bx + 0.010f, 0.050f, -0.0560f}, 0.0012f, 1);
        m.b.roundedBox({bx - 0.004f, 0.026f, -0.0580f}, {bx + 0.004f, 0.034f, -0.034f}, 0.0012f, 1);
    }
    m.emit(paint);

    // collector nipples in the gaps and the lower collector pipe
    m.b.tube({{-hx, portBot, 0}, {hx, portBot, 0}}, 0.0165f, 10, false);
    m.b.tube({{-hx, portTop, 0.010f}, {hx, portTop, 0.010f}}, 0.0210f, 12, false);
    m.emit(paint);

    // dark slits between sections and the dark floor of the lattice cavity
    for (int i = 0; i < kSections - 1; ++i) {
        float gx = -hx + (i + 1) * kPitch;
        m.b.box({gx - 0.0013f, 0.040f, -0.020f}, {gx + 0.0013f, 0.560f, 0.034f});
    }
    m.b.box({-hx + 0.002f, 0.450f, -0.028f}, {hx - 0.002f, 0.540f, -0.0045f});
    m.emit(dark);

    // end plugs (free end) and air vent
    {
        MeshBuilder t;
        t.lathe(vec3(0), {{0.0f, 0.0f}, {0.0200f, 0.0f}, {0.0200f, 0.004f}, {0.0185f, 0.013f}, {0.0160f, 0.017f}, {0.0f, 0.017f}}, 20, false, false);
        t.transform(rotZ(-90.0f * fd));
        MeshBuilder top = t, bot = t;
        top.transform(translate({XF(0), portTop, 0.010f}));
        bot.transform(translate({XF(0), portBot, 0}));
        m.b.append(top);
        m.b.append(bot);
        hexNutX(m.b, {XF(0.015f), portBot, 0}, 0.0120f, 0.008f, fd);
        m.emit(paint);
        // air vent (brass) in the upper plug: hex body, slotted screw, tiny outlet nipple
        hexNutX(m.b, {XF(0.016f), portTop, 0.010f}, 0.0120f, 0.011f, fd);
        latheX(m.b, {XF(0.026f), portTop, 0.010f}, {{0.0f, 0.0f}, {0.0058f, 0.0f}, {0.0058f, 0.0040f}, {0.0042f, 0.0060f}, {0.0f, 0.0060f}}, 12, fd);
        m.b.box({XF(0.0322f) - 0.0010f, portTop - 0.0015f, 0.010f - 0.0048f},
                {XF(0.0322f) + 0.0010f, portTop + 0.0015f, 0.010f + 0.0048f});
        latheX(m.b, {XF(0.022f), portTop + 0.0100f, 0.008f}, {{0.0f, 0.0f}, {0.0022f, 0.0f}, {0.0022f, 0.0050f}, {0.0f, 0.0050f}}, 8, fd);
        m.emit(brass);
    }

    // ---- valve end: thermostatic angle valve (supply from the floor) -------------------
    const float xs = X(0.060f);   // supply riser x
    const float xr = X(0.016f);   // return riser x
    {
        const float zc = 0.010f;  // the top collector axis is a little in front of the centre
        // nipple from the top collector into the valve body, union nut, body
        latheX(m.b, {X(0), portTop, zc}, {{0.0f, 0.0f}, {0.0125f, 0.0f}, {0.0125f, 0.020f}, {0.0f, 0.020f}}, 14, vd);
        hexNutX(m.b, {X(0.014f), portTop, zc}, 0.0170f, 0.012f, vd);
        latheX(m.b, {X(0.026f), portTop, zc},
               {{0.0f, 0.0f}, {0.0150f, 0.0f}, {0.0170f, 0.004f}, {0.0170f, 0.040f}, {0.0150f, 0.044f}, {0.0f, 0.044f}}, 16, vd);
        // little bonnet rise on the body (the control top points up)
        m.b.lathe({X(0.047f), portTop + 0.014f, zc},
                  {{0.0f, 0.0f}, {0.0100f, 0.0f}, {0.0100f, 0.010f}, {0.0075f, 0.013f}, {0.0f, 0.013f}}, 12, false, false);
        m.b.lathe({xs, portTop - 0.046f, zc}, {{0.0f, 0.0f}, {0.0135f, 0.0f}, {0.0135f, 0.050f}, {0.0f, 0.050f}}, 14, false, false);
        m.b.cylinder({xs, portTop - 0.064f, zc}, 0.0160f, 0.014f, 6);
        // head connection: hex union nut, knurled ring
        hexNutX(m.b, {X(0.068f), portTop, zc}, 0.0175f, 0.012f, vd);
        latheX(m.b, {X(0.080f), portTop, zc}, {{0.0f, 0.0f}, {0.0188f, 0.0f}, {0.0188f, 0.008f}, {0.0f, 0.008f}}, 20, vd);
        // return fitting at the lower collector: nipple, elbow, short drop, nut
        latheX(m.b, {X(0), portBot, 0}, {{0.0f, 0.0f}, {0.0125f, 0.0f}, {0.0125f, 0.0165f}, {0.0f, 0.0165f}}, 14, vd);
        hexNutX(m.b, {X(0.0105f), portBot, 0}, 0.0165f, 0.010f, vd);
        m.b.sphere({xr, portBot, 0}, 0.0135f, 14, 8);
        m.b.lathe({xr, -0.050f, 0}, {{0.0f, 0.0f}, {0.0120f, 0.0f}, {0.0120f, 0.090f}, {0.0f, 0.090f}}, 14, false, false);
        m.b.cylinder({xr, -0.062f, 0}, 0.0160f, 0.014f, 6);
        // lock-shield cap on the return elbow
        MeshBuilder cap;
        cap.lathe(vec3(0), {{0.0f, 0.0f}, {0.0085f, 0.0f}, {0.0085f, 0.012f}, {0.0065f, 0.015f}, {0.0f, 0.015f}}, 12, false, false);
        cap.transform(translate({xr, portBot, 0.010f}) * rotX(90.0f));
        m.b.append(cap);
        m.emit(brass);

        // white painted supply and return pipes, floor rosettes
        m.b.tube({{xs + 0.0035f * vd, -0.118f, zc + 0.0020f}, {xs + 0.0012f * vd, 0.20f, zc + 0.0007f}, {xs, portTop - 0.062f, zc}}, 0.0105f, 12, false);
        m.b.tube({{xr, -0.118f, 0}, {xr, -0.062f, 0}}, 0.0105f, 12, false);
        m.b.lathe({xs + 0.0035f * vd, -0.12f, zc + 0.0020f}, {{0.0f, 0.0f}, {0.0235f, 0.0f}, {0.0235f, 0.003f}, {0.0160f, 0.012f}, {0.0108f, 0.015f}, {0.0f, 0.015f}}, 16, false, false);
        m.b.lathe({xr, -0.12f, 0}, {{0.0f, 0.0f}, {0.0235f, 0.0f}, {0.0235f, 0.003f}, {0.0160f, 0.012f}, {0.0108f, 0.015f}, {0.0f, 0.015f}}, 16, false, false);
        m.emit(paint);

        // thermostat head: grey ring, white ribbed body with a rounded tip
        const float h0 = 0.088f;
        latheX(m.b, {X(h0), portTop, zc}, {{0.0f, 0.0f}, {0.0272f, 0.0f}, {0.0280f, 0.0015f}, {0.0280f, 0.0085f}, {0.0272f, 0.010f}, {0.0f, 0.010f}}, 28, vd);
        m.emit(ring);
        latheX(m.b, {X(h0 + 0.010f), portTop, zc},
               {{0.0f, 0.0f}, {0.0255f, 0.0f}, {0.0265f, 0.004f}, {0.0268f, 0.020f}, {0.0262f, 0.040f}, {0.0245f, 0.052f}, {0.0200f, 0.059f},
                {0.0110f, 0.0630f}, {0.0f, 0.0640f}},
               28, vd);
        // neck collar where the head meets the connection: ring of 20 ribs
        for (int k = 0; k < 20; ++k) {
            MeshBuilder t;
            t.box({0.0f, 0.0236f, -0.0016f}, {0.0075f, 0.0262f, 0.0016f});
            t.transform(translate({X(h0 + 0.0098f), portTop, zc}) * (vd > 0 ? mat4::identity() : trs({0, 0, 0}, 180.0f)) * rotX(k * 18.0f));
            m.b.append(t);
        }
        m.emit(plastic);
        // dark parts: set-value scale ticks, parting seam, index mark
        for (int k = 0; k < 12; ++k) {
            MeshBuilder t;
            t.box({-0.0008f, 0.0262f, -0.0035f}, {0.0008f, 0.0276f, 0.0035f});
            t.transform(translate({X(h0 + 0.038f), portTop, zc}) * rotX(k * 30.0f));
            m.b.append(t);
        }
        latheX(m.b, {X(h0 + 0.0290f), portTop, zc}, {{0.0f, 0.0f}, {0.0268f, 0.0f}, {0.0270f, 0.0004f}, {0.0270f, 0.0010f}, {0.0f, 0.0010f}}, 28, vd);
        m.emit(dark);
    }
    // ---- Stage-2 small details -------------------------------------------------------------
    const float zc = 0.010f;
    {
        Material dM; dM.name = "radiator_long/dust"; dM.albedo = srgb(212, 206, 194); dM.roughness = 0.97f;
        uint32_t dust = m.material(dM);
        const float hoodTop = portTop + hoodR;
        // 1. dust film on the hood tops, heavier towards the middle, a fluff fibre here and there
        Material dfM = paintM; dfM.name = "radiator_long/dustfilm"; dfM.albedo = vec3(0.80f, 0.78f, 0.74f);
        dfM.alphaMask = true; dfM.metallic = 0.0f; dfM.roughness = 0.97f;
        uint32_t dustFilm = m.material(dfM);
        for (int i = 0; i < kSections; ++i) {   // continuous uneven film: alpha-masked thin shell
            float cx = -hx + (i + 0.5f) * kPitch;
            MeshBuilder f;
            hoodX(f, cx - kPlateHalf + 0.0012f, cx + kPlateHalf - 0.0012f, portTop, hoodZc, hoodR + 0.00035f, 0.0002f, 40.0f + 8.0f * noise2(i * 1.3f, 2.0f, 8411), 135.0f, 8, false);
            float du = 0.137f * float(i) + 0.31f * noise2(i * 0.9f, 5.0f, 8412), dv = 0.29f * float(i);
            for (auto& vx : f.vertices) { vx.u = vx.px * 1.5f + du; vx.v = std::atan2(vx.py - portTop, vx.pz - hoodZc) * hoodR * 1.5f + dv; }
            m.b.append(f);
        }
        m.emit(dustFilm, false, false);
        for (int i = 0; i < kSections; ++i) {
            float cx = -hx + (i + 0.5f) * kPitch;
            if (noise2(i * 2.7f, 1.1f, 8402 + 2) > 0.55f) {
                float a = noise2(i * 3.3f, 2.2f, 8403 + 2) * kPi;
                vec3 c(cx, hoodTop + 0.0004f, hoodZc - 0.001f);
                m.b.tube({c - vec3(std::cos(a), 0, std::sin(a)) * 0.006f, c + vec3(0.002f, 0.0002f, 0.001f), c + vec3(std::cos(a), 0, std::sin(a)) * 0.007f}, 0.00025f, 4, true);
            }
        }
        // 2. dust bunny and a few grey fluff balls on the floor under the radiator
        for (int k = 0; k < 4; ++k) {
            float x = -hx * 0.7f + hx * 1.4f * noise2(k * 1.7f, 3.0f, 8404 + 2);
            float r = 0.004f + 0.006f * noise2(k * 2.9f, 4.0f, 8405 + 2);
            MeshBuilder b;
            b.sphere(vec3(0), 1.0f, 10, 6);
            b.transform(translate({x, -0.12f + r * 0.45f, -0.030f + 0.02f * k / 3.0f}) * scale({r * 1.3f, r * 0.5f, r}));
            m.b.append(b);
        }
        m.emit(dust, false, false);

        // 3. bracket screws (painted over) in the wall plates, crossed slots
        for (float bx : {-hx + 0.16f, hx - 0.16f})
            for (float by : {0.508f, 0.030f}) {
                MeshBuilder h;
                h.lathe(vec3(0), {{0.0f, 0.0f}, {0.0042f, 0.0f}, {0.0040f, 0.0008f}, {0.0030f, 0.0018f}, {0.0f, 0.0021f}}, 12, false, false);
                h.transform(translate({bx, by, -0.0560f}) * rotX(90.0f));
                m.b.append(h);
            }
        // 4. paint runs: a few sagged drips on the front plates under the lattice
        for (int k = 0; k < 3; ++k) {
            int i = int(noise2(k * 4.1f, 0.7f, 8406 + 2) * kSections) % kSections;
            float cx = -hx + (i + 0.5f) * kPitch + 0.03f * (noise2(k * 1.3f, 2.1f, 8407 + 2) - 0.5f);
            float len = 0.006f + 0.012f * noise2(k * 2.1f, 5.5f, 8408 + 2);
            m.b.roundedBox({cx - 0.0012f, plateTop - 0.012f - len, 0.0405f}, {cx + 0.0012f, plateTop - 0.012f, 0.0418f}, 0.0006f, 1);
            m.b.sphere({cx, plateTop - 0.012f - len, 0.0410f}, 0.0016f, 8, 4);
        }
        // 5. plastic pipe clip holding the supply riser to the wall, with a screw
        {
            const float cy = 0.10f, rx = xs + 0.0035f * vd - 0.0023f * vd * (0.10f + 0.118f) / 0.318f;
            std::vector<vec3> ringp;
            for (int i = 0; i <= 16; ++i) {
                float a = kPi * (-0.15f + 1.3f * i / 16.0f);
                ringp.push_back({rx + 0.0125f * std::cos(a), cy, zc + 0.0016f + 0.0125f * std::sin(a) * 1.0f});
            }
            m.b.tube(ringp, 0.0016f, 6, true);
        }
        m.emit(paint);
        {
            const float cy = 0.10f, rx = xs + 0.0035f * vd - 0.0023f * vd * (0.10f + 0.118f) / 0.318f;
            m.b.roundedBox({rx - 0.0060f, cy - 0.0070f, -0.0600f}, {rx + 0.0060f, cy + 0.0070f, zc - 0.0105f}, 0.0015f, 1);
            m.b.roundedBox({rx - 0.0110f, cy - 0.0080f, -0.0600f}, {rx + 0.0110f, cy + 0.0080f, -0.0540f}, 0.0015f, 1);
            // 6. paper label on the free end (blank, slightly lifted corner)
            const float ex = fd * (hx + 0.0004f);
            m.b.box({ex - 0.0002f, 0.180f, 0.004f}, {ex + 0.0002f, 0.235f, 0.030f});
            MeshBuilder corner;
            corner.box({-0.0002f, -0.006f, 0.0f}, {0.0002f, 0.0f, 0.008f});
            corner.transform(translate({ex, 0.180f, 0.030f}) * trs(vec3(0.0f), fd * 18.0f));
            m.b.append(corner);
        }
        m.emit(plastic);
        {
            // 7. tail thread below the supply valve (fine rings) and PTFE tape wisps
            for (int k = 0; k < 6; ++k)
                m.b.lathe({xs, portTop - 0.072f + 0.0014f * k, zc}, {{0.0108f, 0.0f}, {0.0116f, 0.0007f}, {0.0108f, 0.0014f}}, 14, false, false);
            m.emit(brass);
            std::vector<vec3> w;
            for (int i = 0; i <= 8; ++i) {
                float a = 1.4f * i;
                w.push_back({xs + 0.0118f * std::cos(a), portTop - 0.0725f - 0.0008f * i - 0.0012f * (i > 5 ? i - 5 : 0), zc + 0.0118f * std::sin(a)});
            }
            m.b.tube(w, 0.00045f, 4, true);
            m.emit(plastic);
            // 8. slots in the bracket screws, dark cross
            for (float bx : {-hx + 0.16f, hx - 0.16f})
                for (float by : {0.508f, 0.030f}) {
                    m.b.box({bx - 0.0030f, by - 0.0004f, -0.0541f}, {bx + 0.0030f, by + 0.0004f, -0.0537f});
                    m.b.box({bx - 0.0004f, by - 0.0030f, -0.0541f}, {bx + 0.0004f, by + 0.0030f, -0.0537f});
                }
            m.emit(dark);
            // 9. bleed key left lying on top of the hood at the free end (square socket + flat wing)
            const float kx = XF(-0.045f), ky = hoodTop + 0.0012f;
            MeshBuilder key;
            key.roundedBox({-0.0045f, -0.0045f, -0.0120f}, {0.0045f, 0.0045f, 0.0040f}, 0.0012f, 1);
            key.roundedBox({-0.0140f, -0.0012f, 0.0040f}, {0.0140f, 0.0012f, 0.0190f}, 0.0011f, 2);
            key.transform(translate({kx, ky + 0.0040f, hoodZc - 0.002f}) * trs(vec3(0.0f), fd * 62.0f));
            m.b.append(key);
            m.b.cylinder({kx + 0.010f * fd, ky + 0.0006f, hoodZc + 0.006f}, 0.0028f, 0.0004f, 10);   // a stray washer
            m.emit(brass);
        }
    }
}
