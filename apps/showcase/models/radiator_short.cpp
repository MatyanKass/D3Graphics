// Short white aluminium sectional radiator (owner's room, under the window): 10 sections
// of 80 mm, 580 mm tall, 80 mm deep. Same family as radiator_long: flat front plates with
// dark slits, open louvre lattice under hooded half-cylinder caps, tabs at the back. A plain
// manual angle valve with a white fluted hand wheel sits at the +X top end (supply riser to
// the floor); the other end has a blind plug with an air vent on top and a brass
// supply/return fitting with a lock-shield cap going to the floor at the bottom.
// With the room's 180-degree turn the +X end is the outer (window wall left) end, as in the
// owner's photos.
// Origin: bottom centre of the body (placed 12 cm above the floor; pipes reach y = -0.12).
#include <algorithm>

#include "model.h"

namespace {
using namespace showcase;

constexpr int kSections = 10;
constexpr float kPitch = 0.08f;
constexpr float kHeight = 0.58f;
constexpr float kPlateHalf = 0.0388f;

float aniso(float u, float v, int fu, int fv, uint32_t seed, int period) {
    return noise2(u * float(fu), v * float(fv), seed, period);
}

// Factory powder coat: warm white, fine orange peel, vertical dust streaks, rare chips.
vec4 paintAlbedo(float u, float v) {
    float peel = fbm2(u * 128.0f, v * 128.0f, 8101, 3, 128);
    float grime = fbm2(u * 6.0f, v * 6.0f, 8102, 4, 6);
    float fine = noise2(u * 256.0f, v * 256.0f, 8103, 256);
    float streak = aniso(u, v, 48, 6, 8104, 6) * 0.6f + aniso(u, v, 96, 12, 8105, 12) * 0.4f;
    vec3 c = srgb(233, 233, 229);
    vec3 yel = srgb(226, 217, 192);
    float y = clampf((grime - 0.48f) * 1.5f, 0.0f, 1.0f);
    c = c * (1.0f - 0.30f * y) + yel * (0.30f * y);
    float dust = clampf((streak - 0.58f) * 2.2f, 0.0f, 1.0f);
    c = c * (1.0f - 0.06f * dust);
    c = c * (0.97f + 0.035f * peel + 0.012f * fine);
    float rough = 0.34f + 0.09f * peel + 0.08f * y + 0.10f * dust;
    // chipped coat: a few primer-grey specks
    float chip = noise2(u * 150.0f, v * 150.0f, 8106, 150);
    chip = chip * 0.7f + 0.3f * noise2(u * 600.0f, v * 600.0f, 8107, 600);
    if (chip > 0.86f) {
        float k = clampf((chip - 0.86f) * 12.0f, 0.0f, 0.6f);
        c = c * (1.0f - k) + vec3(0.42f, 0.42f, 0.43f) * k;
        rough = rough * (1.0f - k) + 0.65f * k;
    }
    return vec4(c.x, c.y, c.z, rough);
}
float paintHeight(float u, float v) {
    float h = 0.5f + 0.5f * (fbm2(u * 128.0f, v * 128.0f, 8101, 3, 128) - 0.5f) * 1.1f;
    float chip = noise2(u * 150.0f, v * 150.0f, 8106, 150);
    chip = chip * 0.7f + 0.3f * noise2(u * 600.0f, v * 600.0f, 8107, 600);
    if (chip > 0.86f) h -= 0.25f * clampf((chip - 0.86f) * 12.0f, 0.0f, 0.6f);
    return h;
}

// Nickel-plated brass valve fittings: pale yellow, tarnish blotches, turning marks around
// the axis (v runs along lathe parts), duller on the worn spots.
vec4 brassAlbedo(float u, float v) {
    float blot = fbm2(u * 8.0f, v * 8.0f, 8111, 4, 8);
    float ring = noise2(u * 64.0f, v * 512.0f, 8112, 64);
    float scr = noise2(u * 256.0f, v * 256.0f, 8113, 256);
    vec3 c = vec3(0.82f, 0.74f, 0.58f);
    float t = clampf((blot - 0.42f) * 1.8f, 0.0f, 1.0f);
    c = c * (1.0f - 0.22f * t) + vec3(0.58f, 0.50f, 0.40f) * (0.22f * t);
    c = c * (0.93f + 0.07f * ring + 0.03f * scr);
    return vec4(c.x, c.y, c.z, 0.22f + 0.26f * t + 0.12f * ring);
}
float brassHeight(float u, float v) {
    return 0.5f + 0.35f * (noise2(u * 64.0f, v * 512.0f, 8112, 64) - 0.5f) + 0.15f * (noise2(u * 256.0f, v * 256.0f, 8113, 256) - 0.5f);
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

D3_MODEL(radiator_short, "10-section white aluminium radiator with manual valve", 0.80f, 0.58f, 0.08f) {
    using namespace showcase;
    Material paintM;
    paintM.name = "radiator_short/paint";
    paintM.albedo = vec3(1.0f);
    paintM.albedoTexture = m.texture("radiator_short/paint", paintAlbedo, paintHeight, 0.025f);
    paintM.normalTexture = paintM.albedoTexture;
    paintM.uvScaleU = paintM.uvScaleV = 1.0f / 0.5f;
    uint32_t paint = m.material(paintM);

    Material brassM;
    brassM.name = "radiator_short/brass";
    brassM.albedo = vec3(1.0f);
    brassM.metallic = 1.0f;
    brassM.albedoTexture = m.texture("radiator_short/brass", brassAlbedo, brassHeight, 0.25f);
    brassM.normalTexture = brassM.albedoTexture;
    brassM.uvScaleU = brassM.uvScaleV = 1.0f / 0.25f;
    uint32_t brass = m.material(brassM);

    Material darkM;
    darkM.name = "radiator_short/dark";
    darkM.albedo = srgb(52, 52, 54);
    darkM.roughness = 0.8f;
    uint32_t dark = m.material(darkM);

    Material whiteM;  // thermostat head plastic
    whiteM.name = "radiator_short/plastic";
    whiteM.albedo = srgb(228, 228, 224);
    whiteM.roughness = 0.38f;
    uint32_t plastic = m.material(whiteM);

    const float W = kSections * kPitch, hx = W * 0.5f;
    const float vd = 1.0f;                 // side of the valve end (+X)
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
        m.b.roundedBox({cx - kPlateHalf, 0.036f + j2, 0.024f}, {cx + kPlateHalf, plateTop + j1, 0.040f}, 0.0045f, 1);
        m.b.box({cx - kPlateHalf, 0.036f, -0.040f}, {cx + kPlateHalf, 0.55f, -0.034f});
        // inner walls seen from the end: three more thin webs between the plates
        m.b.box({cx - 0.036f, 0.06f, 0.0090f}, {cx + 0.036f, 0.50f, 0.0125f});
        m.b.box({cx - 0.036f, 0.06f, -0.0020f}, {cx + 0.036f, 0.50f, 0.0010f});
        m.b.box({cx - 0.036f, 0.06f, -0.0140f}, {cx + 0.036f, 0.50f, -0.0110f});
        // foot: the lower collector that ties the sections together
        m.b.box({cx - 0.0385f, 0.0f, -0.034f}, {cx + 0.0385f, 0.072f, 0.033f});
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
        MeshBuilder top = t;
        top.transform(translate({XF(0), portTop, 0.010f}));
        m.b.append(top);
        m.emit(paint);
        // air vent (brass) in the upper plug: hex body, slotted screw, tiny outlet nipple
        hexNutX(m.b, {XF(0.016f), portTop, 0.010f}, 0.0120f, 0.011f, fd);
        latheX(m.b, {XF(0.026f), portTop, 0.010f}, {{0.0f, 0.0f}, {0.0058f, 0.0f}, {0.0058f, 0.0040f}, {0.0042f, 0.0060f}, {0.0f, 0.0060f}}, 12, fd);
        m.b.box({XF(0.0322f) - 0.0010f, portTop - 0.0015f, 0.010f - 0.0048f},
                {XF(0.0322f) + 0.0010f, portTop + 0.0015f, 0.010f + 0.0048f});
        latheX(m.b, {XF(0.022f), portTop + 0.0100f, 0.008f}, {{0.0f, 0.0f}, {0.0022f, 0.0f}, {0.0022f, 0.0050f}, {0.0f, 0.0050f}}, 8, fd);
        m.emit(brass);
    }

    // ---- valve end: manual angle valve with a hand wheel ---------------------------------
    const float xs = X(0.060f);  // supply riser x
    const float zc = 0.010f;     // the top collector axis is a little in front of the centre
    {
        latheX(m.b, {X(0), portTop, zc}, {{0.0f, 0.0f}, {0.0125f, 0.0f}, {0.0125f, 0.020f}, {0.0f, 0.020f}}, 14, vd);
        hexNutX(m.b, {X(0.014f), portTop, zc}, 0.0170f, 0.012f, vd);
        latheX(m.b, {X(0.026f), portTop, zc},
               {{0.0f, 0.0f}, {0.0150f, 0.0f}, {0.0170f, 0.004f}, {0.0170f, 0.040f}, {0.0150f, 0.044f}, {0.0f, 0.044f}}, 16, vd);
        m.b.lathe({xs, portTop - 0.046f, zc}, {{0.0f, 0.0f}, {0.0135f, 0.0f}, {0.0135f, 0.050f}, {0.0f, 0.050f}}, 14, false, false);
        m.b.cylinder({xs, portTop - 0.064f, zc}, 0.0160f, 0.014f, 6);
        // bonnet / gland nut, packing ring and spindle
        hexNutX(m.b, {X(0.070f), portTop, zc}, 0.0150f, 0.014f, vd);
        latheX(m.b, {X(0.084f), portTop, zc}, {{0.0f, 0.0f}, {0.0100f, 0.0f}, {0.0100f, 0.004f}, {0.0f, 0.004f}}, 14, vd);
        latheX(m.b, {X(0.088f), portTop, zc}, {{0.0f, 0.0f}, {0.0055f, 0.0f}, {0.0055f, 0.012f}, {0.0f, 0.012f}}, 12, vd);
        m.emit(brass);

        // white painted supply riser and floor rosette
        m.b.tube({{xs, -0.118f, zc}, {xs, portTop - 0.062f, zc}}, 0.0105f, 12, false);
        m.b.lathe({xs, -0.12f, zc}, {{0.0f, 0.0f}, {0.0235f, 0.0f}, {0.0235f, 0.003f}, {0.0160f, 0.012f}, {0.0108f, 0.015f}, {0.0f, 0.015f}}, 16, false, false);
        m.emit(paint);

        // hand wheel: white plastic, 14 flutes on the rim, domed cap
        const float hw0 = 0.098f;
        latheX(m.b, {X(hw0), portTop, zc},
               {{0.0f, 0.0f}, {0.0060f, 0.0f}, {0.0215f, 0.0030f}, {0.0245f, 0.0060f}, {0.0245f, 0.0130f}, {0.0215f, 0.0165f},
                {0.0120f, 0.0185f}, {0.0f, 0.0190f}},
               24, vd);
        for (int k = 0; k < 14; ++k) {
            MeshBuilder t;
            t.box({0.0075f, 0.0238f, -0.0018f}, {0.0120f, 0.0258f, 0.0018f});
            t.transform(translate({X(hw0), portTop, zc}) * (vd > 0 ? mat4::identity() : trs({0, 0, 0}, 180.0f)) * rotX(k * (360.0f / 14.0f)));
            m.b.append(t);
        }
        m.emit(plastic);
        // brass fixing screw in the dome and a small dark pointer mark
        latheX(m.b, {X(hw0 + 0.0185f), portTop, zc}, {{0.0f, 0.0f}, {0.0042f, 0.0f}, {0.0042f, 0.0020f}, {0.0f, 0.0028f}}, 10, vd);
        m.emit(brass);
        m.b.box({X(hw0 + 0.0180f) - 0.0006f, portTop + 0.0120f, zc - 0.0007f}, {X(hw0 + 0.0180f) + 0.0006f, portTop + 0.0200f, zc + 0.0007f});
        m.emit(dark);
    }

    // ---- free end, bottom: brass connection with a valve, lock-shield cap, to the floor ---
    {
        const float xb = XF(0.020f);
        latheX(m.b, {XF(0), portBot, 0}, {{0.0f, 0.0f}, {0.0125f, 0.0f}, {0.0125f, 0.0165f}, {0.0f, 0.0165f}}, 14, fd);
        hexNutX(m.b, {XF(0.0105f), portBot, 0}, 0.0165f, 0.010f, fd);
        m.b.sphere({xb, portBot, 0}, 0.0135f, 14, 8);
        m.b.lathe({xb, -0.050f, 0}, {{0.0f, 0.0f}, {0.0120f, 0.0f}, {0.0120f, 0.090f}, {0.0f, 0.090f}}, 14, false, false);
        // straight valve body on the drop, with a bonnet turned toward the room
        m.b.sphere({xb, -0.040f, 0}, 0.0165f, 14, 8);
        m.b.cylinder({xb, -0.068f, 0}, 0.0150f, 0.012f, 6);
        MeshBuilder cap;
        cap.lathe(vec3(0), {{0.0f, 0.0f}, {0.0100f, 0.0f}, {0.0100f, 0.016f}, {0.0075f, 0.019f}, {0.0f, 0.019f}}, 12, false, false);
        cap.transform(translate({xb, -0.040f, 0.012f}) * rotX(90.0f));
        m.b.append(cap);
        m.emit(brass);
        m.b.lathe({xb, -0.12f, 0}, {{0.0f, 0.0f}, {0.0235f, 0.0f}, {0.0235f, 0.003f}, {0.0160f, 0.012f}, {0.0108f, 0.015f}, {0.0f, 0.015f}}, 16, false, false);
        m.emit(paint);
    }
}
