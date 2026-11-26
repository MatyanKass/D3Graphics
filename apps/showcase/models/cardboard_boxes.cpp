// Clutter pile on top of the chest of drawers (owner's room): a taped brown corrugated box
// with a handwritten number, a white printed box on top of it (lid slightly askew), an open
// brown box with sheets of paper in it, and a rolled printed map in a tube leaning back
// against the wall. y = 0 is the top of the chest; the wall is behind the pile at z = -0.30,
// the front faces +Z. Own artwork only (abstract stripes and an invented map).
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

// ---- corrugated cardboard -----------------------------------------------------------------
vec4 cardAlbedo(float u, float v) {
    float cloud = pnoise(u * 5.0f, v * 5.0f, 5, 5, 6101);
    float fibre = pnoise(u * 300.0f, v * 40.0f, 300, 40, 6102);
    float fibre2 = pnoise(u * 40.0f, v * 300.0f, 40, 300, 6103);
    float ridge = 0.5f + 0.5f * std::sin(v * 6.2831853f * 75.0f);   // flutes show through the liner
    float scuff = smooth(0.66f, 0.86f, pnoise(u * 9.0f, v * 9.0f, 9, 9, 6104));
    float dirt = smooth(0.70f, 0.90f, pnoise(u * 3.0f, v * 3.0f, 3, 3, 6105));
    vec3 base = srgb(178, 138, 94), light = srgb(196, 158, 112), grime = srgb(140, 108, 74);
    vec3 c = base * (0.92f + 0.14f * cloud) * (0.97f + 0.03f * ridge) * (0.95f + 0.05f * fibre * 2.0f * (0.5f + 0.5f * fibre2));
    c = c * (1.0f - 0.30f * scuff) + light * (0.30f * scuff);
    c = c * (1.0f - 0.35f * dirt) + grime * (0.35f * dirt);
    return vec4(c.x, c.y, c.z, clampf(0.86f - 0.10f * scuff + 0.04f * fibre, 0.6f, 0.95f));
}
float cardHeight(float u, float v) {
    float ridge = 0.5f + 0.5f * std::sin(v * 6.2831853f * 75.0f);
    float fibre = pnoise(u * 240.0f, v * 60.0f, 240, 60, 6106);
    return clampf(0.45f + 0.22f * ridge + 0.20f * (fibre - 0.5f), 0.0f, 1.0f);
}

// ---- invented printed wall map (the rolled tube) ---------------------------------------------
vec4 mapAlbedo(float u, float v) {
    float cont = pnoise(u * 3.0f, v * 3.0f, 3, 3, 6201) * 0.6f + pnoise(u * 7.0f, v * 7.0f, 7, 7, 6202) * 0.3f +
                 pnoise(u * 18.0f, v * 18.0f, 18, 18, 6203) * 0.1f;
    float land = smooth(0.54f, 0.57f, cont);
    float coast = smooth(0.50f, 0.54f, cont) * (1.0f - land);
    float region = pnoise(u * 11.0f, v * 11.0f, 11, 11, 6204);
    float relief = pnoise(u * 28.0f, v * 28.0f, 28, 28, 6205);
    vec3 sea = srgb(78, 140, 205), shallow = srgb(122, 182, 226);
    vec3 g1 = srgb(150, 188, 100), g2 = srgb(232, 206, 112), g3 = srgb(236, 160, 104), g4 = srgb(204, 120, 150);
    vec3 landc = region < 0.3f ? g1 : region < 0.55f ? g2 : region < 0.78f ? g3 : g4;
    vec3 ocean = sea * (1.0f - coast) + shallow * coast;
    vec3 c = ocean * (1.0f - land) + landc * (0.92f + 0.10f * relief) * land;
    // borders: thin dark lines where the region value changes quickly on land
    float border = land * smooth(0.012f, 0.0f, std::fabs(std::fmod(region * 5.0f, 1.0f) - 0.5f) - 0.488f);
    c = c * (1.0f - 0.45f * border);
    // graticule every 1/12 tile
    float gx = std::fabs(std::fmod(u * 12.0f, 1.0f) - 0.5f), gy = std::fabs(std::fmod(v * 12.0f, 1.0f) - 0.5f);
    float grat = smooth(0.488f, 0.5f, std::fmax(gx, gy));
    c = c * (1.0f - 0.16f * grat) + vec3(0.7f, 0.8f, 0.9f) * (0.16f * grat) * (1.0f - land);
    // tiny dark specks standing for place names
    float text = smooth(0.90f, 0.97f, pnoise(u * 160.0f, v * 160.0f, 160, 160, 6206)) * land;
    c = c * (1.0f - 0.55f * text);
    return vec4(c.x, c.y, c.z, 0.42f + 0.10f * land);
}

