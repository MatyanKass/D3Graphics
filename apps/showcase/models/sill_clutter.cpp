// The clutter on the window sill (owner's room), as one model. Origin: centre of the pile on
// the sill surface (y = 0 is the sill top), front (towards the room) is +Z, +X is to the
// right as seen from the room. Left to right: a clear plastic organizer box with a lime
// latch lid full of small parts and a white router with antennas on top of it, a roll of
// packing tape, a coil of black cable and a loose blue network cable, cardboard pieces, a
// black notebook, a joystick-like black knob, a white wall plate, a dark wooden board, a
// white USB charger, a red screwdriver, a small organizer, an old cloth, a cream cylinder,
// a pink and a black hot glue gun, crumpled blue latex gloves, a red-orange waist bag, a
// blue pencil case, binoculars, a steel cup with a paper roll, a white bottle and a jar.
// All designs are generic (no logos or markings).
#include "model.h"

namespace {
using namespace showcase;

// ---- Textures ------------------------------------------------------------------------------
// Anisotropic tileable value noise (periods in lattice cells over the unit tile).
float lat(int ix, int iy, int px, int py, uint32_t seed) {
    ix = ((ix % px) + px) % px;
    iy = ((iy % py) + py) % py;
    uint32_t h = uint32_t(ix) * 374761393u + uint32_t(iy) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFF) / float(0x1000000);
}
float vnoise(float x, float y, int px, int py, uint32_t seed) {
    int ix = int(std::floor(x)), iy = int(std::floor(y));
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float a = lat(ix, iy, px, py, seed), b = lat(ix + 1, iy, px, py, seed);
    float c = lat(ix, iy + 1, px, py, seed), d = lat(ix + 1, iy + 1, px, py, seed);
    float top = a + (b - a) * fx, bot = c + (d - c) * fx;
    return top + (bot - top) * fy;
}
float tnoise(float u, float v, int cx, int cy, int octaves, uint32_t seed) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * vnoise(u * cx, v * cy, cx, cy, seed + o * 17);
        norm += amp;
        amp *= 0.5f; cx *= 2; cy *= 2;
    }
    return sum / norm;
}

// Kraft cardboard face (tile 0.25 m): brown paper fibres, faint corrugation ripple (4 mm pitch),
// dust and a few darker stains. Corrugation runs along v.
vec4 cardAlbedo(float u, float v) {
    float fibre = tnoise(u, v, 60, 8, 3, 8101);
    float cloud = tnoise(u, v, 4, 4, 4, 8102);
    float ripple = 0.5f + 0.5f * std::sin(u * 62.0f * 6.2831853f + 1.3f * tnoise(u, v, 6, 6, 2, 8103));
    float stain = std::max(0.0f, tnoise(u, v, 3, 3, 3, 8104) - 0.62f) * 2.2f;
    vec3 base = srgb(164, 126, 86), dark = srgb(120, 88, 58);
    float k = clampf(0.55f * cloud + 0.35f * stain + 0.3f * (fibre - 0.5f), 0.0f, 1.0f);
    vec3 c = base * (1.0f - k) + dark * k;
    c = c * (0.955f + 0.045f * ripple) * (0.94f + 0.12f * fibre);
    return vec4(c.x, c.y, c.z, 0.82f + 0.1f * fibre);
}
float cardHeight(float u, float v) {
    float ripple = 0.5f + 0.5f * std::sin(u * 62.0f * 6.2831853f + 1.3f * tnoise(u, v, 6, 6, 2, 8103));
    return 0.65f * ripple + 0.35f * tnoise(u, v, 60, 8, 2, 8101);
}

// Neutral plain-weave textile (tile 0.06 m, 48 threads): near-white so the material albedo tints it.
vec4 weaveAlbedo(float u, float v) {
    float x = u * 48.0f, y = v * 48.0f;
    int i = int(std::floor(x)), j = int(std::floor(y));
    float fu = x - i, fv = y - j;
    bool warpOver = ((i + j) & 1) == 0;
    float h = warpOver ? std::sin(3.14159f * fu) : std::sin(3.14159f * fv);
    float yarn = tnoise(u, v, 96, 96, 2, 8111);
    float k = (0.80f + 0.20f * h) * (0.93f + 0.14f * yarn);
    return vec4(k, k, k, 0.90f - 0.06f * h);
}
float weaveHeight(float u, float v) {
    float x = u * 48.0f, y = v * 48.0f;
    int i = int(std::floor(x)), j = int(std::floor(y));
    float fu = x - i, fv = y - j;
    bool warpOver = ((i + j) & 1) == 0;
    return 0.25f + 0.75f * (warpOver ? std::sin(3.14159f * fu) : std::sin(3.14159f * fv));
}

// ---- Geometry helpers ----------------------------------------------------------------------
void addTo(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src.vertices.clear();
    src.indices.clear();
}
mat4 Y(float deg) { return rotateY(deg * kDegToRad); }
mat4 T(float x, float y, float z) { return translate({x, y, z}); }

std::vector<vec3> smooth(const std::vector<vec3>& p, int sub = 6) {
    std::vector<vec3> out;
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        vec3 p0 = p[i == 0 ? 0 : i - 1], p1 = p[i], p2 = p[i + 1], p3 = p[i + 2 < p.size() ? i + 2 : i + 1];
        for (int k = 0; k < sub; ++k) {
            float t = float(k) / sub, t2 = t * t, t3 = t2 * t;
            out.push_back((p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f);
        }
    }
    out.push_back(p.back());
    return out;
}

// Flat ribbon (webbing, cloth strip) along a smooth path, lying on the surface.
void ribbon(MeshBuilder& dst, const std::vector<vec3>& pts, float width) {
    std::vector<vec3> p = smooth(pts, 5);
    const int n = int(p.size());
    dst.sheet(1, n - 1, [&](float s, float t) {
        int i = std::min(int(t * (n - 1)), n - 2);
        float w = t * (n - 1) - i;
        vec3 c = p[i] + (p[i + 1] - p[i]) * w;
        vec3 tan = normalize(p[i + 1] - p[i]);
        vec3 side = normalize(cross(tan, vec3(0, 1, 0)));
        return c + side * ((s - 0.5f) * width);
    });
}

// Crumpled thin sheet blob (latex glove, cloth lump): displaced ellipsoid, flattened at the bottom.
void crumple(MeshBuilder& dst, vec3 c, vec3 r, uint32_t seed, float amp, int nu = 20, int nv = 12) {
    dst.sheet(nu, nv, [&](float s, float t) {
        float th = 2.0f * kPi * s, ph = kPi * (0.04f + 0.92f * t);
        vec3 d(std::sin(ph) * std::cos(th), std::cos(ph), std::sin(ph) * std::sin(th));
        float n1 = noise3(d.x * 2.1f + 5.0f, d.y * 2.1f + 5.0f, d.z * 2.1f + 5.0f, seed);
        float n2 = noise3(d.x * 5.3f + 9.0f, d.y * 5.3f + 9.0f, d.z * 5.3f + 9.0f, seed + 7);
        float ridge = 1.0f - std::abs(2.0f * n2 - 1.0f);
        float k = 1.0f + amp * ((n1 - 0.5f) * 1.6f + 0.55f * (ridge - 0.5f));
        vec3 p = c + vec3(r.x * d.x * k, r.y * d.y * k, r.z * d.z * k);
        p.y = std::max(p.y, 0.0015f);
        return p;
    });
}

