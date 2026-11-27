// Closed interior door in the door wall: dark wenge-laminate leaf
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
// Quarter-cut wenge figure: straight alternating dark/light growth bands, domain-warped so
// they wander and pinch; open pores as elongated dashes (~0.4 x 6 mm) filled dark; faint
// ray flecks across the grain; per-leaf tone drift; satin lacquer roughness with duller
// pores, polish near the handle height band and a few light scuffs.
vec4 wengeAlbedo(float u, float v) {
    float warpA = tnoise(u, v, 6, 2, 3, 7121);
    float warpB = tnoise(u, v, 24, 3, 2, 7122);
    float bu = u + 0.020f * (warpA - 0.5f) + 0.004f * (warpB - 0.5f);
    float band = tnoise(bu, v, 160, 2, 2, 7123);          // ~1.2 cm wide growth bands
    float bandF = tnoise(bu, v, 256, 4, 2, 7124);         // fine lines inside them
    band = clampf((band - 0.5f) * 2.4f + 0.5f, 0.0f, 1.0f);
    float pore = tnoise(u, v, 512, 48, 1, 7103);          // dashes: long along v
    float poreM = clampf((0.30f - pore) * 5.0f, 0.0f, 1.0f);
    float ray = tnoise(u, v, 40, 220, 1, 7125);           // short flecks across the grain
    float rayM = clampf((ray - 0.80f) * 6.0f, 0.0f, 1.0f);
    float broad = tnoise(u, v, 5, 2, 3, 7101);
    vec3 dark = srgb(30, 18, 13), mid = srgb(62, 38, 27), light = srgb(98, 66, 46);
    float k = clampf(0.75f * band + 0.15f * bandF - 0.08f + 0.25f * (broad - 0.5f), 0.0f, 1.0f);
    vec3 c = dark * (1.0f - k) + mid * k;
    float hl = clampf((bandF - 0.62f) * 3.0f, 0.0f, 1.0f) * k;
    c = c * (1.0f - 0.25f * hl) + light * (0.25f * hl);
    c = c * (1.0f + 0.12f * rayM);
    c = c * (1.0f - 0.25f * poreM);
    float scuff = std::max(0.0f, tnoise(u, v, 5, 5, 3, 7105) - 0.66f) * 3.0f;
    float polish = tnoise(u, v, 3, 12, 2, 7126);
    float rough = 0.55f + 0.15f * poreM + 0.05f * (1.0f - k) + 0.18f * scuff - 0.06f * clampf((polish - 0.6f) * 3.0f, 0.0f, 1.0f);
    c = c * (1.0f + 0.20f * scuff);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.45f, 0.85f));
}
float wengeHeight(float u, float v) {
    float pore = tnoise(u, v, 512, 48, 1, 7103);
    float poreM = clampf((0.30f - pore) * 5.0f, 0.0f, 1.0f);
    float bandF = tnoise(u + 0.020f * (tnoise(u, v, 6, 2, 3, 7121) - 0.5f) + 0.004f * (tnoise(u, v, 24, 3, 2, 7122) - 0.5f), v, 256, 4, 2, 7124);
    return 0.75f - 0.30f * poreM + 0.20f * bandF;
}

