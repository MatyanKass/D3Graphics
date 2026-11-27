// Small glass aquarium on the window sill (owner's room): 0.40 x 0.30 x 0.32 m, black plastic
// base tray and top rim, 4 mm glass, water about 3 cm below the rim, dark mixed gravel
// sloping up to the back, a thicket of ribbon-leaf plants (vallisneria type), two broad
// anubias plants, river stones, an internal box filter, an air line over the rim and a
// film of algae on the back glass. y = 0 is the sill, front faces +Z.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kW = 0.40f, kH = 0.302f, kD = 0.32f;
constexpr float kBase = 0.010f;        // black base tray
constexpr float kGlassT = 0.004f;
constexpr float kWaterTop = 0.268f;
constexpr float kTopRim = 0.294f;      // glass top / rim bottom

uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
float hashf(uint32_t x) { return float(hash32(x) & 0xFFFFFF) / float(0x1000000); }

// Worley cells: nearest feature point distance and the id of that cell. Tileable with `n` cells.
struct Cell { float d; uint32_t id; };
Cell worley(float u, float v, int n, uint32_t seed) {
    float x = u * n, y = v * n;
    int cx = int(std::floor(x)), cy = int(std::floor(y));
    Cell best{9.0f, 0};
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            int gx = cx + i, gy = cy + j;
            int wx = ((gx % n) + n) % n, wy = ((gy % n) + n) % n;
            uint32_t id = hash32(uint32_t(wx) * 73856093u ^ uint32_t(wy) * 19349663u ^ seed);
            float fx = gx + 0.15f + 0.7f * hashf(id), fy = gy + 0.15f + 0.7f * hashf(id ^ 0x9e3779b9u);
            float d = std::sqrt((x - fx) * (x - fx) + (y - fy) * (y - fy));
            if (d < best.d) best = {d, id};
        }
    return best;
}

constexpr int kGravelCells = 70;
// Mixed aquarium gravel: dark grey, brown, ochre, a few white and rust pebbles.
vec4 gravelAlbedo(float u, float v) {
    Cell c = worley(u, v, kGravelCells, 4101);
    float r = hashf(c.id ^ 0x1234u);
    vec3 col;
    if (r < 0.40f) col = srgb(40, 38, 36);
    else if (r < 0.65f) col = srgb(70, 54, 40);
    else if (r < 0.82f) col = srgb(98, 80, 56);
    else if (r < 0.92f) col = srgb(120, 116, 106);
    else col = srgb(112, 62, 40);
    float lum = 0.8f + 0.4f * hashf(c.id ^ 0x77u);
    float edge = clampf(c.d / 0.62f, 0.0f, 1.0f);
    float ao = 0.45f + 0.55f * (1.0f - edge * edge);   // dark crevices between pebbles
    float film = fbm2(u * 6.0f, v * 6.0f, 4102, 3, 6);  // algae / silt film on top
    vec3 green = srgb(40, 54, 30);
    float g = clampf((film - 0.45f) * 1.2f, 0.0f, 0.5f);
    vec3 cc = (col * lum * (1.0f - g) + green * g) * ao;
    return vec4(cc.x, cc.y, cc.z, 0.38f + 0.2f * edge);   // wet: fairly glossy
}
float gravelHeight(float u, float v) {
    Cell c = worley(u, v, kGravelCells, 4101);
    float e = clampf(c.d / 0.62f, 0.0f, 1.0f);
    return 1.0f - e * e;
}

// Algae film on the glass: dark green-brown, patchy, slightly glossy where the glass is clean.
vec4 hazeAlbedo(float u, float v) {
    float n = fbm2(u * 7.0f, v * 7.0f, 4204, 4, 7);
    float fine = fbm2(u * 60.0f, v * 60.0f, 4205, 3, 60);
    vec3 c = srgb(48, 62, 30) * (1.0f - n) + srgb(86, 80, 42) * n;
    c = c * (0.8f + 0.4f * fine);
    return vec4(c.x, c.y, c.z, 0.62f + 0.25f * fine);
}
float hazeHeight(float u, float v) { return fbm2(u * 60.0f, v * 60.0f, 4206, 3, 60); }

void addTo(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src.vertices.clear();
    src.indices.clear();
}