// A crumpled latex glove: a bunched palm/cuff blob with five fingers flopping out over the sill.
void latexGlove(MeshBuilder& dst, vec3 c, float scl, float yawDeg, uint32_t seed) {
    MeshBuilder g;
    crumple(g, {0, 0.014f * scl, 0}, {0.040f * scl, 0.018f * scl, 0.030f * scl}, seed, 0.6f, 16, 10);
    // fingers: short bent tubes with rounded tips, spread like a fan, lying on the sill
    for (int i = 0; i < 5; ++i) {
        float f = (i - 2.0f) / 2.0f;                     // -1 .. 1
        float len = (i == 0 ? 0.040f : 0.056f - 0.006f * std::abs(f)) * scl;
        float a = 0.20f + f * 0.62f + 0.10f * std::sin(seed * 0.7f + i * 2.3f);   // fan angle
        float ca = std::cos(a), sa = std::sin(a);
        float bend = (i % 2 ? 1.0f : -1.0f) * 0.014f * scl;
        std::vector<vec3> p;
        for (int k = 0; k <= 4; ++k) {
            float u = k / 4.0f;
            float d = 0.026f * scl + len * u;
            float lift = 0.012f * scl * (1.0f - u) + 0.0052f * scl;
            p.push_back({ca * d - sa * bend * u * u, std::max(0.0052f * scl, lift), sa * d + ca * bend * u * u});
        }
        g.tube(p, 0.0054f * scl, 6, true);
        g.sphere(p.back(), 0.0054f * scl, 6, 4);
    }
    // wrinkled cuff ring at the back
    g.tube({{-0.030f * scl, 0.014f * scl, -0.018f * scl}, {-0.036f * scl, 0.020f * scl, 0.0f}, {-0.030f * scl, 0.014f * scl, 0.018f * scl}}, 0.0042f * scl, 6, true);
    addTo(dst, g, T(c.x, 0.0f, c.z) * Y(yawDeg));
}

// Hot glue gun lying on its side; body along +X, nose at +X. Origin at the centre of the housing.
void glueGun(MeshBuilder& body, MeshBuilder& accent, MeshBuilder& tipB, MeshBuilder& wire, MeshBuilder& stick, float scl) {
    MeshBuilder t;
    t.roundedBox({-0.058f, -0.019f, -0.017f}, {0.056f, 0.019f, 0.017f}, 0.011f, 2);
    addTo(body, t, scale({scl, scl, scl}));
    t.roundedBox({-0.012f, -0.075f, -0.0135f}, {0.014f, 0.004f, 0.0135f}, 0.007f, 1);   // handle
    addTo(body, t, scale({scl, scl, scl}) * T(-0.020f, 0.0f, 0.0f) * rotZ(-16.0f));
    t.roundedBox({-0.003f, -0.030f, -0.007f}, {0.004f, -0.008f, 0.007f}, 0.002f, 1);      // trigger
    addTo(accent, t, scale({scl, scl, scl}) * T(0.020f, 0.0f, 0.0f));
    t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.011f, 0.0f}, {0.0078f, 0.022f}, {0.0042f, 0.040f}, {0.0f, 0.042f}}, 12, false, true);
    addTo(tipB, t, scale({scl, scl, scl}) * T(0.055f, 0.0f, 0.0f) * rotZ(-90.0f));
    // glue stick feeding in from the back, with a few vent slits and a nozzle collar
    t.cylinder({0, -0.060f, 0}, 0.0055f, 0.075f, 8);
    addTo(stick, t, scale({scl, scl, scl}) * T(-0.050f, 0.0f, 0.0f) * rotZ(90.0f));
    for (int i = 0; i < 5; ++i) {
        t.box({-0.0012f, 0.017f, -0.010f}, {0.0012f, 0.0196f, 0.010f});
        addTo(accent, t, scale({scl, scl, scl}) * T(-0.030f + i * 0.009f, 0.0f, 0.0f));
    }
    t.lathe({0, 0, 0}, {{0.0125f, 0.0f}, {0.0125f, 0.006f}}, 12, false, false);
    addTo(wire, t, scale({scl, scl, scl}) * T(0.050f, 0.0f, 0.0f) * rotZ(-90.0f));
    // wire rest legs under the nose
    t.tube({{0.040f, -0.004f, -0.012f}, {0.050f, -0.018f, -0.012f}, {0.062f, -0.018f, 0.0f}, {0.050f, -0.018f, 0.012f}, {0.040f, -0.004f, 0.012f}}, 0.0013f, 5, true);
    addTo(wire, t, scale({scl, scl, scl}));
}
}  // namespace

