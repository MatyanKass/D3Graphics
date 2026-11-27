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
    float ridge = 0.5f + 0.5f * std::sin(v * 6.2831853f * 75.0f);   // flutes show faintly through the liner
    float scuff = smooth(0.62f, 0.84f, pnoise(u * 9.0f, v * 9.0f, 9, 9, 6104));
    float dirt = smooth(0.68f, 0.90f, pnoise(u * 3.0f, v * 3.0f, 3, 3, 6105));
    float speck = smooth(0.86f, 0.97f, pnoise(u * 120.0f, v * 120.0f, 120, 120, 6107));   // dark fibre flecks
    float streak = pnoise(u * 2.0f, v * 90.0f, 2, 90, 6108);                              // liner-paper streaks
    vec3 base = srgb(176, 136, 92), light = srgb(198, 160, 114), grime = srgb(132, 100, 68);
    vec3 c = base * (0.92f + 0.14f * cloud) * (0.975f + 0.025f * ridge) * (0.95f + 0.05f * fibre * 2.0f * (0.5f + 0.5f * fibre2));
    c = c * (0.96f + 0.08f * streak);
    c = c * (1.0f - 0.30f * scuff) + light * (0.30f * scuff);
    c = c * (1.0f - 0.35f * dirt) + grime * (0.35f * dirt);
    c = c * (1.0f - 0.28f * speck);
    return vec4(c.x, c.y, c.z, clampf(0.84f - 0.10f * scuff + 0.04f * fibre, 0.6f, 0.95f));
}
float cardHeight(float u, float v) {
    float ridge = 0.5f + 0.5f * std::sin(v * 6.2831853f * 75.0f);
    float fibre = pnoise(u * 240.0f, v * 60.0f, 240, 60, 6106);
    return clampf(0.45f + 0.12f * ridge + 0.10f * (fibre - 0.5f), 0.0f, 1.0f);
}

// ---- invented printed wall map (the rolled tube) ---------------------------------------------
// Pastel countries cut by thin borders, a sea with a faint graticule, rows of tiny dashes that
// stand for place names and small city dots. The pattern is one tile and repeats seamlessly.
vec4 mapAlbedo(float u, float v) {
    float cont = pnoise(u * 2.0f, v * 2.0f, 2, 2, 6201) * 0.55f + pnoise(u * 5.0f, v * 5.0f, 5, 5, 6202) * 0.30f +
                 pnoise(u * 13.0f, v * 13.0f, 13, 13, 6203) * 0.15f;
    float land = smooth(0.545f, 0.56f, cont);
    float coast = smooth(0.49f, 0.545f, cont) * (1.0f - land);
    // Voronoi countries
    const int G = 13;
    float px = u * float(G), py = v * float(G);
    int cx = int(std::floor(px)), cy = int(std::floor(py));
    float d1 = 9.0f, d2 = 9.0f;
    int id1 = 0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            int gx = cx + i, gy = cy + j;
            int wx = ((gx % G) + G) % G, wy = ((gy % G) + G) % G;
            uint32_t h = ihash(wx, wy, 6210);
            float fx = float(gx) + 0.15f + 0.7f * float(h & 0xff) / 255.0f;
            float fy = float(gy) + 0.15f + 0.7f * float((h >> 8) & 0xff) / 255.0f;
            float d = std::sqrt((px - fx) * (px - fx) + (py - fy) * (py - fy));
            if (d < d1) { d2 = d1; d1 = d; id1 = int(h >> 16); }
            else if (d < d2) d2 = d;
        }
    float border = 1.0f - smooth(0.0f, 0.075f, d2 - d1);
    vec3 pal[6] = {srgb(172, 204, 128), srgb(236, 218, 138), srgb(238, 182, 130), srgb(226, 170, 176), srgb(200, 214, 160), srgb(226, 204, 160)};
    vec3 landc = pal[((id1 % 6) + 6) % 6];
    vec3 sea = srgb(104, 164, 214), shallow = srgb(150, 198, 232);
    vec3 ocean = sea * (1.0f - coast) + shallow * coast;
    float shade = pnoise(u * 34.0f, v * 34.0f, 34, 34, 6205);
    vec3 c = ocean * (1.0f - land) + landc * (0.94f + 0.10f * shade) * land;
    c = c * (1.0f - 0.50f * border * land);
    // graticule on the sea
    float gx = std::fabs(std::fmod(u * 16.0f, 1.0f) - 0.5f), gy = std::fabs(std::fmod(v * 16.0f, 1.0f) - 0.5f);
    float grat = smooth(0.486f, 0.5f, std::fmax(gx, gy));
    c = c * (1.0f - 0.10f * grat * (1.0f - land)) + vec3(0.8f, 0.9f, 0.95f) * (0.10f * grat * (1.0f - land));
    // place names: short horizontal dashes on a text grid
    float tcx = std::floor(u * 150.0f), tcy = std::floor(v * 70.0f);
    float th = float(ihash(int(tcx), int(tcy), 6220) & 0xffff) / 65535.0f;
    float inx = u * 150.0f - tcx, iny = v * 70.0f - tcy;
    float dash = (th > 0.80f) ? smooth(0.0f, 0.1f, inx) * smooth(1.0f, 0.88f, inx) * (1.0f - smooth(0.12f, 0.2f, std::fabs(iny - 0.5f))) : 0.0f;
    c = c * (1.0f - 0.60f * dash * land);
    // city dots
    float dcx = std::floor(u * 60.0f), dcy = std::floor(v * 60.0f);
    float dh = float(ihash(int(dcx), int(dcy), 6230) & 0xffff) / 65535.0f;
    float dd = std::sqrt((u * 60.0f - dcx - 0.5f) * (u * 60.0f - dcx - 0.5f) + (v * 60.0f - dcy - 0.5f) * (v * 60.0f - dcy - 0.5f));
    float dot = (dh > 0.88f) ? 1.0f - smooth(0.10f, 0.17f, dd) : 0.0f;
    c = c * (1.0f - 0.7f * dot * land);
    return vec4(c.x, c.y, c.z, 0.40f + 0.10f * land);
}