// Ribbon leaf: root on the gravel at (x, y0, z), grows up and bends over; width tapers to the tip.
void ribbonLeaf(MeshBuilder& out, float x, float y0, float z, float height, float width, float bendDir,
                float bend, float twist, float curlAmt) {
    out.sheet(2, 7, [=](float s, float t) {
        float h = height * t;
        float ang = bend * t * t;              // lean grows toward the tip
        float cx = x + std::sin(bendDir) * (height * 0.55f * ang) + std::sin(t * 7.0f + twist) * curlAmt * t;
        float cz = z + std::cos(bendDir) * (height * 0.55f * ang) + std::cos(t * 6.0f + twist * 1.7f) * curlAmt * t;
        float cy = y0 + h * (1.0f - 0.25f * ang);
        float tw = twist + t * 2.2f;
        float w = width * (1.0f - 0.85f * t * t * t) * (s - 0.5f);
        float wx = std::cos(tw) * w, wz = std::sin(tw) * w;
        return vec3(cx + wx, cy + 0.006f * std::abs(s - 0.5f) * width * 100.0f * 0.25f, cz + wz);
    });
}

// Broad oval leaf on a stem (anubias).
void broadLeaf(MeshBuilder& out, vec3 base, float stemLen, float yaw, float pitchDeg, float len, float wid) {
    float cy = std::cos(yaw), sy = std::sin(yaw);
    float p = pitchDeg * kDegToRad;
    vec3 top = base + vec3(sy * std::sin(p) * stemLen * 0.4f, stemLen, cy * std::sin(p) * stemLen * 0.4f);
    std::vector<vec3> stem = {base, base + (top - base) * 0.5f, top};
    out.tube(stem, 0.0012f, 5, false);
    out.sheet(6, 6, [=](float s, float t) {
        float a = t * len;                         // along
        float c = (s - 0.5f) * 2.0f;               // across -1..1
        float prof = std::sqrt(std::max(0.0f, 1.0f - (2.0f * t - 1.0f) * (2.0f * t - 1.0f) * 0.9f));
        float cw = c * wid * 0.5f * prof;
        float fx = sy, fz = cy;
        float sx = cy, sz = -sy;
        float lift = a * std::sin(p) * 0.35f - 0.5f * a * a * 1.5f + std::abs(c) * 0.004f;
        return vec3(top.x + fx * a * std::cos(p) + sx * cw, top.y + lift, top.z + fz * a * std::cos(p) + sz * cw);
    });
}
}  // namespace

