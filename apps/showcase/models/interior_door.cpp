// Closed interior door in the door wall (owner's room): dark wenge-laminate leaf
// 0.80 x 2.00 m in a 0.85 x 2.05 m opening, wooden box jambs lining the 0.20 m wall
// thickness, flat casing (architrave) boards on the room side with a butted head piece,
// three hinge knuckles on the left, a brushed stainless lever handle with a round rose on
// the right and a key escutcheon below it, a small gap all around the leaf.
// Origin: bottom centre of the opening, the leaf face is the plane z = 0 and faces +Z
// (into the room); the wall behind is z < 0.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kOpenW = 0.85f, kOpenH = 2.05f, kWall = 0.20f;
constexpr float kLeafW = 0.80f, kLeafT = 0.040f;
constexpr float kLeafBot = 0.020f, kLeafTop = 2.025f;
constexpr float kCaseW = 0.070f, kCaseT = 0.012f;


// Anisotropic tileable value noise: lattice periods px (along x) and py (along y).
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
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
// fbm over the unit tile: cells (cx, cy) at the first octave, doubling each octave.
float tnoise(float u, float v, int cx, int cy, int octaves, uint32_t seed) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * vnoise(u * cx, v * cy, cx, cy, seed + o * 17);
        norm += amp;
        amp *= 0.5f; cx *= 2; cy *= 2;
    }
    return sum / norm;
}

// Wenge-look decor laminate: near-black brown with long fine pores, a few lighter brown
// streaks and slow cathedral-like figure, grain runs along v. Tile = 2 m in both directions
// (so the 2 m leaf does not repeat), roughness follows the pores (satin film in the pores is
// duller, the flat between them a little glossier) and there are a few faint light scuffs.
vec4 wengeAlbedo(float u, float v) {
    float broad = tnoise(u, v, 9, 2, 4, 7101);       // slow tone changes across the board
    float streak = tnoise(u, v, 200, 4, 2, 7102);   // fine lengthwise lines (~1 cm)
    float pore = tnoise(u, v, 420, 36, 2, 7103);    // pores and flecks
    float fig = tnoise(u, v, 14, 3, 3, 7104);       // large figure
    float vein = tnoise(u + 0.05f * fig, v, 40, 3, 3, 7106);   // soft lengthwise figure, no sin stripes
    vein = std::pow(vein, 2.0f);
    vec3 dark = srgb(32, 19, 14), mid = srgb(66, 38, 27), light = srgb(104, 70, 50);
    float k = clampf(0.38f * streak + 0.40f * vein + 0.30f * (broad - 0.5f) + 0.20f * (fig - 0.5f), 0.0f, 1.0f);
    vec3 c = dark * (1.0f - k) + mid * k;
    float hl = clampf((streak - 0.60f) * 2.8f + (vein - 0.75f), 0.0f, 1.0f);
    c = c * (1.0f - 0.12f * hl) + light * (0.12f * hl);
    c = c * (0.90f + 0.20f * pore);
    float scuff = std::max(0.0f, tnoise(u, v, 5, 5, 3, 7105) - 0.66f) * 3.0f;   // dull worn patches
    float rough = 0.38f + 0.10f * pore + 0.06f * (1.0f - k) + 0.20f * scuff;
    c = c * (1.0f + 0.25f * scuff);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.2f, 0.7f));
}
float wengeHeight(float u, float v) {
    float pore = tnoise(u, v, 420, 36, 2, 7103);
    float streak = tnoise(u, v, 340, 4, 3, 7102);
    return 0.55f * pore + 0.45f * streak;
}

// Brushed stainless: fine streaks along u.
vec4 brushedAlbedo(float u, float v) {
    float s = tnoise(u, v, 4, 220, 3, 7111);
    float f = tnoise(u, v, 30, 600, 2, 7112);
    vec3 c = srgb(172, 174, 176) * (0.90f + 0.14f * s + 0.04f * f);
    return vec4(c.x, c.y, c.z, 0.30f + 0.14f * s);
}
float brushedHeight(float u, float v) { return tnoise(u, v, 4, 220, 3, 7111); }

void addTo(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src.vertices.clear();
    src.indices.clear();
}
}  // namespace