void put(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src = MeshBuilder();
}

// Shifts texture coordinates so repeated parts show different cuts of a tiling texture.
void shiftUv(MeshBuilder& mb, float du, float dv) {
    for (auto& v : mb.vertices) { v.u += du; v.v += dv; }
}

// Writes a stroke polyline (in the plane of a face) as a thin marker line.
void stroke(MeshBuilder& dst, const std::vector<vec2>& pts, vec3 origin, float r) {
    std::vector<vec3> path;
    for (const vec2& p : pts) path.push_back(origin + vec3(p.x, p.y, 0.0f));
    dst.tube(path, r, 5, true);
}

// A loosely crumpled sheet (plastic bag / paper) over the x-z plane, `w` x `d` metres, centred
// at the origin; `amp` is the height of the folds, `lift` bows the edges up.
void crumpled(MeshBuilder& dst, float w, float d, float amp, float lift, uint32_t seed) {
    MeshBuilder t;
    t.sheet(12, 12, [=](float s, float q) {
        float x = (s - 0.5f) * w, z = (q - 0.5f) * d;
        float n = pnoise(s * 3.0f + 5.0f, q * 3.0f + 5.0f, 64, 64, seed) - 0.5f;
        float n2 = pnoise(s * 7.0f + 9.0f, q * 7.0f + 9.0f, 64, 64, seed + 1) - 0.5f;
        float edge = (2.0f * s - 1.0f) * (2.0f * s - 1.0f) + (2.0f * q - 1.0f) * (2.0f * q - 1.0f);
        return vec3(x, amp * (1.6f * n + 0.7f * n2) + lift * edge, z);
    });
    dst.append(t);
}

// Open-top thin-walled box (bottom, 4 walls), local origin at the bottom centre.
void openBox(MeshBuilder& dst, float hx, float hz, float h, float w, float r) {
    dst.roundedBox({-hx, 0, -hz}, {hx, w, hz}, r, 1);
    dst.roundedBox({-hx, 0, -hz}, {-hx + w, h, hz}, r, 1);
    dst.roundedBox({hx - w, 0, -hz}, {hx, h, hz}, r, 1);
    dst.roundedBox({-hx, 0, -hz}, {hx, h, -hz + w}, r, 1);
    dst.roundedBox({-hx, 0, hz - w}, {hx, h, hz}, r, 1);
}