D3_MODEL(sill_clutter, "Window sill clutter: organizer, router, tape, glue guns, gloves, bag, pencil case, bottles", 1.50f, 0.24f, 0.43f) {
    using namespace showcase;

    // ---- Materials -----------------------------------------------------------------------
    auto plain = [&](const char* name, vec3 albedo, float rough, float metal = 0.0f) {
        Material mt; mt.name = std::string("sill_clutter/") + name; mt.albedo = albedo; mt.roughness = rough; mt.metallic = metal;
        return m.material(mt);
    };
    Material cm; cm.name = "sill_clutter/cardboard"; cm.albedo = vec3(1.0f);
    cm.albedoTexture = m.texture("sill_clutter/cardboard", cardAlbedo, cardHeight, 0.5f);
    cm.normalTexture = cm.albedoTexture;
    cm.uvScaleU = cm.uvScaleV = 1.0f / 0.25f;
    uint32_t card = m.material(cm);

    Material wv; wv.name = "sill_clutter/weave"; wv.albedo = vec3(1.0f);
    wv.albedoTexture = m.texture("sill_clutter/weave", weaveAlbedo, weaveHeight, 0.7f);
    wv.normalTexture = wv.albedoTexture;
    wv.uvScaleU = wv.uvScaleV = 1.0f / 0.06f;
    auto weave = [&](const char* name, vec3 tint) { Material x = wv; x.name = std::string("sill_clutter/") + name; x.albedo = tint; return m.material(x); };
    uint32_t bagM = weave("bag_orange", srgb(214, 78, 36));
    uint32_t caseM = weave("case_blue", srgb(28, 62, 150));
    uint32_t clothM = weave("cloth", srgb(196, 192, 178));
    uint32_t sillClothRed = weave("rag_red", srgb(120, 40, 34));
    uint32_t ragOrange = weave("rag_orange", srgb(222, 112, 40));
    uint32_t webM = weave("webbing", srgb(22, 22, 24));

    uint32_t blackP = plain("black_plastic", srgb(24, 24, 26), 0.42f);
    uint32_t blackRub = plain("black_rubber", srgb(18, 18, 19), 0.75f);
    uint32_t whiteP = plain("white_plastic", srgb(224, 224, 218), 0.38f);
    uint32_t limeP = plain("lime_plastic", srgb(148, 198, 44), 0.42f);
    uint32_t pinkP = plain("pink_plastic", srgb(214, 80, 112), 0.40f);
    uint32_t creamP = plain("cream_plastic", srgb(226, 214, 180), 0.45f);
    uint32_t yellowP = plain("yellow_plastic", srgb(225, 190, 40), 0.40f);
    uint32_t redP = plain("red_plastic", srgb(190, 30, 28), 0.40f);
    uint32_t blueP = plain("blue_plastic", srgb(30, 70, 170), 0.40f);
    uint32_t greenP = plain("green_plastic", srgb(40, 150, 70), 0.40f);
    uint32_t steel = plain("steel", vec3(0.55f), 0.30f, 1.0f);
    uint32_t brass = plain("brass", vec3(0.90f, 0.70f, 0.31f), 0.35f, 1.0f);
    uint32_t glove = plain("latex_blue", srgb(76, 134, 214), 0.22f);
    uint32_t wood = plain("dark_wood", srgb(58, 38, 28), 0.55f);
    uint32_t notebook = plain("notebook", srgb(34, 33, 34), 0.60f);
    uint32_t tapeM = plain("tape", srgb(176, 140, 92), 0.18f);
    uint32_t paper = plain("paper", srgb(222, 220, 212), 0.85f);
    uint32_t cableBlue = plain("cable_blue", srgb(30, 70, 190), 0.45f);
    uint32_t glass = plain("clear", vec3(1.0f), 0.0f);

    // Builders per material, emitted at the end (keeps draws low).
    MeshBuilder bRagO, bBlack, bRub, bWhite, bLime, bPink, bCream, bYellow, bRed, bBlue, bGreen, bSteel, bBrass, bGlass, bCard, bWood,
        bNote, bTape, bPaper, bCableBlue, bGlove, bBag, bCase, bCloth, bRag, bWeb;
    MeshBuilder t;   // scratch

    // ======================= Left cluster ==========================================
    // --- Clear organizer box with lid, lime latches, full of small parts ---
    {
        const float W = 0.300f, D = 0.200f, H = 0.118f, wall = 0.0022f;
        mat4 place = T(-0.480f, 0.0f, -0.195f) * Y(-4.0f);
        // tray walls leaning outwards by 3 degrees; base
        MeshBuilder g;
        g.roundedBox({-W / 2 + 0.004f, 0.0f, -D / 2 + 0.004f}, {W / 2 - 0.004f, 0.003f, D / 2 - 0.004f}, 0.001f, 1);
        for (int side = 0; side < 4; ++side) {
            MeshBuilder w;
            float len = (side < 2) ? W : D;
            w.roundedBox({-len / 2, 0.0f, -wall / 2}, {len / 2, H, wall / 2}, 0.0007f, 1);
            mat4 lean = rotX(side == 0 ? -3.0f : (side == 1 ? 3.0f : -3.0f));
            mat4 pos;
            if (side == 0) pos = T(0, 0, D / 2 - wall / 2) * lean;
            else if (side == 1) pos = T(0, 0, -D / 2 + wall / 2) * lean;
            else if (side == 2) pos = T(W / 2 - wall / 2, 0, 0) * Y(90.0f) * lean;
            else pos = T(-W / 2 + wall / 2, 0, 0) * Y(90.0f) * rotX(3.0f);
            if (side == 2) pos = T(W / 2 - wall / 2, 0, 0) * Y(90.0f) * rotX(3.0f);
            addTo(g, w, pos);
        }
        // lid: slightly domed clear plate with a rim
        MeshBuilder lid;
        lid.roundedBox({-W / 2 - 0.002f, H, -D / 2 - 0.002f}, {W / 2 + 0.002f, H + 0.0035f, D / 2 + 0.002f}, 0.0012f, 1);
        lid.roundedBox({-W / 2 + 0.006f, H - 0.006f, -D / 2 + 0.006f}, {W / 2 - 0.006f, H, -D / 2 + 0.0075f}, 0.0005f, 1);
        addTo(g, lid, mat4::identity());
        addTo(bGlass, g, place);
        // lime carry handles: bent loops standing on both long sides of the lid, with feet on the wall
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            float z = sgn * (D / 2 + 0.0035f);
            t.tube(smooth({{-0.046f, H - 0.020f, z}, {-0.046f, H + 0.012f, z}, {-0.040f, H + 0.021f, z}, {0.040f, H + 0.021f, z},
                           {0.046f, H + 0.012f, z}, {0.046f, H - 0.020f, z}}, 4), 0.0030f, 8, true);
            addTo(bLime, t, place);
            t.roundedBox({-0.052f, H - 0.026f, z - 0.003f}, {0.052f, H - 0.016f, z + 0.002f}, 0.0015f, 1);
            addTo(bLime, t, place);
        }
        // hinge clips on the short sides
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            MeshBuilder l;
            l.roundedBox({sgn * W / 2 - 0.004f, H - 0.012f, -0.020f}, {sgn * W / 2 + 0.004f, H + 0.006f, 0.020f}, 0.002f, 1);
            addTo(bLime, l, place);
        }
        // small parts inside: dull boxes, chips, pens, cards
        for (int i = 0; i < 30; ++i) {
            float rx = m.rng.uniform(), rz = m.rng.uniform(), rs = m.rng.uniform(), rr = m.rng.uniform();
            float sx = 0.008f + 0.020f * rs, sz = 0.008f + 0.016f * m.rng.uniform(), sy = 0.005f + 0.022f * m.rng.uniform();
            float cx = (-W / 2 + 0.025f) + (W - 0.05f) * rx, cz = (-D / 2 + 0.025f) + (D - 0.05f) * rz;
            float base = (i % 3 == 0) ? 0.004f + 0.02f * m.rng.uniform() : 0.003f;
            t.box({-sx / 2, 0.0f, -sz / 2}, {sx / 2, sy, sz / 2});
            MeshBuilder* dst;
            switch (i % 9) { case 0: dst = &bWhite; break; case 1: dst = &bBlack; break; case 2: dst = &bCard; break; case 3: dst = &bPaper; break;
                             case 4: dst = &bRed; break; case 5: dst = &bNote; break; case 6: dst = &bWhite; break; case 7: dst = &bBlue; break; default: dst = &bBlack; break; }
            addTo(*dst, t, place * T(cx, base, cz) * Y(rr * 180.0f));
        }
        for (int i = 0; i < 7; ++i) {   // pens and markers lying in the box
            float rz = -D / 2 + 0.03f + (D - 0.06f) * (i + 0.5f) / 7.0f;
            t.cylinder({0, 0, 0}, 0.0042f, 0.11f + 0.02f * (i % 3), 8);
            MeshBuilder* dst = (i % 3 == 0) ? &bBlue : ((i % 3 == 1) ? &bBlack : &bRed);
            addTo(*dst, t, place * T(-0.07f + 0.02f * (i % 2), 0.006f + 0.004f * (i % 2), rz) * Y(90.0f + 6.0f * i - 18.0f) * rotZ(90.0f));
        }
        // twist puzzle: orange cube standing on its corner-ish with lighter facets
        t.roundedBox({-0.022f, 0.0f, -0.022f}, {0.022f, 0.044f, 0.022f}, 0.003f, 1);
        addTo(bYellow, t, place * T(0.085f, 0.012f, -0.01f) * Y(32.0f) * rotX(8.0f));
        t.roundedBox({-0.016f, 0.0f, -0.016f}, {0.016f, 0.020f, 0.016f}, 0.002f, 1);
        addTo(bRed, t, place * T(0.088f, 0.055f, -0.01f) * Y(32.0f) * rotX(8.0f) * rotZ(45.0f));
        // a paper label stuck on the front wall
        t.box({-0.036f, 0.0f, -0.0003f}, {0.036f, 0.026f, 0.0003f});
        addTo(bPaper, t, place * T(-0.060f, 0.060f, D / 2 + 0.0004f) * rotX(-3.0f));
        // loose screws, nuts and a rubber band scattered in the tray
        for (int i = 0; i < 14; ++i) {
            float rx = m.rng.uniform(), rz = m.rng.uniform(), rr = m.rng.uniform();
            t.cylinder({0, -0.004f, 0}, 0.0016f, 0.008f, 6);
            addTo(bSteel, t, place * T(-W / 2 + 0.03f + (W - 0.06f) * rx, 0.005f, -D / 2 + 0.03f + (D - 0.06f) * rz) * Y(rr * 180.0f) * rotZ(90.0f));
        }
        // cards stack
        for (int i = 0; i < 5; ++i) {
            t.box({-0.040f, 0.0f, -0.026f}, {0.040f, 0.0025f, 0.026f});
            addTo(i % 2 ? bPaper : bBlue, t, place * T(-0.085f, 0.003f + i * 0.0026f, 0.045f) * Y(i * 6.0f));
        }
        // white toy blob
        t.sphere({0, 0, 0}, 0.018f, 12, 8);
        addTo(bWhite, t, place * T(0.04f, 0.030f, 0.065f) * scale({1.0f, 1.15f, 0.95f}));
    }
    // --- White router on the lid with two black antennas, blue and black cables ---
    {
        mat4 place = T(-0.500f, 0.122f, -0.200f) * Y(9.0f);
        t.roundedBox({-0.088f, 0.0f, -0.050f}, {0.088f, 0.030f, 0.050f}, 0.012f, 2);
        addTo(bWhite, t, place);
        for (int i = 0; i < 5; ++i) {   // LED dots on the front edge
            t.box({-0.0025f, 0.012f, 0.0495f}, {0.0025f, 0.017f, 0.0515f});
            addTo(bGreen, t, place * T(-0.035f + i * 0.0175f, 0, 0));
        }
        for (int i = 0; i < 12; ++i) {  // vent slits on top
            t.box({-0.0015f, 0.0295f, -0.026f}, {0.0015f, 0.0308f, 0.026f});
            addTo(bBlack, t, place * T(-0.045f + i * 0.0082f, 0, 0));
        }
        // grey label sticker on top-front, rubber feet, a row of ports on the back
        t.box({-0.030f, 0.0302f, 0.006f}, {0.030f, 0.0308f, 0.030f});
        addTo(bPaper, t, place);
        for (int i = 0; i < 5; ++i) {
            t.box({-0.0055f, 0.006f, -0.0505f}, {0.0055f, 0.016f, -0.0485f});
            addTo(bBlack, t, place * T(-0.054f + i * 0.027f, 0.0f, 0.0f));
        }
        // antennas: left one up and back, right one folded flat
        for (int k = 0; k < 2; ++k) {
            float sx = k ? 1.0f : -1.0f;
            t.cylinder({0, 0, 0}, 0.0055f, 0.008f, 10);
            addTo(bBlack, t, place * T(sx * 0.080f, 0.022f, -0.056f) * rotX(90.0f));
            if (k == 0) {
                t.roundedBox({-0.0045f, 0.0f, -0.0025f}, {0.0045f, 0.150f, 0.0025f}, 0.0018f, 1);
                addTo(bBlack, t, place * T(sx * 0.080f, 0.022f, -0.058f) * rotX(-18.0f) * rotZ(52.0f));
            } else {
                t.roundedBox({-0.0045f, 0.0f, -0.0025f}, {0.0045f, 0.150f, 0.0025f}, 0.0018f, 1);
                addTo(bBlack, t, place * T(sx * 0.080f, 0.0235f, -0.058f) * rotX(-8.0f) * rotZ(-84.0f));
            }
        }
        // blue network cable: leaves the router back, drops behind the organizer onto the sill, runs off to the left
        bCableBlue.tube(smooth({{-0.570f, 0.140f, -0.246f}, {-0.610f, 0.150f, -0.290f}, {-0.650f, 0.090f, -0.312f}, {-0.690f, 0.020f, -0.300f},
                                {-0.730f, 0.003f, -0.230f}, {-0.745f, 0.003f, -0.140f}, {-0.700f, 0.003f, -0.060f}, {-0.640f, 0.003f, -0.030f}}, 5),
                        0.0024f, 6, true);
        // black cable up the back from the router
        t.tube(smooth({{0.07f, 0.02f, -0.05f}, {0.10f, 0.05f, -0.065f}, {0.15f, 0.01f, -0.075f}, {0.22f, 0.003f, -0.06f}}, 5), 0.0022f, 6, true);
        addTo(bBlack, t, place);
        // little black toy helicopter parked on the lid next to the router
        t.sphere({0, 0, 0}, 0.014f, 12, 8);
        addTo(bBlack, t, place * T(0.12f, 0.036f, -0.045f) * scale({1.5f, 0.9f, 0.9f}));
        t.tube({{0.12f, 0.038f, -0.045f}, {0.15f, 0.040f, -0.040f}, {0.185f, 0.046f, -0.036f}}, 0.0028f, 6, true);
        addTo(bBlack, t, place);
        t.cylinder({0, 0, 0}, 0.045f, 0.0012f, 18);
        addTo(bBlack, t, place * T(0.125f, 0.056f, -0.045f));
        t.cylinder({0, 0, 0}, 0.0018f, 0.014f, 8);
        addTo(bBlack, t, place * T(0.125f, 0.044f, -0.045f));
    }
    // --- Packing tape roll standing on its edge, facing the room ---
    {
        mat4 place = T(-0.545f, 0.0475f, 0.040f) * Y(18.0f) * rotX(90.0f) * rotZ(10.0f);
        t.lathe({0, 0, 0}, {{0.0385f, 0.0f}, {0.0475f, 0.0f}, {0.0475f, 0.0485f}, {0.0385f, 0.0485f}}, 36, false, false);
        addTo(bTape, t, place * T(0, -0.02425f, 0));
        t.lathe({0, 0, 0}, {{0.0382f, 0.0f}, {0.0382f, 0.0485f}}, 36, false, false);
        addTo(bCard, t, place * T(0, -0.02425f, 0));
        // loose tape end peeling off the roll and curling onto the sill
        ribbon(bTape, {{-0.545f + 0.038f, 0.060f, 0.040f}, {-0.545f + 0.064f, 0.040f, 0.050f}, {-0.545f + 0.080f, 0.014f, 0.062f}, {-0.545f + 0.100f, 0.0025f, 0.060f}, {-0.545f + 0.128f, 0.0025f, 0.070f}}, 0.048f);
    }
    // --- Black cable coil lying on cardboard, with a plug at one end ---
    {
        std::vector<vec3> p;
        const int n = 40;
        for (int i = 0; i <= n; ++i) {
            float a = 2.0f * kPi * 1.5f * i / n;
            float r = 0.092f - 0.012f * i / n;
            p.push_back({std::cos(a) * r * 1.15f, 0.0028f + 0.0035f * (i / 14), std::sin(a) * r * 0.80f});
        }
        p.push_back({-0.07f, 0.0028f, 0.10f});
        p.push_back({-0.12f, 0.0028f, 0.12f});
        t.tube(smooth(p, 3), 0.0026f, 6, true);
        addTo(bBlack, t, T(-0.330f, 0.0025f, -0.045f) * Y(10.0f));
        // plug
        t.roundedBox({-0.007f, 0.0f, -0.010f}, {0.007f, 0.0065f, 0.010f}, 0.0012f, 1);
        addTo(bWhite, t, T(-0.330f, 0.0025f, -0.045f) * Y(10.0f) * T(-0.12f, 0.0f, 0.125f) * Y(-35.0f));
    }

    // ======================= Cardboard, notebook, bits =======================
    {
        t.box({-0.140f, 0.0f, -0.095f}, {0.140f, 0.0028f, 0.095f});
        addTo(bCard, t, T(-0.300f, 0.0f, -0.075f) * Y(14.0f));
        t.box({-0.090f, 0.0f, -0.060f}, {0.090f, 0.0025f, 0.060f});
        addTo(bCard, t, T(-0.235f, 0.0028f, -0.030f) * Y(-24.0f));
        t.box({-0.065f, 0.0f, -0.0013f}, {0.065f, 0.060f, 0.0013f});
        addTo(bCard, t, T(-0.060f, 0.0f, -0.285f) * Y(8.0f) * rotX(-8.0f));           // leaning against the back
        t.box({-0.04f, 0.0f, -0.0013f}, {0.04f, 0.050f, 0.0013f});
        addTo(bCard, t, T(0.215f, 0.0f, -0.285f) * Y(-12.0f) * rotX(-10.0f));          // another bit at the back
        // black notebook leaning on the cardboard
        t.roundedBox({-0.070f, 0.0f, -0.095f}, {0.070f, 0.011f, 0.095f}, 0.004f, 2);
        addTo(bNote, t, T(-0.185f, 0.0185f, -0.110f) * Y(-32.0f) * rotX(-6.0f));
        // dark wooden board
        t.roundedBox({-0.085f, 0.0f, -0.040f}, {0.085f, 0.012f, 0.040f}, 0.002f, 1);
        addTo(bWood, t, T(-0.125f, 0.030f, -0.232f) * Y(18.0f) * rotX(-28.0f));
        // white square wall plate with a centre hole and screw holes (dark discs)
        t.roundedBox({-0.060f, -0.060f, -0.003f}, {0.060f, 0.060f, 0.003f}, 0.002f, 1);
        addTo(bWhite, t, T(-0.195f, 0.063f, -0.290f) * Y(-6.0f) * rotX(-8.0f));
        t.cylinder({0, 0, 0}, 0.012f, 0.0006f, 18);
        addTo(bBlack, t, T(-0.195f, 0.063f, -0.2868f) * Y(-6.0f) * rotX(-8.0f) * rotX(90.0f));
        // joystick-like black knob (lathe base, shaft, ball)
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.036f, 0.0f}, {0.036f, 0.018f}, {0.030f, 0.030f}, {0.012f, 0.040f}, {0.0075f, 0.045f}, {0.0075f, 0.085f}}, 24, true, false);
        addTo(bBlack, t, T(-0.300f, 0.0f, -0.265f));
        t.sphere({0, 0, 0}, 0.0135f, 16, 10);
        addTo(bBlack, t, T(-0.300f, 0.097f, -0.265f));
    }
    // --- Small tools near the front: white charger, red screwdriver, hooks ---
    {
        t.roundedBox({-0.0215f, 0.0f, -0.026f}, {0.0215f, 0.0285f, 0.026f}, 0.003f, 1);
        addTo(bWhite, t, T(-0.165f, 0.0f, 0.012f) * Y(-12.0f));
        t.box({-0.0095f, 0.0f, -0.0013f}, {-0.0035f, 0.012f, 0.0013f});
        addTo(bSteel, t, T(-0.165f, 0.011f, 0.012f) * Y(-12.0f) * T(0.0f, 0.0f, 0.026f) * rotX(90.0f));
        t.box({0.0035f, 0.0f, -0.0013f}, {0.0095f, 0.012f, 0.0013f});
        addTo(bSteel, t, T(-0.165f, 0.011f, 0.012f) * Y(-12.0f) * T(0.0f, 0.0f, 0.026f) * rotX(90.0f));
        // red screwdriver
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.012f, 0.0f}, {0.0145f, 0.012f}, {0.0150f, 0.055f}, {0.0115f, 0.075f}, {0.0075f, 0.082f}}, 14, true, true);
        addTo(bRed, t, T(-0.235f, 0.0145f, 0.030f) * Y(70.0f) * rotZ(-90.0f));
        t.cylinder({0, 0, 0}, 0.0028f, 0.085f, 8);
        addTo(bSteel, t, T(-0.235f, 0.0145f, 0.030f) * Y(70.0f) * rotZ(-90.0f) * T(0, 0.082f, 0));
        // wire hook
        t.tube(smooth({{0, 0, 0}, {0.012f, 0.0f, 0.012f}, {0.030f, 0.0f, 0.0f}, {0.034f, 0.014f, -0.012f}}, 3), 0.0012f, 5, true);
        addTo(bSteel, t, T(-0.100f, 0.0016f, 0.055f) * Y(40.0f));
    }

    // ======================= Middle: small organizer, cloth, cream cylinder, glue guns =====
    {
        // small clear organizer with blue-white lid
        t.roundedBox({-0.044f, 0.0f, -0.026f}, {0.044f, 0.048f, 0.026f}, 0.0012f, 1);
        addTo(bGlass, t, T(0.015f, 0.0f, -0.150f) * Y(8.0f));
        t.roundedBox({-0.046f, 0.048f, -0.028f}, {0.046f, 0.054f, 0.028f}, 0.0015f, 1);
        addTo(bBlue, t, T(0.015f, 0.0f, -0.150f) * Y(8.0f));
        t.roundedBox({-0.020f, 0.0f, -0.010f}, {0.020f, 0.018f, 0.010f}, 0.002f, 1);
        addTo(bRed, t, T(0.015f, 0.003f, -0.150f) * Y(8.0f));
        // red-brown rag lump
        crumple(bRag, {0.0f, 0.016f, 0.0f}, {0.036f, 0.020f, 0.030f}, 8201, 0.45f, 16, 10);
        // cream cylinder (glue-stick tube / rolling handle) with a dark band
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.017f, 0.0f}, {0.0205f, 0.004f}, {0.0205f, 0.100f}, {0.0170f, 0.108f}, {0.0f, 0.108f}}, 20, true, true);
        addTo(bCream, t, T(0.055f, 0.0205f, -0.055f) * Y(-12.0f) * rotZ(-90.0f) * T(0, -0.054f, 0));
        t.lathe({0, 0, 0}, {{0.0206f, 0.0f}, {0.0206f, 0.008f}}, 20, false, false);
        addTo(bBlack, t, T(0.055f, 0.0205f, -0.055f) * Y(-12.0f) * rotZ(-90.0f) * T(0, -0.030f, 0));
        // yellow ring (tape core) next to it
        t.lathe({0, 0, 0}, {{0.016f, 0.0f}, {0.026f, 0.0f}, {0.026f, 0.020f}, {0.016f, 0.020f}, {0.016f, 0.0f}}, 20, false, false);
        addTo(bYellow, t, T(0.108f, 0.028f, -0.092f) * rotX(55.0f) * Y(20.0f));
        // old cloth / wet wipe: a flat sheet with wrinkles and a folded corner, striped edges
        const float cw = 0.215f, cd = 0.130f;
        bCloth.sheet(24, 14, [&](float s, float tt) {
            float x = (s - 0.5f) * cw, z = (tt - 0.5f) * cd;
            float h = 0.0030f + 0.0070f * (noise2(x * 14.0f + 3.0f, z * 14.0f + 3.0f, 8301) - 0.4f) + 0.0035f * std::max(0.0f, std::sin(x * 38.0f + z * 11.0f + 2.0f * noise2(x * 8.0f, z * 8.0f, 8302)));
            float edge = std::max(std::abs(s - 0.5f), std::abs(tt - 0.5f));
            return vec3(x * std::cos(0.16f) - z * std::sin(0.16f), std::max(0.0015f, h) + 0.0f * edge, x * std::sin(0.16f) + z * std::cos(0.16f));
        });
        MeshBuilder tmpc; tmpc.append(bCloth); bCloth.vertices.clear(); bCloth.indices.clear();
        addTo(bCloth, tmpc, T(0.040f, 0.0f, 0.085f));
    }
    // move the rag and place glue guns
    {
        MeshBuilder tmp; tmp.append(bRag); bRag.vertices.clear(); bRag.indices.clear();
        addTo(bRag, tmp, T(-0.020f, 0.0f, -0.040f) * Y(30.0f));
        // black glue gun (with yellow label strip) and pink one
        MeshBuilder gb, ga, gt, gw, gs;
        glueGun(gb, ga, gt, gw, gs, 1.0f);
        addTo(bCream, gs, T(0.205f, 0.0185f, -0.095f) * Y(-18.0f) * rotX(90.0f));
        addTo(bBlack, gb, T(0.205f, 0.0185f, -0.095f) * Y(-18.0f) * rotX(90.0f));
        addTo(bYellow, ga, T(0.205f, 0.0185f, -0.095f) * Y(-18.0f) * rotX(90.0f));
        addTo(bBrass, gt, T(0.205f, 0.0185f, -0.095f) * Y(-18.0f) * rotX(90.0f));
        addTo(bSteel, gw, T(0.205f, 0.0185f, -0.095f) * Y(-18.0f) * rotX(90.0f));
        // yellow label strip on the black gun
        t.box({-0.030f, 0.0f, -0.0125f}, {0.020f, 0.0006f, 0.0125f});
        addTo(bYellow, t, T(0.205f, 0.0372f, -0.095f) * Y(-18.0f));
        // power cord of the black gun: loops up and over to the right
        t.tube(smooth({{-0.060f, 0.012f, 0.0f}, {-0.090f, 0.050f, 0.010f}, {-0.040f, 0.085f, -0.030f}, {0.040f, 0.060f, -0.060f},
                       {0.100f, 0.010f, -0.050f}, {0.130f, 0.003f, -0.010f}}, 5), 0.0022f, 6, true);
        addTo(bBlack, t, T(0.205f, 0.0f, -0.095f) * Y(-18.0f));
        // pink glue gun, smaller
        MeshBuilder pb, pa, pt, pw, ps;
        glueGun(pb, pa, pt, pw, ps, 0.82f);
        addTo(bCream, ps, T(0.118f, 0.0155f, -0.075f) * Y(24.0f) * rotX(90.0f));
        addTo(bPink, pb, T(0.118f, 0.0155f, -0.075f) * Y(24.0f) * rotX(90.0f));
        addTo(bBlack, pa, T(0.118f, 0.0155f, -0.075f) * Y(24.0f) * rotX(90.0f));
        addTo(bBrass, pt, T(0.118f, 0.0155f, -0.075f) * Y(24.0f) * rotX(90.0f));
        addTo(bSteel, pw, T(0.118f, 0.0155f, -0.075f) * Y(24.0f) * rotX(90.0f));
    }
    // --- More small stuff in the pile: orange rag, pliers, coins, black tins, a barcode label ---
    {
        crumple(bRagO, {0.096f, 0.011f, -0.150f}, {0.032f, 0.016f, 0.026f}, 8601, 0.5f, 16, 10);
        // pliers lying open: steel head, two red handles
        {
            // combination pliers, slightly open: forged steel jaws tapering to the nose, a riveted
            // pivot, bent steel handles in dipped red grips with flared ends
            const mat4 pp = T(0.300f, 0.0f, -0.160f) * Y(35.0f);
            for (int k = 0; k < 2; ++k) {
                float sg = k ? 1.0f : -1.0f;
                // jaw half: tapered profile in XZ, 9 mm thick
                std::vector<vec2> jaw = {{-0.004f, 0.0f}, {0.010f, sg * 0.0085f}, {0.030f, sg * 0.0060f}, {0.046f, sg * 0.0022f}, {0.046f, sg * 0.0002f}, {-0.004f, sg * 0.0002f}};
                if (sg < 0) std::reverse(jaw.begin(), jaw.end());
                t.extrude(jaw, k ? 0.0045f : 0.0f, k ? 0.0090f : 0.0045f);
                addTo(bSteel, t, pp * Y(sg * 4.0f));
                // handle: steel core bending away from the pivot, covered by a red grip
                std::vector<vec3> h;
                for (int i = 0; i <= 6; ++i) {
                    float u = i / 6.0f;
                    float x = -0.004f - 0.120f * u;
                    float z = sg * (0.0050f + 0.016f * u - 0.006f * u * u);
                    h.push_back({x, 0.0045f, z});
                }
                t.tube(std::vector<vec3>(h.begin(), h.begin() + 3), 0.0036f, 8, true);
                addTo(bSteel, t, pp * Y(-sg * 4.0f));
                std::vector<vec3> g(h.begin() + 1, h.end());
                t.tube(smooth(g, 3), 0.0050f, 10, true);
                t.sphere(h.back(), 0.0058f, 10, 6);
                addTo(bRed, t, pp * Y(-sg * 4.0f));
            }
            t.cylinder({0, 0, 0}, 0.0042f, 0.0098f, 14);   // pivot rivet
            addTo(bSteel, t, pp * T(0.002f, -0.0004f, 0.0f));
        }
        {
            // second screwdriver: yellow/black fluted handle, flat tip
            const mat4 sp = T(0.385f, 0.0125f, -0.115f) * Y(-20.0f) * rotZ(-90.0f);
            t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.009f, 0.0f}, {0.0122f, 0.006f}, {0.0125f, 0.050f}, {0.0100f, 0.070f}, {0.0060f, 0.080f}}, 12, true, true);
            addTo(bYellow, t, sp);
            for (int i = 0; i < 6; ++i) {   // dark rubber flutes
                t.roundedBox({-0.0022f, 0.012f, 0.0105f}, {0.0022f, 0.058f, 0.0132f}, 0.0012f, 1);
                addTo(bRub, t, sp * Y(i * 60.0f));
            }
            t.cylinder({0, 0.078f, 0}, 0.0025f, 0.090f, 8);
            addTo(bSteel, t, sp);
            t.roundedBox({-0.0034f, 0.166f, -0.0007f}, {0.0034f, 0.176f, 0.0007f}, 0.0004f, 1);
            addTo(bSteel, t, sp);
        }
        for (int i = 0; i < 3; ++i) {
            t.cylinder({0, 0, 0}, 0.0115f, 0.0019f, 16);
            addTo(bSteel, t, T(0.330f + 0.022f * i, 0.0f, -0.048f + 0.012f * (i % 2)));
        }
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.021f, 0.0f}, {0.021f, 0.022f}, {0.0f, 0.022f}}, 16, true, true);
        addTo(bBlack, t, T(0.268f, 0.0f, -0.205f));
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.015f, 0.0f}, {0.015f, 0.016f}, {0.0f, 0.016f}}, 16, true, true);
        addTo(bBlack, t, T(0.300f, 0.0f, -0.215f));
        // barcode label leaning on the guns
        t.box({-0.036f, 0.0f, -0.0006f}, {0.036f, 0.050f, 0.0006f});
        addTo(bPaper, t, T(0.250f, 0.0f, -0.140f) * Y(10.0f) * rotX(-62.0f));
        for (int i = 0; i < 9; ++i) {
            t.box({-0.0006f - 0.0f, 0.004f, 0.0f}, {0.0006f + 0.0006f * (i % 3), 0.022f, 0.0014f});
            addTo(bBlack, t, T(0.250f, 0.0f, -0.140f) * Y(10.0f) * rotX(-62.0f) * T(-0.027f + i * 0.0068f, 0.0f, 0.0f));
        }
    }
    // --- Odds and ends: pencils, a paper ball, loose screws, a zip tie, a coin-sized sticker ---
    {
        // three pencils lying at different angles (not a tidy row); one has rolled to the front
        const float px[3] = {0.300f, 0.372f, 0.250f}, pz[3] = {0.150f, 0.172f, 0.182f}, pa[3] = {8.0f, -26.0f, 80.0f};
        for (int i = 0; i < 3; ++i) {
            const float len = 0.17f - 0.02f * i;
            t.cylinder({0, 0, 0}, 0.0037f, len, 6);
            addTo(bYellow, t, T(px[i], 0.0045f, pz[i]) * Y(pa[i]) * rotZ(90.0f));
            t.lathe({0, 0, 0}, {{0.0037f, 0.0f}, {0.0f, 0.012f}}, 6, false, false);
            addTo(bBlack, t, T(px[i], 0.0045f, pz[i]) * Y(pa[i]) * rotZ(90.0f) * T(0, len, 0));
        }
        crumple(bPaper, {0.385f, 0.017f, 0.075f}, {0.022f, 0.020f, 0.021f}, 8701, 0.9f, 14, 10);
        for (int i = 0; i < 9; ++i) {
            float rx = m.rng.uniform(), rz = m.rng.uniform(), rr = m.rng.uniform();
            t.cylinder({0, -0.005f, 0}, 0.0017f, 0.010f, 6);
            addTo(bSteel, t, T(0.20f + 0.30f * rx, 0.0017f, -0.02f + 0.16f * rz) * Y(rr * 180.0f) * rotZ(90.0f));
        }
        // zip tie: thin loop lying on the sill
        t.tube(smooth({{0.0f, 0.001f, 0.0f}, {0.012f, 0.001f, 0.010f}, {0.030f, 0.001f, 0.004f}, {0.026f, 0.001f, -0.012f}, {0.008f, 0.001f, -0.010f}, {0.0f, 0.001f, 0.0f}}, 3), 0.0010f, 4, true);
        addTo(bPaper, t, T(0.255f, 0.0f, 0.095f) * Y(15.0f));
    }
    // --- Crumpled blue latex gloves: two with fingers, two bunched balls ---
    latexGlove(bGlove, {0.175f, 0.0f, -0.020f}, 1.15f, 25.0f, 8401);
    crumple(bGlove, {0.220f, 0.016f, -0.060f}, {0.036f, 0.020f, 0.028f}, 8402, 0.55f, 16, 10);
    latexGlove(bGlove, {0.440f, 0.0f, -0.050f}, 1.2f, -30.0f, 8403);
    crumple(bGlove, {0.490f, 0.014f, -0.015f}, {0.030f, 0.016f, 0.026f}, 8404, 0.5f, 16, 10);
    // white glove cuffs peeking out
    crumple(bCloth, {0.150f, 0.010f, 0.010f}, {0.026f, 0.010f, 0.022f}, 8405, 0.5f, 16, 10);

    // ======================= Waist bag =============================================
    {
        const float L = 0.315f, Hh = 0.064f, Dz = 0.124f;
        auto bagPt = [&](float s, float tt) {
            float x = (s - 0.5f) * L;
            float e = std::pow(std::max(0.0f, 1.0f - std::pow(std::abs(2.0f * s - 1.0f), 5.0f)), 0.5f);   // closes at the ends
            float puff = 1.0f + 0.30f * std::pow(1.0f - s, 3.0f) - 0.10f * s;                                // left end is stuffed fuller
            float a = 2.0f * kPi * tt;
            float ca = std::cos(a), sa = std::sin(a);
            float pw = 2.0f / 2.7f;   // pillow-like cross-section
            float yy = std::copysign(std::pow(std::abs(sa), pw), sa) * Hh * 0.5f * e * puff;
            float zz = std::copysign(std::pow(std::abs(ca), pw), ca) * Dz * 0.5f * e;
            float wr = 0.0075f * (noise2(x * 24.0f + 2.0f, a * 2.5f + 4.0f, 8501) - 0.5f) * e
                     + 0.012f * (noise2(x * 8.0f + 7.0f, a * 1.2f + 1.0f, 8503) - 0.5f) * e * (sa > 0 ? 1.0f : 0.0f);   // soft fleece slump
            float y = Hh * 0.5f + yy + wr;
            // bottom is flat on the sill, slight sag towards the middle
            y = std::max(0.002f, y);
            float bend = 0.55f * x * x;
            return vec3(x, y, zz + bend);
        };
        bBag.sheet(32, 20, [&](float s, float tt) { return bagPt(s, tt); });
        MeshBuilder tmp; tmp.append(bBag); bBag.vertices.clear(); bBag.indices.clear();
        mat4 place = T(0.285f, 0.0f, 0.035f) * Y(-8.0f);
        addTo(bBag, tmp, place);
        // zipper along the top and a pull tab
        std::vector<vec3> zp;
        for (int i = 0; i <= 16; ++i) {
            float s = 0.06f + 0.88f * i / 16;
            vec3 q = bagPt(s, 0.25f);
            zp.push_back(q + vec3(0.0f, 0.0015f, 0.0f));
        }
        t.tube(zp, 0.0028f, 6, true);
        addTo(bBlack, t, place);
        t.roundedBox({-0.007f, 0.0f, -0.003f}, {0.007f, 0.022f, 0.003f}, 0.0015f, 1);
        addTo(bBlack, t, place * T(0.07f, Hh - 0.002f, 0.0f) * rotZ(70.0f));
        // front pocket flap seam (dark tube)
        std::vector<vec3> sp;
        for (int i = 0; i <= 14; ++i) { float s = 0.08f + 0.84f * i / 14; vec3 q = bagPt(s, 0.08f); sp.push_back(q + vec3(0.0f, 0.0f, 0.001f)); }
        t.tube(sp, 0.0018f, 5, true);
        addTo(bBlack, t, place);
        // webbing straps: left loop slack on the sill, right buckle and tail
        ribbon(bWeb, {{-0.150f, 0.046f, 0.010f}, {-0.185f, 0.022f, 0.030f}, {-0.215f, 0.004f, 0.062f}, {-0.170f, 0.004f, 0.095f},
                      {-0.100f, 0.004f, 0.080f}, {-0.060f, 0.004f, 0.100f}}, 0.024f);
        MeshBuilder tw; tw.append(bWeb); bWeb.vertices.clear(); bWeb.indices.clear();
        addTo(bWeb, tw, place);
        ribbon(bWeb, {{0.140f, 0.050f, 0.020f}, {0.170f, 0.022f, 0.045f}, {0.195f, 0.004f, 0.070f}, {0.230f, 0.004f, 0.048f}}, 0.024f);
        // buckle: two black plastic blocks with a slot
        t.roundedBox({-0.016f, 0.0f, -0.012f}, {0.016f, 0.010f, 0.012f}, 0.002f, 1);
        addTo(bBlack, t, place * T(0.168f, 0.026f, 0.046f) * Y(20.0f) * rotX(-30.0f));
        // metal slider
        t.roundedBox({-0.014f, 0.0f, -0.004f}, {0.014f, 0.0035f, 0.004f}, 0.0012f, 1);
        addTo(bSteel, t, place * T(-0.160f, 0.040f, 0.012f) * Y(80.0f));
    }

    // ======================= Right cluster ===========================================
    {
        // blue pencil case with zip
        const float cx = 0.620f, cz = 0.055f;
        mat4 place = T(cx, 0.0f, cz) * Y(-14.0f);
        t.roundedBox({-0.105f, 0.0f, -0.036f}, {0.105f, 0.060f, 0.036f}, 0.024f, 3);
        addTo(bCase, t, place);
        t.tube(smooth({{-0.098f, 0.052f, 0.0f}, {-0.05f, 0.0598f, 0.0f}, {0.05f, 0.0598f, 0.0f}, {0.098f, 0.052f, 0.0f}}, 4), 0.0022f, 6, true);
        addTo(bBlack, t, place);
        t.roundedBox({-0.006f, 0.0f, -0.0025f}, {0.006f, 0.020f, 0.0025f}, 0.001f, 1);
        addTo(bBlack, t, place * T(0.085f, 0.060f, 0.0f) * rotZ(-80.0f));
        // dark piping along the seam where the top and bottom panels meet, and a sewn-in label
        {
            std::vector<vec3> sm;
            for (int i = 0; i <= 12; ++i) { float x = -0.098f + 0.196f * i / 12; sm.push_back({x, 0.030f, 0.0365f}); }
            t.tube(sm, 0.0014f, 5, true);
            addTo(bBlack, t, place);
            t.box({-0.014f, 0.020f, 0.0365f}, {0.014f, 0.034f, 0.0378f});
            addTo(bPaper, t, place * T(-0.060f, 0.0f, 0.0f));
        }
        // yellow-green zip pull tag at the right end
        t.roundedBox({-0.012f, 0.0f, -0.003f}, {0.012f, 0.010f, 0.003f}, 0.001f, 1);
        addTo(bLime, t, place * T(0.098f, 0.012f, 0.040f) * Y(10.0f));
        // a blue plastic ruler stub / pen lying in front of it
        t.roundedBox({-0.040f, 0.0f, -0.010f}, {0.040f, 0.0035f, 0.010f}, 0.001f, 1);
        addTo(bBlue, t, T(0.585f, 0.0f, 0.118f) * Y(-35.0f));
    }
    {
        // binoculars: two black tubes with rings, standing
        for (int k = 0; k < 2; ++k) {
            float x = 0.545f + k * 0.052f;
            t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.020f, 0.0f}, {0.0225f, 0.004f}, {0.0225f, 0.060f}, {0.0195f, 0.066f}, {0.021f, 0.075f}, {0.021f, 0.098f}, {0.0f, 0.098f}}, 20, true, true);
            addTo(bBlack, t, T(x, 0.0f, -0.235f));
            t.lathe({0, 0, 0}, {{0.0225f, 0.030f}, {0.0235f, 0.030f}, {0.0235f, 0.046f}, {0.0225f, 0.046f}}, 20, false, false);
            addTo(bRub, t, T(x, 0.0f, -0.235f));
        }
        t.roundedBox({-0.020f, 0.0f, -0.008f}, {0.020f, 0.010f, 0.008f}, 0.003f, 1);
        addTo(bBlack, t, T(0.571f, 0.052f, -0.235f));
        // steel cup with white paper roll
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.036f, 0.0f}, {0.040f, 0.004f}, {0.040f, 0.086f}, {0.037f, 0.086f}, {0.037f, 0.078f}, {0.0f, 0.078f}}, 28, true, false);
        addTo(bSteel, t, T(0.645f, 0.0f, -0.165f));
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.016f, 0.0f}, {0.016f, 0.100f}, {0.0f, 0.100f}}, 16, false, true);
        addTo(bPaper, t, T(0.645f, 0.0f, -0.165f));
        // white bottle with cap
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.017f, 0.0f}, {0.0215f, 0.004f}, {0.0215f, 0.060f}, {0.016f, 0.078f}, {0.0095f, 0.088f}, {0.0095f, 0.092f}, {0.0f, 0.092f}}, 22, true, false);
        addTo(bWhite, t, T(0.735f, 0.0f, -0.225f));
        t.lathe({0, 0, 0}, {{0.0105f, 0.090f}, {0.0120f, 0.093f}, {0.0120f, 0.106f}, {0.0f, 0.108f}}, 18, false, true);
        addTo(bBlue, t, T(0.735f, 0.0f, -0.225f));
        // small glass jar with a black lid
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.028f, 0.0f}, {0.0315f, 0.004f}, {0.0315f, 0.050f}, {0.029f, 0.054f}, {0.029f, 0.058f}}, 24, true, false);
        addTo(bGlass, t, T(0.520f, 0.0f, -0.275f));
        t.lathe({0, 0, 0}, {{0.0f, 0.056f}, {0.0305f, 0.056f}, {0.0305f, 0.068f}, {0.0f, 0.068f}}, 24, false, false);
        addTo(bBlack, t, T(0.520f, 0.0f, -0.275f));
        // small round tin lying on its side (dark)
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.026f, 0.0f}, {0.026f, 0.022f}, {0.0f, 0.022f}}, 20, true, true);
        addTo(bBlack, t, T(0.700f, 0.026f, -0.100f) * Y(30.0f) * rotX(90.0f));
        // a short black cable loop beside the pencil case
        t.tube(smooth({{0.50f, 0.003f, 0.12f}, {0.54f, 0.003f, 0.14f}, {0.58f, 0.003f, 0.12f}, {0.56f, 0.003f, 0.09f}, {0.50f, 0.003f, 0.09f}}, 4), 0.0022f, 6, true);
        addTo(bBlack, t, mat4::identity());
    }

    // ======================= Emit =====================================================
    auto flush = [&](MeshBuilder& b, uint32_t mat, bool twoSided = false, DrawKind kind = DrawKind::Opaque) {
        if (b.indices.empty()) return;
        m.b = b;
        b.vertices.clear(); b.indices.clear();
        m.emit(mat, twoSided, kind == DrawKind::Opaque, kind);
    };
    flush(bGlass, glass, false, DrawKind::Glass);
    flush(bCard, card);
    flush(bBag, bagM, true);
    flush(bCase, caseM);
    flush(bCloth, clothM, true);
    flush(bRag, sillClothRed, true);
    flush(bRagO, ragOrange, true);
    flush(bWeb, webM, true);
    flush(bBlack, blackP);
    flush(bRub, blackRub);
    flush(bNote, notebook);
    flush(bWhite, whiteP);
    flush(bLime, limeP);
    flush(bPink, pinkP);
    flush(bCream, creamP);
    flush(bYellow, yellowP);
    flush(bRed, redP);
    flush(bBlue, blueP);
    flush(bGreen, greenP);
    flush(bSteel, steel);
    flush(bBrass, brass);
    flush(bWood, wood);
    flush(bTape, tapeM, true);
    flush(bPaper, paper);
    flush(bCableBlue, cableBlue);
    flush(bGlove, glove, true);
}