D3_MODEL(aquarium, "Glass aquarium on the window sill: water, gravel, plants, filter", kW, kH, kD) {
    using namespace showcase;
    const float hw = kW / 2, hd = kD / 2;

    // ---- Materials --------------------------------------------------------------------
    Material blackM; blackM.name = "aquarium/black"; blackM.albedo = srgb(22, 22, 24); blackM.roughness = 0.42f;
    uint32_t black = m.material(blackM);
    Material rimM; rimM.name = "aquarium/rim"; rimM.albedo = srgb(26, 26, 27); rimM.roughness = 0.34f;
    uint32_t rim = m.material(rimM);

    Material glassM; glassM.name = "aquarium/glass"; glassM.albedo = vec3(1.0f); glassM.roughness = 0.0f;
    uint32_t glass = m.material(glassM);
    Material waterM; waterM.name = "aquarium/water"; waterM.albedo = srgb(160, 200, 170); waterM.roughness = 0.0f;
    uint32_t water = m.material(waterM);

    Material gravelM;
    gravelM.name = "aquarium/gravel"; gravelM.albedo = vec3(1.0f);
    gravelM.albedoTexture = m.texture("aquarium/gravel", gravelAlbedo, gravelHeight, 1.6f);
    gravelM.normalTexture = gravelM.albedoTexture;
    gravelM.uvScaleU = gravelM.uvScaleV = 1.0f / 0.30f;
    uint32_t gravel = m.material(gravelM);

    Material hazeM;
    hazeM.name = "aquarium/haze"; hazeM.albedo = vec3(1.0f);
    hazeM.albedoTexture = m.texture("aquarium/haze", hazeAlbedo, hazeHeight, 0.5f);
    hazeM.normalTexture = hazeM.albedoTexture;
    hazeM.uvScaleU = hazeM.uvScaleV = 1.0f / 0.40f;
    uint32_t haze = m.material(hazeM);

    Material leafA; leafA.name = "aquarium/leaf_a"; leafA.albedo = srgb(54, 96, 36); leafA.roughness = 0.45f;
    uint32_t leafGreen = m.material(leafA);
    Material leafB; leafB.name = "aquarium/leaf_b"; leafB.albedo = srgb(86, 118, 44); leafB.roughness = 0.45f;
    uint32_t leafLight = m.material(leafB);
    Material leafC; leafC.name = "aquarium/leaf_c"; leafC.albedo = srgb(38, 70, 32); leafC.roughness = 0.5f;
    uint32_t leafDark = m.material(leafC);
    Material stoneM; stoneM.name = "aquarium/stone"; stoneM.albedo = srgb(70, 72, 70); stoneM.roughness = 0.6f;
    uint32_t stone = m.material(stoneM);
    Material woodM; woodM.name = "aquarium/wood"; woodM.albedo = srgb(70, 50, 36); woodM.roughness = 0.7f;
    uint32_t wood = m.material(woodM);
    Material tubeM; tubeM.name = "aquarium/tube"; tubeM.albedo = srgb(176, 186, 190); tubeM.roughness = 0.22f;   // clear PVC line: opaque pale so glass Fresnel does not blow it out
    uint32_t tubeGlass = m.material(tubeM);
    Material leafD; leafD.name = "aquarium/leaf_d"; leafD.albedo = srgb(110, 96, 40); leafD.roughness = 0.55f;   // yellowing / dying leaves
    uint32_t leafBrown = m.material(leafD);
    Material scaleM; scaleM.name = "aquarium/scale"; scaleM.albedo = srgb(238, 236, 226); scaleM.roughness = 0.5f;   // limescale and dried drops on the glass
    uint32_t scaleMat = m.material(scaleM);
    Material snailM; snailM.name = "aquarium/snail"; snailM.albedo = srgb(96, 62, 36); snailM.roughness = 0.4f;
    uint32_t snailMat = m.material(snailM);
    Material fishM; fishM.name = "aquarium/fish"; fishM.albedo = srgb(196, 104, 52); fishM.roughness = 0.3f;
    uint32_t fishMat = m.material(fishM);
    Material finM; finM.name = "aquarium/fin"; finM.albedo = srgb(150, 80, 50); finM.roughness = 0.5f;
    uint32_t finMat = m.material(finM);
    Material cableM; cableM.name = "aquarium/cable"; cableM.albedo = srgb(16, 16, 17); cableM.roughness = 0.5f;
    uint32_t cableMat = m.material(cableM);
    Material airStoneM; airStoneM.name = "aquarium/airstone"; airStoneM.albedo = srgb(120, 124, 120); airStoneM.roughness = 0.9f;
    uint32_t airStone = m.material(airStoneM);

    // ---- Base tray + top rim -------------------------------------------------------------
    m.b.roundedBox({-hw - 0.004f, 0.0f, -hd - 0.004f}, {hw + 0.004f, kBase, hd + 0.004f}, 0.0035f, 1);
    m.emit(black);

    {   // top frame: wide bars at back and sides, thin on the front, rounded
        const float y0 = kTopRim - 0.004f, y1 = kTopRim + 0.008f;
        m.b.roundedBox({-hw - 0.003f, y0, -hd - 0.003f}, {hw + 0.003f, y1, -hd + 0.022f}, 0.0025f, 1);   // back
        m.b.roundedBox({-hw - 0.003f, y0, -hd - 0.003f}, {-hw + 0.020f, y1, hd + 0.003f}, 0.0025f, 1);   // left
        m.b.roundedBox({hw - 0.020f, y0, -hd - 0.003f}, {hw + 0.003f, y1, hd + 0.003f}, 0.0025f, 1);     // right
        m.b.roundedBox({-hw - 0.003f, y0, hd - 0.010f}, {hw + 0.003f, y1, hd + 0.003f}, 0.0025f, 1);     // front (thin)
        m.emit(rim);
    }
    // silicone seal beads along the bottom inside corners (grey-black)
    {
        const float y = kBase + 0.001f;
        m.b.tube({{-hw + kGlassT, y + 0.003f, hd - kGlassT}, {hw - kGlassT, y + 0.003f, hd - kGlassT}}, 0.0025f, 5, false);
        m.b.tube({{-hw + kGlassT, y + 0.003f, -hd + kGlassT}, {hw - kGlassT, y + 0.003f, -hd + kGlassT}}, 0.0025f, 5, false);
        m.emit(black);
    }

    // ---- Gravel bed: sloped top surface + closed sides ---------------------------------
    {
        const float gx = hw - kGlassT - 0.001f, gz = hd - kGlassT - 0.001f;
        const float yb = kBase + 0.001f;
        auto topH = [&](float x, float z) {
            float slope = 0.034f + 0.034f * (0.5f - z / kD);     // front 0.034, back 0.068 above base
            float bump = 0.008f * (fbm2((x + 1.0f) * 9.0f, (z + 1.0f) * 9.0f, 4301, 3) - 0.5f);
            return yb + slope + bump;
        };
        m.b.sheet(20, 14, [&](float s, float t) {
            float x = -gx + 2 * gx * s, z = gz - 2 * gz * t;      // t=0 front
            return vec3(x, topH(x, z), z);
        });
        for (int side = 0; side < 4; ++side) {
            m.b.sheet(16, 1, [&](float s, float t) {
                float x, z;
                if (side == 0) { x = -gx + 2 * gx * s; z = gz; }
                else if (side == 1) { x = gx - 2 * gx * s; z = -gz; }
                else if (side == 2) { x = -gx; z = gz - 2 * gz * s; }
                else { x = gx; z = -gz + 2 * gz * s; }
                return vec3(x, yb + (topH(x, z) - yb) * t, z);
            });
        }
        m.emit(gravel, true, false);
    }

    // ---- Stones and driftwood ------------------------------------------------------
    {
        struct St { float x, z, r, sy; };
        const St st[] = {{-0.115f, 0.015f, 0.026f, 0.7f}, {-0.075f, 0.03f, 0.016f, 0.8f}, {0.135f, -0.06f, 0.030f, 0.65f},
                         {0.06f, 0.06f, 0.014f, 0.7f}};
        for (const St& s : st) {
            MeshBuilder t;
            t.sphere({0, 0, 0}, s.r, 9, 5);
            float sl = 0.034f + 0.034f * (0.5f - s.z / kD);
            addTo(m.b, t, translate({s.x, kBase + sl + s.r * s.sy * 0.35f, s.z}) * scale({1.15f, s.sy, 0.95f}) * rotateY(s.x * 20.0f));
        }
        m.emit(stone);
        std::vector<vec3> p = {{-0.15f, 0.075f, -0.095f}, {-0.10f, 0.090f, -0.085f}, {-0.04f, 0.085f, -0.10f}, {0.02f, 0.105f, -0.09f}};
        m.b.tube(p, 0.007f, 8, true);
        std::vector<vec3> p2 = {{-0.04f, 0.085f, -0.10f}, {-0.02f, 0.125f, -0.105f}, {0.0f, 0.15f, -0.10f}};
        m.b.tube(p2, 0.004f, 6, true);
        m.emit(wood);
    }

    // ---- Plants --------------------------------------------------------------------------
    {
        MeshBuilder la, lb, lc, ld;
        auto plantY = [&](float z) { return kBase + 0.034f + 0.034f * (0.5f - z / kD); };
        struct Tuft { float x, z; int n; float h; };
        const Tuft tufts[] = {{-0.14f, -0.03f, 13, 0.27f}, {0.05f, -0.10f, 15, 0.28f}, {-0.02f, 0.02f, 11, 0.25f},
                              {0.13f, 0.04f, 11, 0.26f}, {-0.16f, 0.09f, 9, 0.21f}, {-0.07f, -0.11f, 11, 0.28f},
                              {0.0f, -0.06f, 10, 0.27f}};
        for (const Tuft& tf : tufts) {
            for (int i = 0; i < tf.n; ++i) {
                float r1 = m.rng.uniform(), r2 = m.rng.uniform(), r3 = m.rng.uniform(), r4 = m.rng.uniform();
                float x = tf.x + (r1 - 0.5f) * 0.035f, z = tf.z + (r2 - 0.5f) * 0.035f;
                float h = tf.h * (0.55f + 0.45f * r3);
                MeshBuilder& dst = (r4 > 0.93f) ? ld : ((i % 3 == 0) ? lb : ((i % 5 == 4) ? lc : la));
                ribbonLeaf(dst, x, plantY(z) - 0.002f, z, h, 0.010f + 0.005f * r4, r1 * 6.28f, 0.35f + 0.7f * r2,
                           r3 * 6.28f, 0.012f * r4);
            }
        }
        m.b.append(la); m.emit(leafGreen, true, false);
        m.b.append(lb); m.emit(leafLight, true, false);
        m.b.append(lc); m.emit(leafDark, true, false);
        m.b.append(ld); m.emit(leafBrown, true, false);

        MeshBuilder an;
        const vec3 ab[] = {{0.10f, plantY(0.075f), 0.075f}, {-0.105f, plantY(0.01f), 0.0f}};
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i < 4; ++i) {
                float yaw = (i * 1.6f + k * 0.9f);
                broadLeaf(an, ab[k] + vec3(0.006f * std::sin(i * 2.0f), 0, 0.006f * std::cos(i * 2.0f)), 0.045f + 0.012f * i,
                          yaw, 22.0f + 6.0f * i, 0.045f, 0.028f);
            }
        m.b.append(an); m.emit(leafGreen, true, false);
    }

    // ---- Internal filter (back right) and air stone ----------------------------------
    {
        const float fx = hw - 0.040f, fz = -hd + 0.030f;
        const float fy = kBase + 0.060f;   // sits on the gravel
        m.b.roundedBox({fx - 0.026f, fy, fz - 0.018f}, {fx + 0.026f, fy + 0.125f, fz + 0.018f}, 0.004f, 1);
        for (int i = 0; i < 9; ++i)
            m.b.box({fx - 0.020f, fy + 0.008f + i * 0.0105f, fz + 0.0175f}, {fx + 0.020f, fy + 0.014f + i * 0.0105f, fz + 0.0205f});
        m.b.tube({{fx - 0.026f, fy + 0.115f, fz}, {fx - 0.040f, fy + 0.115f, fz}, {fx - 0.052f, fy + 0.112f, fz + 0.004f}}, 0.0045f, 8, true);
        m.emit(black);
        for (int i = 0; i < 2; ++i) {   // suction cups on the back glass
            MeshBuilder c;
            c.lathe({0, 0, 0}, {{0.002f, 0.0f}, {0.010f, 0.0f}, {0.009f, 0.0015f}, {0.003f, 0.003f}, {0.0f, 0.003f}}, 12, false, true);
            addTo(m.b, c, translate({fx + (i ? 0.014f : -0.014f), fy + 0.07f, -hd + kGlassT + 0.003f}) * rotX(90.0f));
        }
        m.emit(black);
        MeshBuilder as;
        as.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.011f, 0.0f}, {0.012f, 0.004f}, {0.010f, 0.016f}, {0.0f, 0.018f}}, 14);
        addTo(m.b, as, translate({-0.145f, kBase + 0.060f, -0.10f}));
        m.emit(airStone);
    }

    // ---- Clear air tubing (glass draw): over the back rim, down into the water ----------
    {
        std::vector<vec3> inTank = {{-0.145f, kBase + 0.075f, -0.10f}, {-0.160f, 0.14f, -0.11f}, {-0.165f, 0.24f, -hd + 0.015f},
                                    {-0.160f, kTopRim + 0.012f, -hd + 0.010f}, {-0.155f, kTopRim + 0.008f, -hd - 0.010f}};
        m.b.tube(inTank, 0.0022f, 8, true);
        std::vector<vec3> outTank = {{-0.155f, kTopRim + 0.008f, -hd - 0.010f}, {-0.120f, kTopRim + 0.008f, -hd - 0.030f},
                                     {-0.03f, 0.05f, -hd - 0.06f}, {0.07f, 0.004f, -hd - 0.10f}};
        m.b.tube(outTank, 0.0022f, 8, true);
        std::vector<vec3> hose = {{hw - 0.030f, 0.21f, -hd + 0.030f}, {hw - 0.020f, kTopRim + 0.014f, -hd + 0.030f},
                                  {hw + 0.015f, kTopRim + 0.014f, -hd + 0.040f}, {hw + 0.030f, 0.15f, -hd + 0.050f},
                                  {hw + 0.032f, 0.02f, -hd + 0.06f}, {hw + 0.06f, 0.004f, -hd + 0.10f}};
        m.b.tube(hose, 0.0045f, 8, true);
        m.emit(tubeGlass);
    }

    // ---- Algae film on the back glass (patchy, opaque, ragged upper edge) ------------------
    {
        const float x0 = -hw + kGlassT + 0.0006f, x1 = hw - kGlassT - 0.0006f, z = -hd + kGlassT + 0.0008f;
        const float yb = kBase + 0.002f;
        m.b.sheet(48, 3, [&](float s, float t) {
            float x = x0 + (x1 - x0) * s;
            float edge = 0.09f + 0.16f * fbm2(x * 9.0f + 5.0f, 0.3f, 4401, 4) + 0.05f * fbm2(x * 60.0f + 5.0f, 0.7f, 4402, 2);
            // heavier in the corners
            float cornerBoost = 0.06f * (std::pow(std::abs(s - 0.5f) * 2.0f, 3.0f));
            return vec3(x, yb + (edge + cornerBoost) * t, z);
        });
        m.emit(haze, true, false);
        // film along the bottom of the front glass inside
        m.b.sheet(48, 2, [&](float s, float t) {
            float x = x0 + (x1 - x0) * s;
            float edge = 0.012f + 0.02f * fbm2(x * 20.0f + 2.0f, 0.9f, 4403, 3);
            return vec3(x, yb + edge * t, hd - kGlassT - 0.0008f);
        });
        m.emit(haze, true, false);
    }

    // ---- Silicone beads, fish, snails -----------------------------------------------------
    {
        // black silicone in the four inner vertical corners and along the bottom edge of the front glass
        const float gx = hw - kGlassT - 0.0012f, gz = hd - kGlassT - 0.0012f;
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            std::vector<vec3> p;
            for (int k = 0; k <= 5; ++k) {
                float y = kBase + 0.004f + (kTopRim - kBase - 0.010f) * k / 5.0f;
                float w = 0.0007f * (noise2(y * 90.0f + i * 5.0f, 0.5f, 4511) - 0.5f);
                p.push_back({sx * gx + w, y, sz * gz + w});
            }
            m.b.tube(p, 0.0016f, 5, false);
        }
        m.emit(black, false, false);

        // three small orange-red fish and two ramshorn snails
        struct Fish { float x, y, z, yaw; };
        const Fish fs[] = {{-0.045f, 0.165f, 0.050f, 0.5f}, {0.060f, 0.120f, 0.085f, 2.6f}, {0.010f, 0.200f, -0.020f, 4.0f}};
        for (const Fish& f : fs) {
            MeshBuilder body, fin;
            body.sphere({0, 0, 0}, 0.0045f, 8, 5);
            body.transform(scale({2.7f, 1.0f, 0.75f}));
            fin.sheet(2, 2, [](float s, float t) { return vec3(-0.011f - 0.011f * t, (s - 0.5f) * (0.003f + 0.011f * t), 0.0f); });   // tail
            fin.sheet(2, 2, [](float s, float t) { return vec3(-0.004f + 0.007f * (1.0f - t) - 0.007f * s, 0.0040f + 0.0045f * t * (1.0f - s), 0.0f); });   // dorsal fin
            mat4 xf = translate({f.x, f.y, f.z}) * rotateY(f.yaw) * rotZ(4.0f * std::sin(f.yaw * 3.0f));
            addTo(m.b, body, xf);
            m.emit(fishMat, false, false);
            addTo(m.b, fin, xf);
            m.emit(finMat, true, false);
        }
        {
            auto sy = [&](float z) { return kBase + 0.034f + 0.034f * (0.5f - z / kD); };
            MeshBuilder sn;
            const float sxs[] = {-0.100f, 0.015f};
            const float szs[] = {0.125f, 0.140f};
            for (int i = 0; i < 2; ++i) {
                MeshBuilder t;
                t.sphere({0, 0, 0}, 0.0075f, 8, 5);
                t.transform(scale({1.0f, 1.0f, 0.55f}));
                addTo(sn, t, translate({sxs[i], sy(szs[i]) + 0.0065f, szs[i]}) * rotateY(0.6f + i) * rotX(78.0f));
            }
            m.b.append(sn);
            m.emit(snailMat, false, false);
        }
    }

    // ---- Limescale on the glass: a waterline ring, drips above it and dried drops ---------------
    {
        const float yw = kWaterTop + 0.0002f;
        const float ix = hw - kGlassT - 0.0004f, iz = hd - kGlassT - 0.0004f;
        std::vector<vec3> ring;
        const vec3 corners[5] = {{-ix, yw, iz}, {ix, yw, iz}, {ix, yw, -iz}, {-ix, yw, -iz}, {-ix, yw, iz}};
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 8; ++k) {
                float f = k / 8.0f;
                vec3 q = corners[c] + (corners[c + 1] - corners[c]) * f;
                q.y += 0.0012f * (noise2(q.x * 40.0f + q.z * 31.0f, 0.2f, 4521) - 0.5f);
                ring.push_back(q);
            }
        ring.push_back(ring.front());
        m.b.tube(ring, 0.0009f, 4, false);
        // dried drops and splash marks: small tilted quads scattered on the front/side glass, thicker towards the rim
        for (int i = 0; i < 80; ++i) {
            float r1 = m.rng.uniform(), r2 = m.rng.uniform(), r3 = m.rng.uniform(), r4 = m.rng.uniform();
            float y = kTopRim - 0.004f - (kTopRim - kBase - 0.02f) * r2 * r2 * r2;   // clustered near the top
            float sz = 0.0009f + 0.0026f * r3 * r3;
            vec3 c;
            mat4 rot;
            int face = i % 5;
            if (face <= 2) { c = vec3(-hw + 0.012f + (kW - 0.024f) * r1, y, hd + 0.0002f); }                     // front outside
            else if (face == 3) { c = vec3(-hw - 0.0002f, y, -hd + 0.02f + (kD - 0.04f) * r1); }                // left outside
            else { c = vec3(hw + 0.0002f, y, -hd + 0.02f + (kD - 0.04f) * r1); }                               // right outside
            MeshBuilder q;
            q.quad({-sz, -sz * (0.6f + r4), 0.0f}, {2 * sz, 0.0f, 0.0f}, {0.0f, 2 * sz * (0.6f + r4), 0.0f});
            if (face <= 2) rot = translate(c);
            else rot = translate(c) * rotateY(face == 3 ? -kPi * 0.5f : kPi * 0.5f);
            addTo(m.b, q, rot * rotZ(r1 * 360.0f));
        }
        m.emit(scaleMat, true, false);
    }

    // ---- Power cable of the filter: over the back rim, down behind the tank, off to the right --------
    {
        std::vector<vec3> p = {{hw - 0.040f, 0.19f, -hd + 0.030f}, {hw - 0.040f, kTopRim + 0.012f, -hd + 0.016f}, {hw - 0.038f, kTopRim + 0.006f, -hd - 0.008f},
                               {hw - 0.032f, 0.20f, -hd - 0.012f}, {hw - 0.020f, 0.05f, -hd - 0.018f}, {hw + 0.002f, 0.004f, -hd - 0.040f},
                               {hw + 0.040f, 0.003f, -hd - 0.070f}, {hw + 0.080f, 0.003f, -hd - 0.060f}, {hw + 0.130f, 0.003f, -hd - 0.095f}};
        std::vector<vec3> sp;
        for (size_t i = 0; i + 1 < p.size(); ++i) {
            vec3 p0 = p[i == 0 ? 0 : i - 1], p1 = p[i], p2 = p[i + 1], p3 = p[i + 2 < p.size() ? i + 2 : i + 1];
            for (int k = 0; k < 4; ++k) {
                float t = k / 4.0f, t2 = t * t, t3 = t2 * t;
                sp.push_back((p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f);
            }
        }
        sp.push_back(p.back());
        m.b.tube(sp, 0.0022f, 6, true);
        m.emit(cableMat, false, false);
    }

    // ---- Glass walls (4 mm) and the water volume ---------------------------------------
    {
        const float y0 = kBase, y1 = kTopRim;
        m.b.roundedBox({-hw, y0, hd - kGlassT}, {hw, y1, hd}, 0.0008f, 1);      // front
        m.b.roundedBox({-hw, y0, -hd}, {hw, y1, -hd + kGlassT}, 0.0008f, 1);    // back
        m.b.roundedBox({-hw, y0, -hd + kGlassT}, {-hw + kGlassT, y1, hd - kGlassT}, 0.0008f, 1);
        m.b.roundedBox({hw - kGlassT, y0, -hd + kGlassT}, {hw, y1, hd - kGlassT}, 0.0008f, 1);
        m.emit(glass, false, false, DrawKind::Glass);
        const float e = kGlassT + 0.0004f;
        m.b.roundedBox({-hw + e, kBase + 0.001f, -hd + e}, {hw - e, kWaterTop, hd - e}, 0.0006f, 1);
        m.emit(water, false, false, DrawKind::Glass);
    }
}