// A notebook lying flat: two thin covers, a spine strip and an inset block of pages.
void notebook(MeshBuilder& cover, MeshBuilder& pages, float w, float d, float t, const mat4& xf) {
    MeshBuilder c, p;
    c.roundedBox({-w / 2, 0, -d / 2}, {w / 2, 0.0016f, d / 2}, 0.0007f, 1);
    c.roundedBox({-w / 2, t - 0.0016f, -d / 2}, {w / 2, t, d / 2}, 0.0007f, 1);
    c.roundedBox({-w / 2, 0, -d / 2}, {-w / 2 + 0.0035f, t, d / 2}, 0.0012f, 1);
    p.roundedBox({-w / 2 + 0.0035f, 0.0016f, -d / 2 + 0.002f}, {w / 2 - 0.002f, t - 0.0016f, d / 2 - 0.002f}, 0.0003f, 1);
    put(cover, c, xf);
    put(pages, p, xf);
}
}  // namespace

D3_MODEL(cardboard_boxes, "Cardboard boxes, a white printed box and a rolled map tube on the chest", 0.85f, 1.12f, 0.48f) {
    using namespace showcase;

    Material mc;
    mc.name = "cardboard_boxes/cardboard";
    mc.albedo = vec3(1.0f);
    mc.albedoTexture = m.texture("cardboard_boxes/cardboard", cardAlbedo, cardHeight, 0.04f);
    mc.normalTexture = mc.albedoTexture;
    mc.uvScaleU = mc.uvScaleV = 1.0f / 0.6f;
    uint32_t card = m.material(mc);

    const float tubeR = 0.060f, tubeL = 1.10f;
    Material mm;
    mm.name = "cardboard_boxes/map";
    mm.albedo = vec3(1.0f);
    mm.albedoTexture = m.texture("cardboard_boxes/map", mapAlbedo, nullptr);
    mm.uvScaleU = 1.0f / (2.0f * kPi * tubeR);   // the print wraps exactly once around the roll
    mm.uvScaleV = 1.0f / (2.0f * kPi * tubeR);   // same scale along the roll, so nothing is stretched
    uint32_t mapM = m.material(mm);

    auto plain = [&](const char* name, vec3 a, float rough, float metal = 0.0f) {
        Material p;
        p.name = name;
        p.albedo = a;
        p.roughness = rough;
        p.metallic = metal;
        return m.material(p);
    };
    uint32_t tape = plain("cardboard_boxes/tape", srgb(176, 126, 74), 0.16f);
    uint32_t ink = plain("cardboard_boxes/marker", srgb(24, 24, 28), 0.45f);
    uint32_t white = plain("cardboard_boxes/white_board", srgb(216, 214, 206), 0.52f);
    uint32_t label = plain("cardboard_boxes/label", srgb(222, 222, 216), 0.38f);
    uint32_t blue = plain("cardboard_boxes/print_blue", srgb(40, 92, 160), 0.45f);
    uint32_t orange = plain("cardboard_boxes/print_orange", srgb(214, 110, 40), 0.45f);
    uint32_t dark = plain("cardboard_boxes/shadow_inside", srgb(96, 72, 48), 0.9f);
    uint32_t creamP = plain("cardboard_boxes/paper_cream", srgb(228, 224, 210), 0.85f);
    uint32_t pinkP = plain("cardboard_boxes/paper_pink", srgb(226, 150, 176), 0.85f);
    uint32_t greenP = plain("cardboard_boxes/paper_green", srgb(176, 208, 148), 0.85f);
    uint32_t film = plain("cardboard_boxes/plastic_film", srgb(170, 196, 222), 0.22f);
    uint32_t spiralM = plain("cardboard_boxes/paper_edge", srgb(150, 142, 126), 0.8f);
    uint32_t navy = plain("cardboard_boxes/cover_navy", srgb(36, 56, 104), 0.55f);
    uint32_t teal = plain("cardboard_boxes/cover_teal", srgb(40, 128, 128), 0.55f);
    uint32_t sand = plain("cardboard_boxes/cover_sand", srgb(206, 188, 140), 0.6f);
    uint32_t rubber = plain("cardboard_boxes/rubber_band", srgb(190, 52, 44), 0.55f);

    MeshBuilder cb, tp, mk, wb, bl, orn, dk, pg, cvN, cvT, cvS, lbl;

    // ---- box 1: closed, taped, handwritten "32", a shipping label on the right side -----------
    {
        const float hx = 0.18f, hz = 0.15f, h = 0.20f;
        const mat4 xf = translate({-0.04f, 0, -0.13f}) * rotateY(0.14f);
        MeshBuilder b1;
        b1.roundedBox({-hx, 0, -hz}, {hx, h - 0.005f, hz}, 0.0035f, 2);
        // top flaps meeting in the middle, slightly proud, with a dark slit between them
        b1.roundedBox({-hx + 0.002f, h - 0.006f, -hz + 0.002f}, {-0.0014f, h, hz - 0.002f}, 0.0018f, 2);
        b1.roundedBox({0.0014f, h - 0.006f, -hz + 0.002f}, {hx - 0.002f, h - 0.0006f, hz - 0.002f}, 0.0018f, 2);
        shiftUv(b1, 0.21f, 0.07f);
        put(cb, b1, xf);
        MeshBuilder slit;
        slit.box({-0.0016f, h - 0.0062f, -hz + 0.003f}, {0.0016f, h - 0.0052f, hz - 0.003f});
        put(dk, slit, xf);
        // tape along the seam: over the top, down both short faces, with ragged torn ends
        MeshBuilder t1;
        t1.roundedBox({-0.0245f, h - 0.0012f, -hz - 0.0006f}, {0.0245f, h + 0.0012f, hz + 0.0006f}, 0.0006f, 1);
        t1.roundedBox({-0.0245f, h - 0.075f, hz - 0.0003f}, {0.0245f, h, hz + 0.0012f}, 0.0006f, 1);
        t1.roundedBox({-0.0245f, h - 0.060f, -hz - 0.0012f}, {0.0245f, h, -hz + 0.0003f}, 0.0006f, 1);
        // a loose, slightly lifted tape tab at the bottom of the front strip
        t1.roundedBox({-0.0235f, h - 0.0885f, hz + 0.0006f}, {0.0215f, h - 0.0745f, hz + 0.0014f}, 0.0004f, 1);
        put(tp, t1, xf);
        // handwritten "32" on the room-facing side, upper left
        MeshBuilder n;
        vec3 o = {-0.13f, 0.085f, hz + 0.0012f};
        stroke(n, {{0.000f, 0.060f}, {0.012f, 0.070f}, {0.026f, 0.066f}, {0.030f, 0.052f}, {0.020f, 0.042f}, {0.010f, 0.041f},
                   {0.022f, 0.036f}, {0.031f, 0.024f}, {0.028f, 0.010f}, {0.015f, 0.002f}, {0.002f, 0.006f}}, o, 0.0016f);
        stroke(n, {{0.046f, 0.062f}, {0.056f, 0.072f}, {0.070f, 0.068f}, {0.076f, 0.054f}, {0.070f, 0.040f}, {0.056f, 0.026f},
                   {0.046f, 0.010f}, {0.048f, 0.002f}, {0.078f, 0.004f}}, o, 0.0016f);
        stroke(n, {{0.000f, -0.012f}, {0.040f, -0.008f}, {0.080f, -0.012f}}, o, 0.0012f);
        put(mk, n, xf);
        // shipping label on the +x side: a plain white sticker with text bars and a block of bars
        MeshBuilder lb, bars;
        lb.roundedBox({hx - 0.0004f, 0.095f, -0.085f}, {hx + 0.0010f, 0.170f, 0.035f}, 0.0004f, 1);
        for (int i = 0; i < 4; ++i) {
            float w = 0.074f - 0.012f * float(i % 3);
            bars.box({hx + 0.0008f, 0.158f - 0.009f * float(i), -0.078f}, {hx + 0.0016f, 0.161f - 0.009f * float(i), -0.078f + w});
        }
        float zz = -0.078f;
        for (int i = 0; i < 16; ++i) {
            float bw = 0.0011f + 0.0009f * float(ihash(i, 3, 6301) & 3);
            bars.box({hx + 0.0008f, 0.100f, zz}, {hx + 0.0016f, 0.120f, zz + bw});
            zz += bw + 0.0015f;
        }
        // a second, smaller sticker on the front face next to the number
        lb.roundedBox({0.050f, 0.040f, hz - 0.0004f}, {0.160f, 0.112f, hz + 0.0010f}, 0.0004f, 1);
        for (int i = 0; i < 4; ++i) {
            float w = 0.092f - 0.016f * float(i % 3);
            bars.box({0.058f, 0.100f - 0.009f * float(i), hz + 0.0008f}, {0.058f + w, 0.103f - 0.009f * float(i), hz + 0.0016f});
        }
        bars.box({0.058f, 0.050f, hz + 0.0008f}, {0.100f, 0.058f, hz + 0.0016f});
        put(lbl, lb, xf);
        put(mk, bars, xf);
    }

    // ---- box 2: white open box on box 1, flaps splayed, plastic film and paper inside -------------
    {
        const float hx = 0.19f, hz = 0.13f, h = 0.12f, w = 0.003f;
        const mat4 place = translate({-0.015f, 0.200f, -0.125f}) * rotateY(-0.10f);
        MeshBuilder base;
        openBox(base, hx, hz, h, w, 0.0016f);
        // flaps: front one folded far out and down, back one leaning back, sides half open
        MeshBuilder f;
        f.roundedBox({-hx, 0, -w}, {hx, hz - 0.004f, 0}, 0.0012f, 1);
        put(base, f, translate({0, h, hz}) * rotX(-128.0f) * translate({0, 0, 0}));
        f.roundedBox({-hx, 0, 0}, {hx, hz - 0.002f, w}, 0.0012f, 1);
        put(base, f, translate({0, h, -hz}) * rotX(-72.0f));
        f.roundedBox({0, 0, -hz + 0.01f}, {w, hx - 0.07f, hz - 0.01f}, 0.0012f, 1);
        put(base, f, translate({-hx, h, 0}) * rotZ(38.0f));
        f.roundedBox({-w, 0, -hz + 0.01f}, {0, hx - 0.07f, hz - 0.01f}, 0.0012f, 1);
        put(base, f, translate({hx, h, 0}) * rotZ(-26.0f));
        put(wb, base, place);
        // printed stripes (own design) on the front face
        MeshBuilder p1, p2;
        p1.roundedBox({-hx + 0.012f, 0.030f, hz - 0.0004f}, {hx - 0.012f, 0.066f, hz + 0.0012f}, 0.0004f, 1);
        p2.roundedBox({-hx + 0.012f, 0.070f, hz - 0.0004f}, {hx - 0.012f, 0.076f, hz + 0.0012f}, 0.0004f, 1);
        put(bl, p1, place);
        put(orn, p2, place);
        // dark inside of the box (the cavity), and contents: crumpled film plus loose sheets
        MeshBuilder in;
        in.box({-hx + w, 0.02f, -hz + w}, {hx - w, 0.0215f, hz - w});
        put(dk, in, place);
        MeshBuilder c1;
        crumpled(c1, 0.30f, 0.20f, 0.030f, 0.012f, 6311);
        put(m.b, c1, place * translate({-0.02f, h - 0.012f, 0.0f}) * rotateY(0.3f));
        m.emit(film, true);
        crumpled(c1, 0.26f, 0.17f, 0.022f, 0.010f, 6313);
        put(m.b, c1, place * translate({0.06f, h - 0.002f, -0.01f}) * rotateY(-0.5f) * rotX(4.0f));
        m.emit(creamP, true);
    }

    // ---- box 3: open brown box with a stack of paper, three loose sheets sticking out -----------
    {
        const float hx = 0.15f, hz = 0.12f, h = 0.17f, w = 0.004f;
        const mat4 xf = translate({0.31f, 0, -0.14f}) * rotateY(-0.20f);
        MeshBuilder b3;
        openBox(b3, hx, hz, h, w, 0.0015f);
        shiftUv(b3, 0.37f, 0.52f);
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
        put(cb, b3, xf);
        MeshBuilder in;
        in.box({-hx + w, w, -hz + w}, {hx - w, w + 0.001f, hz - w});
        put(dk, in, xf);
        // paper stack filling the lower part of the box (edges of the sheets show as a cream block)
        MeshBuilder stack;
        stack.roundedBox({-0.112f, 0.004f, -0.085f}, {0.112f, 0.105f, 0.085f}, 0.001f, 1);
        put(pg, stack, xf * rotateY(0.04f));
        // three loose sheets, each a gently curled sheet standing up out of the box at its own angle
        auto sheetUp = [&](float cx, float cz, float ry, float tiltX, float tiltZ, float w2, float hh, uint32_t seed, uint32_t mat) {
            MeshBuilder sh;
            sh.sheet(8, 8, [=](float s, float q) {
                float x = (s - 0.5f) * w2;
                float curl = 0.012f * std::sin(q * 2.4f + float(seed % 7)) + 0.006f * (pnoise(s * 3 + 1, q * 3 + 1, 64, 64, seed) - 0.5f);
                return vec3(x, q * hh, curl + 0.01f * (s - 0.5f) * q);
            });
            put(m.b, sh, xf * translate({cx, 0.103f, cz}) * rotateY(ry) * rotX(tiltX) * rotZ(tiltZ));
            m.emit(mat, true);
        };
        sheetUp(-0.045f, -0.02f, 0.25f, -9.0f, 5.0f, 0.205f, 0.098f, 6321, creamP);
        sheetUp(0.040f, 0.015f, -0.18f, 7.0f, -6.0f, 0.200f, 0.082f, 6323, pinkP);
        sheetUp(0.0f, 0.045f, 0.10f, 13.0f, 3.0f, 0.195f, 0.062f, 6325, greenP);
    }

    // ---- a short stack of notebooks lying in front of box 1 ------------------------------------------
    notebook(cvN, pg, 0.150f, 0.208f, 0.012f, translate({-0.205f, 0.0f, 0.075f}) * rotateY(0.20f));
    notebook(cvT, pg, 0.148f, 0.204f, 0.009f, translate({-0.200f, 0.012f, 0.077f}) * rotateY(0.07f));
    notebook(cvS, pg, 0.150f, 0.210f, 0.007f, translate({-0.207f, 0.021f, 0.074f}) * rotateY(0.30f));

    m.b.append(cb);
    m.emit(card);
    m.b.append(tp);
    m.emit(tape);
    m.b.append(mk);
    m.emit(ink);
    m.b.append(wb);
    m.emit(white);
    m.b.append(lbl);
    m.emit(label);
    m.b.append(bl);
    m.emit(blue);
    m.b.append(orn);
    m.emit(orange);
    m.b.append(dk);
    m.emit(dark);
    m.b.append(pg);
    m.emit(creamP);
    m.b.append(cvN);
    m.emit(navy);
    m.b.append(cvT);
    m.emit(teal);
    m.b.append(cvS);
    m.emit(sand);

    // ---- rolled map tube leaning against the wall in the left corner ---------------------------
    {
        // lean: base centre at (-0.335, 0, -0.16), top touching the wall (z = -0.30)
        const float lean = std::atan2(0.075f, tubeL);
        mat4 lt = translate({-0.335f, 0.0f, -0.16f}) * rotX(-lean / kDegToRad) * rotateY(1.1f);
        // three lengths of the same roll, each with its own cut of the print (no visible repeat)
        const float seg = tubeL / 3.0f;
        for (int i = 0; i < 3; ++i) {
            MeshBuilder tube;
            tube.lathe({0, float(i) * seg, 0}, {{tubeR, 0.0f}, {tubeR, seg}}, 40, i == 0, false);
            for (auto& v : tube.vertices) { v.u += 0.31f * float(i); v.v = v.v + float(i) * 0.19f; }
            put(m.b, tube, lt);
        }
        m.emit(mapM);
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
        put(m.b, core, lt);
        m.emit(creamP);
        put(m.b, spiral, lt);
        m.emit(spiralM);
        // two rubber bands round the roll, one a little crooked
        MeshBuilder rb;
        for (int k = 0; k < 2; ++k) {
            std::vector<vec3> ring;
            float y = k == 0 ? 0.16f : 0.92f, tilt = k == 0 ? 0.0f : 0.05f;
            for (int i = 0; i <= 28; ++i) {
                float a = 2.0f * kPi * float(i) / 28.0f;
                ring.push_back({(tubeR + 0.0012f) * std::cos(a), y + tilt * std::cos(a) * 0.5f, (tubeR + 0.0012f) * std::sin(a)});
            }
            rb.tube(ring, 0.0022f, 6, false);
        }
        put(m.b, rb, lt);
        m.emit(rubber);
    }
}