// Brushed stainless: fine streaks along u.
vec4 brushedAlbedo(float u, float v) {
    float s = tnoise(u, v, 4, 220, 3, 7111);
    float f = tnoise(u, v, 30, 600, 2, 7112);
    float smear = tnoise(u, v, 6, 6, 3, 7113);   // fingerprint smears: glossier, slightly darker
    float fp = clampf((smear - 0.58f) * 4.0f, 0.0f, 1.0f);
    vec3 c = srgb(172, 174, 176) * (0.90f + 0.14f * s + 0.04f * f - 0.05f * fp);
    return vec4(c.x, c.y, c.z, clampf(0.30f + 0.14f * s - 0.12f * fp + 0.04f * f, 0.12f, 0.6f));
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
    {
        // leaf hangs very slightly out of true (latch side drops ~1 mm, a hair of twist)
        MeshBuilder leaf;
        leaf.roundedBox({-lw, kLeafBot, -kLeafT}, {lw, kLeafTop, 0.0f}, 0.003f, 2);
        // routed V-grooves: four horizontal decorative lines in the upper half and one low
        addTo(m.b, leaf, translate({-lw, 0, 0}) * rotZ(-0.07f) * trs(vec3(0.0f), 0.05f) * translate({lw, 0, 0}));
        m.emit(leafM);
        // grooves routed by hand-fed router: split in short runs with sub-mm wander in height/width
        for (float gy : {0.42f, 1.24f, 1.40f, 1.56f, 1.72f}) {
            const int ns = 8;
            const float x0 = -lw + 0.085f, x1 = lw - 0.085f;
            for (int k = 0; k < ns; ++k) {
                float a = lerpf(x0, x1, float(k) / ns), b = lerpf(x0, x1, float(k + 1) / ns);
                float dy = 0.00035f * (noise2(gy * 13.0f, k * 0.7f, 7311) - 0.5f) * 2.0f;
                float dw = 0.00025f * (noise2(gy * 9.0f, k * 1.3f, 7312) - 0.5f);
                m.b.box({a, gy - 0.0022f + dy - dw, 0.0002f}, {b + 0.0005f, gy + 0.0022f + dy + dw, 0.0009f});
            }
        }
        m.emit(dark);
        // groove lips: thin lighter bevel faces catching the light above each groove
        for (float gy : {0.42f, 1.24f, 1.40f, 1.56f, 1.72f}) {
            MeshBuilder lip;
            lip.box({-lw + 0.085f, -0.0010f, 0.0f}, {lw - 0.085f, 0.0010f, 0.0016f});
            addTo(m.b, lip, translate({0, gy + 0.0030f, 0.0f}) * rotX(-35.0f));
        }
        m.emit(caseM);
        // edge band on the latch edge: slightly lighter strip visible from an angle
        m.b.box({lw - 0.0005f, kLeafBot + 0.003f, -kLeafT + 0.003f}, {lw + 0.0004f, kLeafTop - 0.004f, -0.003f});
        m.emit(caseM);
    }
    // door stop beads on the jambs (the leaf closes against them) and a threshold strip
    {
        const float jt = (kOpenW - 0.8070f) / 2;
        m.b.roundedBox({-hw + jt, 0.0f, -kLeafT - 0.030f}, {-hw + jt + 0.012f, kOpenH - jt, -kLeafT - 0.0015f}, 0.0015f, 1);
        m.b.roundedBox({hw - jt - 0.012f, 0.0f, -kLeafT - 0.030f}, {hw - jt, kOpenH - jt, -kLeafT - 0.0015f}, 0.0015f, 1);
        m.b.roundedBox({-hw + jt, kOpenH - jt - 0.012f, -kLeafT - 0.030f}, {hw - jt, kOpenH - jt, -kLeafT - 0.0015f}, 0.0015f, 1);
        m.emit(jambM);
        // low oak-tone threshold under the leaf, chamfered on the room side
        m.b.roundedBox({-hw + jt, 0.0f, -kWall + 0.01f}, {hw - jt, 0.012f, 0.006f}, 0.004f, 2);
        m.emit(caseM);
    }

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
        // plinth blocks at the casing feet (thicker, the skirting dies into them)
        m.b.roundedBox({-xo - 0.004f, 0.0f, 0.0f}, {-xi + 0.002f, 0.14f, kCaseT + 0.008f}, 0.003f, 2);
        m.b.roundedBox({xi - 0.002f, 0.0f, 0.0f}, {xo + 0.004f, 0.14f, kCaseT + 0.008f}, 0.003f, 2);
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
    // ---- Stage-2 small details -------------------------------------------------------------
    {
        const float hx = lw - 0.058f, hy = 1.00f, ky = hy - 0.059f;
        Material fb; fb.name = "interior_door/fob"; fb.albedo = srgb(92, 46, 30); fb.roughness = 0.62f;
        uint32_t fob = m.material(fb);
        Material pt; pt.name = "interior_door/putty"; pt.albedo = srgb(70, 50, 38); pt.roughness = 0.75f;
        uint32_t putty = m.material(pt);

        // 1. key left in the lock: short blade stub, flat round bow with a hole (bow plane = y-z)
        m.b.roundedBox({hx - 0.0010f, ky - 0.0050f, 0.0028f}, {hx + 0.0010f, ky + 0.0040f, 0.0105f}, 0.0004f, 1);   // shoulder + shank
        {
            MeshBuilder bow;
            bow.lathe(vec3(0), {{0.0f, 0.0f}, {0.0098f, 0.0f}, {0.0108f, 0.0007f}, {0.0108f, 0.0015f}, {0.0098f, 0.0022f}, {0.0f, 0.0022f}}, 20, false, false);
            addTo(m.b, bow, translate({hx - 0.0011f, ky, 0.0200f}) * rotZ(-90.0f));
        }
        // 2. split key ring through the bow hole, hanging down and resting on the leaf
        {
            std::vector<vec3> ring;
            const vec3 rc(hx + 0.0006f, ky - 0.0100f, 0.0185f);
            for (int i = 0; i <= 24; ++i) {
                float a = 2.0f * kPi * i / 24.0f;
                // ring hangs in a plane tilted ~65 deg towards the door
                float cy = std::cos(a) * 0.0115f, sz = std::sin(a) * 0.0115f;
                ring.push_back(rc + vec3(0.0003f * std::sin(3 * a) + sz * 0.55f, cy * 1.15f - 0.006f, sz * 0.30f));
            }
            m.b.tube(ring, 0.0008f, 6, false);
        }
        // 3. second (smaller) key on the ring, hanging flat against the leaf
        {
            MeshBuilder k2;
            {
                MeshBuilder bw;
                bw.lathe(vec3(0), {{0.0f, 0.0f}, {0.0085f, 0.0f}, {0.0092f, 0.0006f}, {0.0092f, 0.0012f}, {0.0085f, 0.0018f}, {0.0f, 0.0018f}}, 18, false, false);
                bw.transform(rotX(90.0f));
                k2.append(bw);
            }
            k2.roundedBox({-0.0024f, -0.0300f, 0.0002f}, {0.0024f, -0.0070f, 0.0016f}, 0.0005f, 1);   // blade
            for (int i = 0; i < 4; ++i)                                                                // bitting
                k2.roundedBox({0.0020f, -0.0280f + 0.0050f * i, 0.0002f}, {0.0036f - 0.0005f * (i & 1), -0.0250f + 0.0050f * i, 0.0016f}, 0.0003f, 1);
            addTo(m.b, k2, translate({hx - 0.0040f, ky - 0.0330f, 0.0036f}) * rotZ(6.0f));
        }
        m.emit(steel);
        // 4. leather fob on the ring (no text): stitched rounded tab leaning on the door
        {
            MeshBuilder tag;
            tag.roundedBox({-0.0100f, -0.034f, -0.0016f}, {0.0100f, 0.0f, 0.0016f}, 0.0014f, 2);
            addTo(m.b, tag, translate({hx + 0.0090f, ky - 0.026f, 0.0060f}) * rotZ(18.0f) * rotX(-8.0f));
            m.emit(fob);
            // stitch line around the fob edge (slightly lighter thread)
            MeshBuilder st;
            for (int i = 0; i < 10; ++i)
                st.box({-0.0078f + 0.0016f * i, -0.0302f, 0.0016f}, {-0.0071f + 0.0016f * i, -0.0296f, 0.0019f});
            for (int i = 0; i < 16; ++i) {
                st.box({-0.0081f, -0.0290f + 0.0017f * i, 0.0016f}, {-0.0075f, -0.0283f + 0.0017f * i, 0.0019f});
                st.box({0.0075f, -0.0290f + 0.0017f * i, 0.0016f}, {0.0081f, -0.0283f + 0.0017f * i, 0.0019f});
            }
            addTo(m.b, st, translate({hx + 0.0090f, ky - 0.026f, 0.0060f}) * rotZ(18.0f) * rotX(-8.0f));
            m.emit(caseM);
        }
        // 5. slots in the rose screw caps and in the strike plate screws
        for (int k = 0; k < 2; ++k) {
            float sx = hx + (k ? 0.0185f : -0.0185f);
            MeshBuilder sl;
            sl.box({-0.0026f, -0.00035f, 0.0f}, {0.0026f, 0.00035f, 0.0006f});
            addTo(m.b, sl, translate({sx, hy, 0.0082f + 0.0012f}) * rotZ(k ? 35.0f : -20.0f));
        }
        // 6. hinge pin heads: tiny dark seam between the knuckle and its finial
        for (float y : {0.25f, 1.02f, 1.78f})
            for (float d : {-1.0f, 1.0f})
                m.b.cylinder({-lw - 0.0010f, y + d * 0.0500f - 0.0003f, -0.011f}, 0.0080f, 0.0006f, 14);
        // 7. rubber seal in the stop bead (visible as a dark line in the side gaps)
        {
            const float jt = (kOpenW - 0.8070f) / 2;
            m.b.box({-hw + jt + 0.0115f, 0.02f, -kLeafT - 0.0060f}, {-hw + jt + 0.0135f, kOpenH - jt - 0.01f, -kLeafT - 0.0010f});
            m.b.box({hw - jt - 0.0135f, 0.02f, -kLeafT - 0.0060f}, {hw - jt - 0.0115f, kOpenH - jt - 0.01f, -kLeafT - 0.0010f});
        }
        m.emit(dark);
        // 8. filled nail holes in the casing (wax putty dots, a touch proud, slightly mismatched)
        {
            const float xc = hw + kCaseW * 0.5f - 0.0015f;
            for (float x : {-0.30f, 0.28f}) {
                MeshBuilder d;
                d.cylinder(vec3(0), 0.0011f, 0.0005f, 8);
                addTo(m.b, d, translate({x, kOpenH + kCaseW * 0.5f, kCaseT - 0.0003f}) * rotX(90.0f));
            }
            for (int s = -1; s <= 1; s += 2)
                for (float y : {0.32f, 0.95f, 1.58f}) {
                    float jx = 0.006f * (noise2(y * 11.0f, float(s), 7321) - 0.5f);
                    MeshBuilder d;
                    d.cylinder(vec3(0), 0.0011f, 0.0005f, 8);
                    addTo(m.b, d, translate({float(s) * xc + jx, y, kCaseT - 0.0003f}) * rotX(90.0f));
                }
            // mitre-like joint line where the head casing meets each leg
            for (int s = -1; s <= 1; s += 2) {
                const float xi = hw - 0.0015f, xo = hw + kCaseW - 0.0015f;
                MeshBuilder j;
                j.box({-0.0004f, 0.0f, 0.0f}, {0.0004f, kCaseW * 1.414f, 0.0004f});
                addTo(m.b, j, translate({float(s) * xi, kOpenH, kCaseT - 0.0001f}) * rotZ(-45.0f * s));
                (void)xo;
            }
        }
        m.emit(putty, false, false);
        // 9. scuffed kick marks near the bottom of the leaf (shoe rubber, very thin, matte)
        {
            const float zf = 0.00025f;
            for (int i = 0; i < 5; ++i) {
                float x = -0.18f + 0.09f * i + 0.04f * (noise2(i * 3.1f, 2.0f, 7331) - 0.5f);
                float y = 0.06f + 0.06f * noise2(i * 1.7f, 5.0f, 7332);
                MeshBuilder sc;
                sc.box({-0.010f, -0.0004f, 0.0f}, {0.010f, 0.0004f, zf});
                addTo(m.b, sc, translate({x, y, 0.0f}) * rotZ(8.0f * (noise2(i * 2.3f, 9.0f, 7333) - 0.5f) * 2.0f));
            }
            m.emit(putty, false, false);
        }
        // 10. over-door hook on the leaf top edge (bent steel strip, rounded hook tip in front)
        {
            const float x0 = -0.12f, y0 = kLeafTop;
            m.b.roundedBox({x0 - 0.009f, y0 - 0.0005f, -kLeafT - 0.0015f}, {x0 + 0.009f, y0 + 0.0015f, 0.0015f}, 0.0006f, 1);
            m.b.roundedBox({x0 - 0.009f, y0 - 0.060f, 0.0f}, {x0 + 0.009f, y0 + 0.0015f, 0.0018f}, 0.0006f, 1);
            std::vector<vec3> hk;
            for (int i = 0; i <= 10; ++i) {
                float a = kPi * i / 10.0f;
                hk.push_back({x0, y0 - 0.058f - 0.010f * std::sin(a), 0.0115f - 0.010f * std::cos(a)});
            }
            hk.push_back({x0, y0 - 0.050f, 0.0225f});
            m.b.tube(hk, 0.0018f, 8, true);
            m.emit(steel);
        }
    }
}
