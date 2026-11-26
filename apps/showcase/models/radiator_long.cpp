// Long white aluminium sectional radiator (owner's room, under the window): 13 sections of
// 80 mm, 580 mm tall, 80 mm deep. Smooth front plates with grooves between sections, a
// top grille with vent slots, a thermostatic angle valve with a white head and grey ring
// on the +X end (supply pipe from the floor), a lock-shield return fitting below it,
// blind plugs and an air vent on the other end.
// Origin: bottom centre of the body (placed 12 cm above the floor; pipes reach y = -0.12).
#include "model.h"

namespace {
using namespace showcase;

constexpr int kSections = 13;
constexpr float kPitch = 0.08f;
constexpr float kHeight = 0.58f;

// Factory powder coat: warm white, very fine orange peel, faint dust/yellowing.
vec4 paintAlbedo(float u, float v) {
    float peel = fbm2(u * 192.0f, v * 192.0f, 8101, 3, 192);
    float grime = fbm2(u * 6.0f, v * 6.0f, 8102, 4, 6);
    float fine = noise2(u * 256.0f, v * 256.0f, 8103, 256);
    vec3 c = srgb(228, 228, 222);
    vec3 yel = srgb(222, 214, 190);
    float y = clampf((grime - 0.45f) * 1.6f, 0.0f, 1.0f);
    c = c * (1.0f - 0.35f * y) + yel * (0.35f * y);
    c = c * (0.965f + 0.04f * peel + 0.012f * fine);
    float rough = 0.36f + 0.10f * peel + 0.10f * y;
    return vec4(c.x, c.y, c.z, rough);
}
float paintHeight(float u, float v) {
    return 0.5f + 0.5f * (fbm2(u * 192.0f, v * 192.0f, 8101, 3, 192) - 0.5f) * 1.6f;
}

// Nickel/brass plated valve fittings: dull yellow, tarnish blotches, fine machining marks.
vec4 brassAlbedo(float u, float v) {
    float blot = fbm2(u * 8.0f, v * 8.0f, 8111, 4, 8);
    float scr = noise2(u * 128.0f, v * 128.0f, 8112, 128);
    vec3 c = vec3(0.86f, 0.66f, 0.30f);
    float t = clampf((blot - 0.4f) * 1.8f, 0.0f, 1.0f);
    c = c * (1.0f - 0.28f * t) + vec3(0.55f, 0.40f, 0.20f) * (0.28f * t);
    c = c * (0.94f + 0.08f * scr);
    return vec4(c.x, c.y, c.z, 0.30f + 0.25f * t + 0.1f * scr);
}
float brassHeight(float u, float v) { return 0.5f + 0.5f * (noise2(u * 128.0f, v * 128.0f, 8112, 128) - 0.5f); }

// Appends a lathe along +X (profile radius/height -> radius/x offset) starting at `at`.
void latheX(MeshBuilder& dst, vec3 at, const std::vector<vec2>& prof, int seg, bool cb = true, bool ct = true) {
    MeshBuilder t;
    t.lathe(vec3(0), prof, seg, cb, ct);
    t.transform(translate(at) * rotZ(-90.0f));
    dst.append(t);
}
void latheY(MeshBuilder& dst, vec3 at, const std::vector<vec2>& prof, int seg, bool cb = true, bool ct = true) {
    dst.lathe(at, prof, seg, cb, ct);
}
// Hex nut along X.
void hexNutX(MeshBuilder& dst, vec3 at, float r, float len) {
    MeshBuilder t;
    t.cylinder(vec3(0), r, len, 6);
    t.transform(translate(at) * rotZ(-90.0f));
    dst.append(t);
}
void hexNutY(MeshBuilder& dst, vec3 at, float r, float len) { dst.cylinder(at, r, len, 6); }
}  // namespace