void put(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src = MeshBuilder();
}

// Writes a stroke polyline (in the plane of a face) as a thin marker line.
void stroke(MeshBuilder& dst, const std::vector<vec2>& pts, vec3 origin, float r) {
    std::vector<vec3> path;
    for (const vec2& p : pts) path.push_back(origin + vec3(p.x, p.y, 0.0f));
    dst.tube(path, r, 5, true);
}
}  // namespace

D3_MODEL(cardboard_boxes, "Cardboard boxes, a white printed box and a rolled map tube on the chest", 0.85f, 1.12f, 0.48f) {
    using namespace showcase;

    Material mc;
    mc.name = "cardboard_boxes/cardboard";
    mc.albedo = vec3(1.0f);
    mc.albedoTexture = m.texture("cardboard_boxes/cardboard", cardAlbedo, cardHeight, 0.06f);
    mc.normalTexture = mc.albedoTexture;
    mc.uvScaleU = mc.uvScaleV = 1.0f / 0.6f;
    uint32_t card = m.material(mc);

    const float tubeR = 0.060f, tubeL = 1.10f;
    Material mm;
    mm.name = "cardboard_boxes/map";
    mm.albedo = vec3(1.0f);
    mm.albedoTexture = m.texture("cardboard_boxes/map", mapAlbedo, nullptr);
    mm.uvScaleU = 1.0f / (2.0f * kPi * tubeR);   // the print wraps exactly once around the roll
    mm.uvScaleV = 1.0f / 0.6f;
    uint32_t mapM = m.material(mm);

    auto plain = [&](const char* name, vec3 a, float rough, float metal = 0.0f) {
        Material p;
        p.name = name;
        p.albedo = a;
        p.roughness = rough;
        p.metallic = metal;
        return m.material(p);
    };
    uint32_t tape = plain("cardboard_boxes/tape", srgb(168, 120, 70), 0.20f);
    uint32_t ink = plain("cardboard_boxes/marker", srgb(24, 24, 28), 0.45f);
    uint32_t white = plain("cardboard_boxes/white_board", srgb(214, 212, 205), 0.50f);
    uint32_t blue = plain("cardboard_boxes/print_blue", srgb(40, 92, 160), 0.45f);
    uint32_t orange = plain("cardboard_boxes/print_orange", srgb(214, 110, 40), 0.45f);
    uint32_t dark = plain("cardboard_boxes/shadow_inside", srgb(110, 82, 56), 0.9f);
    uint32_t creamP = plain("cardboard_boxes/paper_cream", srgb(228, 224, 210), 0.85f);
    uint32_t pinkP = plain("cardboard_boxes/paper_pink", srgb(226, 150, 176), 0.85f);
    uint32_t greenP = plain("cardboard_boxes/paper_green", srgb(176, 208, 148), 0.85f);
    uint32_t spiralM = plain("cardboard_boxes/paper_edge", srgb(150, 142, 126), 0.8f);

    MeshBuilder cb, tp, mk, wb, bl, orn, dk;

    // ---- box 1: closed, taped, handwritten "32" -------------------------------------------
    {
        const float hx = 0.18f, hz = 0.15f, h = 0.20f;
        MeshBuilder b1;
        b1.roundedBox({-hx, 0, -hz}, {hx, h - 0.004f, hz}, 0.002f, 2);
        // top flaps meeting in the middle, slightly proud
        b1.roundedBox({-hx + 0.002f, h - 0.005f, -hz + 0.002f}, {-0.0015f, h, hz - 0.002f}, 0.0015f, 2);
        b1.roundedBox({0.0015f, h - 0.005f, -hz + 0.002f}, {hx - 0.002f, h - 0.0005f, hz - 0.002f}, 0.0015f, 2);
        put(cb, b1, translate({-0.04f, 0, -0.13f}) * rotateY(0.14f));
        // tape along the seam (over the top and down both front/back faces)
        MeshBuilder t1;
        t1.roundedBox({-0.0245f, h - 0.0012f, -hz - 0.0006f}, {0.0245f, h + 0.0012f, hz + 0.0006f}, 0.0006f, 1);
        t1.roundedBox({-0.0245f, h - 0.07f, hz - 0.0003f}, {0.0245f, h, hz + 0.0012f}, 0.0006f, 1);
        t1.roundedBox({-0.0245f, h - 0.07f, -hz - 0.0012f}, {0.0245f, h, -hz + 0.0003f}, 0.0006f, 1);
        put(tp, t1, translate({-0.04f, 0, -0.13f}) * rotateY(0.14f));
        // handwritten "32" on the room-facing side, upper left
        MeshBuilder n;
        vec3 o = {-0.13f, 0.085f, hz + 0.0012f};
        stroke(n, {{0.000f, 0.060f}, {0.012f, 0.070f}, {0.026f, 0.066f}, {0.030f, 0.052f}, {0.020f, 0.042f}, {0.010f, 0.041f},
                   {0.022f, 0.036f}, {0.031f, 0.024f}, {0.028f, 0.010f}, {0.015f, 0.002f}, {0.002f, 0.006f}}, o, 0.0016f);
        stroke(n, {{0.046f, 0.062f}, {0.056f, 0.072f}, {0.070f, 0.068f}, {0.076f, 0.054f}, {0.070f, 0.040f}, {0.056f, 0.026f},
                   {0.046f, 0.010f}, {0.048f, 0.002f}, {0.078f, 0.004f}}, o, 0.0016f);
        stroke(n, {{0.000f, -0.012f}, {0.040f, -0.008f}, {0.080f, -0.012f}}, o, 0.0012f);
        put(mk, n, translate({-0.04f, 0, -0.13f}) * rotateY(0.14f));
    }

    // ---- box 2: white printed box with a loose lid, resting on box 1 ---------------------------
    {
        const float hx = 0.19f, hz = 0.13f, h = 0.11f;
        MeshBuilder base;
        base.roundedBox({-hx, 0, -hz}, {hx, h, hz}, 0.0025f, 2);
        MeshBuilder lid;
        lid.roundedBox({-hx - 0.003f, h - 0.012f, -hz - 0.003f}, {hx + 0.003f, h + 0.004f, hz + 0.003f}, 0.0025f, 2);
        mat4 place = translate({-0.015f, 0.200f, -0.125f}) * rotateY(-0.10f);
        put(wb, base, place);
        // the lid is slightly shifted and tilted
        put(wb, lid, place * translate({0.012f, 0.0f, 0.016f}) * rotX(-2.2f) * rotZ(1.4f));
        // printed stripes (own design): blue band with an orange rule, front face
        MeshBuilder p1, p2;
        p1.roundedBox({-hx + 0.012f, 0.026f, hz - 0.0004f}, {hx - 0.012f, 0.060f, hz + 0.0012f}, 0.0004f, 1);
        p2.roundedBox({-hx + 0.012f, 0.064f, hz - 0.0004f}, {hx - 0.012f, 0.070f, hz + 0.0012f}, 0.0004f, 1);
        put(bl, p1, place);
        put(orn, p2, place);
        // a small blue block on the lid top
        MeshBuilder p4;
        p4.roundedBox({0.04f, h + 0.0035f, -0.07f}, {0.15f, h + 0.0048f, 0.0f}, 0.0004f, 1);
        put(bl, p4, place * translate({0.012f, 0.0f, 0.016f}) * rotX(-2.2f) * rotZ(1.4f));
    }

    // ---- box 3: open brown box with loose sheets, right side ----------------------------------
    {
        const float hx = 0.15f, hz = 0.12f, h = 0.17f, w = 0.004f;
        MeshBuilder b3;
        b3.roundedBox({-hx, 0, -hz}, {hx, w, hz}, 0.0015f, 1);                       // bottom
        b3.roundedBox({-hx, 0, -hz}, {-hx + w, h, hz}, 0.0015f, 1);                  // left
        b3.roundedBox({hx - w, 0, -hz}, {hx, h, hz}, 0.0015f, 1);                    // right
        b3.roundedBox({-hx, 0, -hz}, {hx, h, -hz + w}, 0.0015f, 1);                  // back
        b3.roundedBox({-hx, 0, hz - w}, {hx, h - 0.004f, hz}, 0.0015f, 1);           // front (lower)
        // flaps: front tipped out, back leaning back, sides splayed
        MeshBuilder f;
        f.roundedBox({-hx, 0, -w}, {hx, hz - 0.004f, 0}, 0.0012f, 1);
        put(b3, f, translate({0, h - 0.004f, hz}) * rotX(112.0f));
        f.roundedBox({-hx, 0, 0}, {hx, hz - 0.002f, w}, 0.0012f, 1);
        put(b3, f, translate({0, h, -hz}) * rotX(-58.0f));
        f.roundedBox({0, 0, -hz + 0.01f}, {w, hx - 0.03f, hz - 0.01f}, 0.0012f, 1);
        put(b3, f, translate({-hx, h, 0}) * rotZ(52.0f));
        f.roundedBox({-w, 0, -hz + 0.01f}, {0, hx - 0.03f, hz - 0.01f}, 0.0012f, 1);
        put(b3, f, translate({hx, h, 0}) * rotZ(-70.0f));
        put(cb, b3, translate({0.31f, 0, -0.14f}) * rotateY(-0.20f));
        // dark inner floor to fake the cavity depth
        MeshBuilder in;
        in.box({-hx + w, w, -hz + w}, {hx - w, w + 0.001f, hz - w});
        put(dk, in, translate({0.31f, 0, -0.14f}) * rotateY(-0.20f));
        // papers inside, fanned a little
        MeshBuilder p1, p2, p3;
        p1.roundedBox({-0.115f, 0.004f, -0.09f}, {0.115f, 0.125f, 0.09f}, 0.001f, 1);
        p2.roundedBox({-0.11f, 0.125f, -0.085f}, {0.11f, 0.150f, 0.085f}, 0.001f, 1);
        p3.roundedBox({-0.10f, 0.150f, -0.08f}, {0.10f, 0.176f, 0.08f}, 0.001f, 1);
        mat4 inb = translate({0.31f, 0, -0.14f}) * rotateY(-0.20f);
        put(m.b, p1, inb);
        m.emit(creamP);
        put(m.b, p2, inb * rotateY(0.10f));
        m.emit(pinkP);
        put(m.b, p3, inb * rotateY(-0.07f) * translate({0.005f, 0.0f, -0.005f}));
        m.emit(greenP);
    }

    m.b.append(cb);
    m.emit(card);
    m.b.append(tp);
    m.emit(tape);
    m.b.append(mk);
    m.emit(ink);
    m.b.append(wb);
    m.emit(white);
    m.b.append(bl);
    m.emit(blue);
    m.b.append(orn);
    m.emit(orange);
    m.b.append(dk);
    m.emit(dark);

    // ---- rolled map tube leaning against the wall in the left corner ---------------------------
    {
        MeshBuilder tube;
        tube.lathe({0, 0, 0}, {{tubeR, 0.0f}, {tubeR, tubeL}}, 40, true, false);
        // roll opening at the top: a cream paper core with the spiral of the layers
        MeshBuilder core;
        core.cylinder({0, tubeL - 0.006f, 0}, tubeR - 0.0012f, 0.0058f, 40);
        std::vector<vec3> sp;
        for (int i = 0; i <= 110; ++i) {
            float a = float(i) * 0.36f;
            float rr = (tubeR - 0.0035f) - 0.0062f * a / (2.0f * kPi);
            if (rr < 0.012f) break;
            sp.push_back({rr * std::cos(a), tubeL - 0.0004f, rr * std::sin(a)});
        }
        MeshBuilder spiral;
        spiral.tube(sp, 0.0009f, 4, true);
        // lean: base centre at (-0.33, 0, -0.16), top touching the wall (z = -0.30)
        const float lean = std::atan2(0.075f, tubeL);
        mat4 lt = translate({-0.335f, 0.0f, -0.16f}) * rotX(-lean / kDegToRad) * rotateY(1.1f);
        put(m.b, tube, lt);
        m.emit(mapM);
        put(m.b, core, lt);
        m.emit(creamP);
        put(m.b, spiral, lt);
        m.emit(spiralM);
    }
}