D3_MODEL(interior_door, "Closed dark wenge interior door with casing and lever handle", 0.99f, 2.12f, 0.25f) {
    using namespace showcase;

    Material wl; wl.name = "interior_door/leaf"; wl.albedo = vec3(1.0f);
    wl.albedoTexture = m.texture("interior_door/wenge", wengeAlbedo, wengeHeight, 0.10f);
    wl.normalTexture = wl.albedoTexture;
    wl.uvScaleU = wl.uvScaleV = 0.5f;
    uint32_t leafM = m.material(wl);

    // trim and jambs: same laminate, a little warmer/redder (stained solid wood look)
    Material wc = wl; wc.name = "interior_door/casing"; wc.albedo = vec3(1.12f, 0.98f, 0.92f); wc.uvScaleU = wc.uvScaleV = 0.5f;
    uint32_t caseM = m.material(wc);

    // jambs: same decor, darker and cooler (a different batch of laminate than the casing)
    Material wj = wl; wj.name = "interior_door/jamb"; wj.albedo = vec3(0.92f, 0.90f, 0.92f); wj.uvScaleU = wj.uvScaleV = 0.5f;
    uint32_t jambM = m.material(wj);

    // paint / caulk bead between casing and wall: matte, pale blue-white like the wall paint
    Material cl; cl.name = "interior_door/caulk"; cl.albedo = srgb(176, 190, 206); cl.roughness = 0.9f;
    uint32_t caulk = m.material(cl);
    Material dst; dst.name = "interior_door/dust"; dst.albedo = srgb(120, 112, 100); dst.roughness = 0.95f;
    uint32_t dustM = m.material(dst);

    Material br; br.name = "interior_door/steel"; br.albedo = vec3(1.0f); br.metallic = 1.0f;
    br.albedoTexture = m.texture("interior_door/brushed", brushedAlbedo, brushedHeight, 0.3f);
    br.normalTexture = br.albedoTexture;
    br.uvScaleU = br.uvScaleV = 1.0f / 0.25f;
    uint32_t steel = m.material(br);

    Material dk; dk.name = "interior_door/dark"; dk.albedo = srgb(8, 8, 8); dk.roughness = 0.9f;
    uint32_t dark = m.material(dk);

    const float hw = kOpenW / 2;
    const float lw = kLeafW / 2;

    // dark rebate backing behind the leaf: the gaps around the leaf show a dark recess, not light
    m.b.box({-hw + 0.001f, 0.0f, -kLeafT - 0.012f}, {hw - 0.001f, kOpenH - 0.001f, -kLeafT - 0.010f});
    m.emit(dark);

    // ---- Door leaf (z in [-0.04, 0]); grain runs vertically -------------------------------
    m.b.roundedBox({-lw, kLeafBot, -kLeafT}, {lw, kLeafTop, 0.0f}, 0.003f, 2);
    m.emit(leafM);

    // ---- Box jambs lining the wall opening (z from -0.20 to 0) ---------------------------
    {
        const float jt = (kOpenW - 0.8070f) / 2;   // jamb board thickness (~22 mm)
        m.b.roundedBox({-hw, 0.0f, -kWall}, {-hw + jt, kOpenH, 0.0f}, 0.002f, 1);               // left
        m.b.roundedBox({hw - jt, 0.0f, -kWall}, {hw, kOpenH, 0.0f}, 0.002f, 1);                 // right
        m.emit(jambM);
        // head jamb: built as a vertical board (grain along y) and laid across the opening
        MeshBuilder t;
        t.roundedBox({-jt / 2, -(hw - jt), -kWall / 2}, {jt / 2, (hw - jt), kWall / 2}, 0.002f, 1);
        addTo(m.b, t, translate({0, kOpenH - jt / 2, -kWall / 2}) * rotZ(90.0f));
        m.emit(jambM);
    }

    // ---- Casing (architrave) on the room side: two vertical boards, a head board on top ----
    {
        const float xi = hw - 0.0015f, xo = hw + kCaseW - 0.0015f;
        m.b.roundedBox({-xo, 0.0f, 0.0f}, {-xi, kOpenH, kCaseT}, 0.0035f, 2);
        m.b.roundedBox({xi, 0.0f, 0.0f}, {xo, kOpenH, kCaseT}, 0.0035f, 2);
        // inner bead along the opening edge
        m.b.roundedBox({-xi - 0.0055f, 0.0f, kCaseT - 0.0005f}, {-xi, kOpenH, kCaseT + 0.004f}, 0.0018f, 1);
        m.b.roundedBox({xi, 0.0f, kCaseT - 0.0005f}, {xi + 0.0055f, kOpenH, kCaseT + 0.004f}, 0.0018f, 1);
        m.emit(caseM);
        // head casing: built vertical so the grain follows its length, then laid down on top
        MeshBuilder h2;
        const float len = 2.0f * xo, hh = kCaseW;
        h2.roundedBox({-hh / 2, -len / 2, 0.0f}, {hh / 2, len / 2, kCaseT}, 0.0035f, 2);
        addTo(m.b, h2, translate({0.0f, kOpenH + hh / 2, 0.0f}) * rotZ(90.0f));
        MeshBuilder bead;
        bead.roundedBox({-0.0027f, -(xi + 0.0055f), kCaseT - 0.0005f}, {0.0027f, xi + 0.0055f, kCaseT + 0.004f}, 0.0012f, 1);
        addTo(m.b, bead, translate({0.0f, kOpenH + 0.0027f, 0.0f}) * rotZ(90.0f));
        m.emit(caseM);
        // caulk / paint bead where the casing meets the wall (outer edge), slightly uneven
        const float xe = xo + 0.0004f, yt = kOpenH + hh;
        auto bead2 = [&](vec3 a, vec3 b) {
            const int n = 10;
            std::vector<vec3> pts;
            for (int i = 0; i <= n; ++i) {
                float f = float(i) / n;
                float w = 0.0007f * (noise2(f * 6.0f + a.x * 7.0f, a.y * 3.0f + b.z, 7301) - 0.5f);
                pts.push_back(a + (b - a) * f + vec3(w, w, 0.0f));
            }
            m.b.tube(pts, 0.0013f, 5, true);
        };
        bead2({-xe, 0.0f, 0.0004f}, {-xe, yt, 0.0004f});
        bead2({xe, 0.0f, 0.0004f}, {xe, yt, 0.0004f});
        bead2({-xe, yt + 0.0004f, 0.0004f}, {xe, yt + 0.0004f, 0.0004f});
        m.emit(caulk, false, false);
        // dust furrow on the top edge of the head casing
        m.b.roundedBox({-xo + 0.004f, yt, 0.0015f}, {xo - 0.004f, yt + 0.0006f, kCaseT - 0.002f}, 0.0002f, 1);
        m.emit(dustM, false, false);
    }

    // ---- Hinge knuckles (left side, in the gap between leaf and jamb) -------------------
    {
        for (float y : {0.25f, 1.02f, 1.78f}) {
            m.b.cylinder({-lw - 0.0010f, y - 0.050f, -0.011f}, 0.0078f, 0.100f, 14);
            m.b.sphere({-lw - 0.0010f, y + 0.052f, -0.011f}, 0.0060f, 10, 5);   // finial caps
            m.b.sphere({-lw - 0.0010f, y - 0.052f, -0.011f}, 0.0060f, 10, 5);
            // leaf and jamb plates
            m.b.roundedBox({-lw - 0.0005f, y - 0.045f, -0.0125f}, {-lw + 0.014f, y + 0.045f, -0.0095f}, 0.0006f, 1);
        }
        m.emit(steel);
    }

    // ---- Lever handle: round rose with two screw caps, flared neck, flat-oval bent lever; key
    //      escutcheon with a keyhole below; strike plate edge visible in the gap -------------------
    {
        const float hx = lw - 0.058f, hy = 1.00f;
        MeshBuilder rose;
        rose.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0285f, 0.0f}, {0.0295f, 0.0022f}, {0.0285f, 0.0052f}, {0.0255f, 0.0076f}, {0.0225f, 0.0082f},
                               {0.0f, 0.0082f}}, 40, false, false);
        addTo(m.b, rose, translate({hx, hy, 0.0f}) * rotX(90.0f));
        // flared neck (spindle cover): wide at the rose, narrowing, then the lever grip
        MeshBuilder neck;
        neck.lathe({0, 0, 0}, {{0.0125f, 0.0f}, {0.0120f, 0.0035f}, {0.0098f, 0.012f}, {0.0085f, 0.026f}, {0.0085f, 0.040f}}, 24, false, false);
        addTo(m.b, neck, translate({hx, hy, 0.0082f}) * rotX(90.0f));
        // lever: a gently bent flat-oval bar built as a swept sheet (taller than thick), round end
        const float zr = 0.0082f + 0.040f;
        const vec3 q0(hx, hy, zr - 0.004f);
        std::vector<vec3> path = {q0, {hx - 0.006f, hy - 0.001f, zr + 0.007f}, {hx - 0.024f, hy - 0.005f, zr + 0.014f},
                                  {hx - 0.060f, hy - 0.008f, zr + 0.014f}, {hx - 0.104f, hy - 0.012f, zr + 0.011f}, {hx - 0.118f, hy - 0.014f, zr + 0.008f}};
        const int np = 16, ns = 14;
        std::vector<vec3> sp;
        {
            // Catmull-Rom through the path
            for (size_t i = 0; i + 1 < path.size(); ++i) {
                vec3 p0 = path[i == 0 ? 0 : i - 1], p1 = path[i], p2 = path[i + 1], p3 = path[i + 2 < path.size() ? i + 2 : i + 1];
                for (int k = 0; k < 4; ++k) {
                    float t = float(k) / 4, t2 = t * t, t3 = t2 * t;
                    sp.push_back((p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f);
                }
            }
            sp.push_back(path.back());
        }
        (void)np;
        const int nn = int(sp.size());
        m.b.sheet(ns, nn - 1, [&](float s2, float t2) {
            float f = t2 * (nn - 1);
            int i = std::min(int(f), nn - 2);
            float w = f - i;
            vec3 c = sp[i] + (sp[i + 1] - sp[i]) * w;
            // taper to a rounded end over the last 6 %
            float endk = t2 > 0.94f ? std::sqrt(std::max(0.0f, 1.0f - (t2 - 0.94f) / 0.06f * ((t2 - 0.94f) / 0.06f))) : 1.0f;
            float a = 2.0f * kPi * s2;
            float ry = 0.0082f * endk, rz = 0.0056f * endk;
            // cross-section ellipse in the plane (Y, Z) rotated softly around the bar
            vec3 tan = normalize(sp[std::min(i + 1, nn - 1)] - sp[i]);
            vec3 side = normalize(cross(tan, vec3(0, 1, 0)));
            vec3 up = normalize(cross(side, tan));
            return c + up * (std::cos(a) * ry) + side * (std::sin(a) * rz);
        });
        // end cap
        m.b.sphere(sp.back(), 0.0056f, 10, 6);
        // key escutcheon below, plus two screw caps on the rose
        m.b.roundedBox({hx - 0.0095f, hy - 0.080f, 0.0f}, {hx + 0.0095f, hy - 0.044f, 0.0030f}, 0.0022f, 2);
        for (int k = 0; k < 2; ++k) {
            MeshBuilder cap;
            cap.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0030f, 0.0f}, {0.0030f, 0.0010f}, {0.0f, 0.0016f}}, 10, false, true);
            addTo(m.b, cap, translate({hx + (k ? 0.0185f : -0.0185f), hy, 0.0082f}) * rotX(90.0f));
        }
        m.emit(steel);
        // keyhole slot + dark gap ring around the spindle
        m.b.roundedBox({hx - 0.0013f, hy - 0.066f, 0.0029f}, {hx + 0.0013f, hy - 0.052f, 0.0034f}, 0.0006f, 1);
        m.b.cylinder({hx, hy - 0.0525f, 0.0029f}, 0.0030f, 0.0005f, 12);
        m.emit(dark);
        // strike plate on the right jamb, seen edge-on in the gap: a short brushed plate with two screws
        m.b.roundedBox({lw + 0.0006f, hy - 0.085f, -0.030f}, {lw + 0.0016f, hy + 0.030f, -0.008f}, 0.0003f, 1);
        // latch tongue just visible in the side gap
        m.b.roundedBox({lw - 0.001f, hy - 0.012f, -0.026f}, {lw + 0.0018f, hy + 0.012f, -0.014f}, 0.0006f, 1);
        m.emit(steel);
    }
}