D3_MODEL(radiator_long, "13-section white aluminium radiator with thermostatic valve", 1.04f, 0.58f, 0.08f) {
    using namespace showcase;
    Material paintM;
    paintM.name = "radiator_long/paint";
    paintM.albedo = vec3(1.0f);
    paintM.albedoTexture = m.texture("radiator_long/paint", paintAlbedo, paintHeight, 0.05f);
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
    darkM.albedo = srgb(40, 40, 42);
    darkM.roughness = 0.8f;
    uint32_t dark = m.material(darkM);

    Material whiteM;  // thermostat head plastic
    whiteM.name = "radiator_long/plastic";
    whiteM.albedo = srgb(226, 226, 222);
    whiteM.roughness = 0.34f;
    uint32_t plastic = m.material(whiteM);

    Material greyM;
    greyM.name = "radiator_long/ring";
    greyM.albedo = srgb(120, 122, 126);
    greyM.roughness = 0.45f;
    uint32_t ring = m.material(greyM);

    const float W = kSections * kPitch, hx = W * 0.5f;
    const float zf = 0.040f;      // half depth
    const float portTop = 0.54f, portBot = 0.04f;

    // ---- sections ------------------------------------------------------------
    for (int i = 0; i < kSections; ++i) {
        float cx = -hx + (i + 0.5f) * kPitch;
        // front plate (the smooth face that catches the light), rear plate
        m.b.roundedBox({cx - 0.0372f, 0.03f, 0.022f}, {cx + 0.0372f, kHeight, zf}, 0.010f, 3);
        m.b.roundedBox({cx - 0.0372f, 0.03f, -zf}, {cx + 0.0372f, kHeight, -0.022f}, 0.006f, 1);
        // inner fins seen from the end of the radiator
        m.b.box({cx - 0.034f, 0.06f, 0.004f}, {cx + 0.034f, 0.52f, 0.012f});
        m.b.box({cx - 0.034f, 0.06f, -0.012f}, {cx + 0.034f, 0.52f, -0.004f});
        // foot: the collector that ties the section together
        m.b.roundedBox({cx - 0.0395f, 0.0f, -0.034f}, {cx + 0.0395f, 0.075f, 0.034f}, 0.012f, 1);
        // top grille: two cross ribs and a centre bar make 2 x 3 vent cells
        m.b.box({cx - 0.014f, 0.52f, -0.022f}, {cx - 0.010f, 0.572f, 0.022f});
        m.b.box({cx + 0.010f, 0.52f, -0.022f}, {cx + 0.014f, 0.572f, 0.022f});
        m.b.box({cx - 0.0372f, 0.52f, -0.003f}, {cx + 0.0372f, 0.572f, 0.003f});
    }
    // end plates close the grille cavity on both ends
    m.b.roundedBox({-hx - 0.0005f, 0.03f, -zf}, {-hx + 0.0015f, kHeight, zf}, 0.001f, 1);
    m.b.roundedBox({hx - 0.0015f, 0.03f, -zf}, {hx + 0.0005f, kHeight, zf}, 0.001f, 1);
    // collector nipples seen in the gaps between sections
    m.b.tube({{-hx, portTop, 0}, {hx, portTop, 0}}, 0.0165f, 12, false);
    m.b.tube({{-hx, portBot, 0}, {hx, portBot, 0}}, 0.0165f, 12, false);
    m.emit(paint);

    // end plug geometry (mirrored properly, along -X)
    {
        MeshBuilder t;
        t.lathe(vec3(0), {{0.0f, 0.0f}, {0.0185f, 0.0f}, {0.0185f, 0.005f}, {0.0172f, 0.016f}, {0.0f, 0.016f}}, 16, false, false);
        t.transform(rotZ(90.0f));  // +Y -> -X
        MeshBuilder top = t, bot = t;
        top.transform(translate({-hx, portTop, 0}));
        bot.transform(translate({-hx, portBot, 0}));
        m.b.append(top);
        m.b.append(bot);
        m.emit(paint);
        // air vent screw (brass) on top of the upper plug
        MeshBuilder v;
        v.lathe(vec3(0), {{0.0f, 0.0f}, {0.0075f, 0.0f}, {0.0075f, 0.010f}, {0.0055f, 0.012f}, {0.0f, 0.012f}}, 12, false, false);
        v.transform(rotZ(90.0f));
        v.transform(translate({-hx - 0.016f, portTop, 0}));
        m.b.append(v);
        m.b.box({-hx - 0.0295f, portTop - 0.0015f, -0.005f}, {-hx - 0.0275f, portTop + 0.0015f, 0.005f});
        m.emit(brass);
    }

    // dark floor of the grille cavity (slots read as deep and shadowed)
    m.b.box({-hx + 0.0015f, 0.505f, -0.022f}, {hx - 0.0015f, 0.52f, 0.022f});
    m.emit(dark);

    // ---- +X end: thermostatic angle valve (supply from the floor) -----------------------
    const float xs = hx + 0.06f;  // supply riser x
    const float xr = hx + 0.016f;  // return riser x
    {
        // nipple from the top port into the valve body (horizontal), union nut, body
        latheX(m.b, {hx, portTop, 0}, {{0.0f, 0.0f}, {0.0125f, 0.0f}, {0.0125f, 0.020f}, {0.0f, 0.020f}}, 14, false, false);
        hexNutX(m.b, {hx + 0.014f, portTop, 0}, 0.0165f, 0.012f);
        // valve body: horizontal barrel with an upward bonnet seat and a downward branch
        latheX(m.b, {hx + 0.026f, portTop, 0},
               {{0.0f, 0.0f}, {0.0150f, 0.0f}, {0.0170f, 0.004f}, {0.0170f, 0.040f}, {0.0150f, 0.044f}, {0.0f, 0.044f}}, 16, false, false);
        // vertical branch down to the riser
        latheY(m.b, {xs, portTop - 0.046f, 0}, {{0.0f, 0.0f}, {0.0135f, 0.0f}, {0.0135f, 0.050f}, {0.0f, 0.050f}}, 14, false, false);
        hexNutY(m.b, {xs, portTop - 0.062f, 0}, 0.0160f, 0.014f);
        // thermostat head connection nut (brass)
        hexNutX(m.b, {hx + 0.068f, portTop, 0}, 0.0175f, 0.014f);
        // return fitting at the bottom port: nipple, elbow, short brass drop, nut
        latheX(m.b, {hx, portBot, 0}, {{0.0f, 0.0f}, {0.0125f, 0.0f}, {0.0125f, 0.0165f}, {0.0f, 0.0165f}}, 14, false, false);
        hexNutX(m.b, {hx + 0.0105f, portBot, 0}, 0.0165f, 0.010f);
        m.b.sphere({xr, portBot, 0}, 0.0135f, 14, 8);
        latheY(m.b, {xr, -0.050f, 0}, {{0.0f, 0.0f}, {0.0120f, 0.0f}, {0.0120f, 0.090f}, {0.0f, 0.090f}}, 14, false, false);
        hexNutY(m.b, {xr, -0.062f, 0}, 0.0160f, 0.014f);
        // lock-shield cap on the return elbow (small brass cap looking at the room)
        MeshBuilder cap;
        cap.lathe(vec3(0), {{0.0f, 0.0f}, {0.0085f, 0.0f}, {0.0085f, 0.012f}, {0.0065f, 0.015f}, {0.0f, 0.015f}}, 12, false, false);
        cap.transform(translate({xr, portBot, 0.010f}) * rotX(90.0f));
        m.b.append(cap);
        m.emit(brass);

        // white painted supply and return pipes, floor rosettes
        m.b.tube({{xs, -0.118f, 0}, {xs, portTop - 0.062f, 0}}, 0.0105f, 14, false);
        m.b.tube({{xr, -0.118f, 0}, {xr, -0.062f, 0}}, 0.0105f, 14, false);
        for (float x : {xs, xr}) {
            m.b.lathe({x, -0.12f, 0}, {{0.0f, 0.0f}, {0.0235f, 0.0f}, {0.0235f, 0.003f}, {0.0160f, 0.012f}, {0.0108f, 0.015f}, {0.0f, 0.015f}}, 16, false, false);
        }
        m.emit(paint);

        // thermostat head: grey ring, white body with a rounded front, dark scale ticks
        const float hx0 = hx + 0.082f;
        latheX(m.b, {hx0, portTop, 0}, {{0.0f, 0.0f}, {0.0272f, 0.0f}, {0.0280f, 0.0015f}, {0.0280f, 0.0085f}, {0.0272f, 0.010f}, {0.0f, 0.010f}}, 28, false, false);
        m.emit(ring);
        latheX(m.b, {hx0 + 0.010f, portTop, 0},
               {{0.0f, 0.0f}, {0.0255f, 0.0f}, {0.0265f, 0.004f}, {0.0268f, 0.020f}, {0.0262f, 0.040f}, {0.0245f, 0.052f}, {0.0200f, 0.059f},
                {0.0110f, 0.0630f}, {0.0f, 0.0640f}},
               28, false, false);
        m.emit(plastic);
        // set-value scale: 12 raised dark ticks around the head
        for (int k = 0; k < 12; ++k) {
            MeshBuilder t;
            t.box({-0.0008f, 0.0255f, -0.0035f}, {0.0008f, 0.0272f, 0.0035f});
            t.transform(translate({hx0 + 0.032f, portTop, 0}) * rotX(k * 30.0f));
            m.b.append(t);
        }
        m.emit(dark);
    }
}
