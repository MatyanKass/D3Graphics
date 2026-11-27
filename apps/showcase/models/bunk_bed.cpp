// Solid wood bunk bed from the owner's room (photos 03/05): stained mid-brown lacquered
// wood, 2.04 x 0.94 x 1.70 m, 7x7 cm posts, guard rails and a ladder on the front, slatted
// bases, two drawers with scooped handles under the lower bunk and two thick striped
// mattresses. Origin: bottom centre; the long front (ladder side) faces +Z, the ladder is
// at the -X end. bunk_bedding is placed with the same transform.
#include "model.h"

namespace {
using namespace showcase;

// ---- tileable value noise (separate periods along both axes) -----------------------------
float lat(int x, int y, int px, int py, uint32_t seed) {
    x = ((x % px) + px) % px;
    y = ((y % py) + py) % py;
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xffffu) / 65535.0f;
}
float tn(float x, float y, int px, int py, uint32_t seed) {
    int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    float fx = x - float(x0), fy = y - float(y0);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = lat(x0, y0, px, py, seed), b = lat(x0 + 1, y0, px, py, seed);
    float c = lat(x0, y0 + 1, px, py, seed), d = lat(x0 + 1, y0 + 1, px, py, seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
float tf(float u, float v, int cu, int cv, uint32_t seed, int oct) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int o = 0; o < oct; ++o) {
        int f = 1 << o;
        s += amp * tn(u * float(cu * f), v * float(cv * f), cu * f, cv * f, seed + uint32_t(o) * 17u);
        norm += amp;
        amp *= 0.5f;
    }
    return s / norm;
}
float hash01w(int i) { return lat(i, 3, 1 << 20, 1 << 20, 777); }
float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// ---- stained, lacquered solid wood. u runs along the grain, v across it --------------------
// Layout of the tile: v < 0.17 is the END-GRAIN band (cut ends of beams: darker, thirstier,
// rougher); v >= 0.2 is the long-grain face. grainUV() maps the parts accordingly.
float woodRing(float u, float v) {
    // flat-sawn figure: wide, soft growth rings that wander (cathedral arches), not pinstripes
    float warp = tf(u, v, 2, 4, 701, 3);
    float ph = v * 13.0f + warp * 2.1f + 0.35f * tf(u, v, 3, 20, 702, 2);
    float s = 0.5f + 0.5f * std::sin(ph * 6.2831853f);
    return s * s * (0.6f + 0.4f * s);
}
vec4 endGrainAlbedo(float u, float v) {
    float ph = v * 170.0f + 2.5f * tf(u, v, 4, 4, 711, 2);
    float s = 0.5f + 0.5f * std::sin(ph * 6.2831853f / 3.0f);
    float pores = tf(u, v, 40, 40, 712, 2);
    vec3 a = srgb(112, 62, 32), b = srgb(78, 40, 20);
    vec3 c = a * (1 - s) + b * s;
    c = c * (0.85f + 0.3f * pores);
    return vec4(c.x, c.y, c.z, 0.62f + 0.12f * pores);
}
// Edge-glued boards: lamellae ~6-8 cm wide, each with its own tone, with a hair-thin glue line.
float lamella(float v, float& seam) {
    const int N = 9;
    float f = clampf((v - 0.2f) / 0.8f, 0.0f, 0.9999f) * float(N);
    int i = int(std::floor(f));
    float fr = f - float(i);
    seam = std::exp(-std::pow(std::min(fr, 1.0f - fr) / 0.012f, 2.0f));
    return hash01w(i);
}
vec4 woodAlbedo(float u, float v) {
    if (v < 0.17f) return endGrainAlbedo(u, v);
    float seam;
    float lam = lamella(v, seam);
    float ring = woodRing(u, v);
    float streak = tf(u, v, 5, 70, 703, 3);
    float pores = tf(u, v, 14, 200, 704, 2);
    float cloud = tf(u, v, 3, 3, 705, 3);
    vec3 light = srgb(166, 98, 52), dark = srgb(114, 60, 31);
    float k = clampf(0.30f + 0.26f * ring + 0.14f * (streak - 0.5f) + 0.55f * (cloud - 0.5f) + 0.30f * (lam - 0.5f), 0.0f, 1.0f);
    vec3 c = light * (1 - k) + dark * k;
    c = c * (0.95f + 0.10f * pores) * (1.0f - 0.10f * seam);
    // a few knots
    float kn = 0;
    const float kx[3] = {0.23f, 0.71f, 0.52f}, ky[3] = {0.45f, 0.72f, 0.33f};
    for (int i = 0; i < 3; ++i) {
        float du = (u - kx[i]) / 0.05f, dv = (v - ky[i]) / 0.012f;
        float d = du * du + dv * dv;
        kn += std::exp(-d * 0.7f);
    }
    c = c * (1.0f - 0.30f * clampf(kn, 0.0f, 1.0f));
    // hairline scratches in the lacquer (along the grain): a little lighter and duller
    float sc = tn(u * 5.0f, v * 520.0f, 5, 520, 710);
    float scratch = sstep(0.92f, 0.99f, sc) * sstep(0.35f, 0.7f, tf(u, v, 3, 3, 713, 2));
    c = c * (1.0f + 0.12f * scratch);
    // satin lacquer: roughness drifts slowly (rubbed areas), not along every grain line
    float rough = 0.34f + 0.06f * (streak - 0.5f) + 0.04f * ring + 0.03f * pores + 0.14f * (cloud - 0.5f) + 0.18f * scratch + 0.03f * seam;
    return vec4(c.x, c.y, c.z, clampf(rough, 0.2f, 0.7f));
}
float woodHeight(float u, float v) {
    if (v < 0.17f) {
        float ph = v * 170.0f + 2.5f * tf(u, v, 4, 4, 711, 2);
        return 0.5f + 0.15f * std::sin(ph * 6.2831853f / 3.0f) + 0.35f * (tf(u, v, 40, 40, 712, 2) - 0.5f);
    }
    float seam;
    lamella(v, seam);
    float ring = woodRing(u, v);
    float pores = tf(u, v, 14, 200, 704, 2);
    return 0.5f + 0.10f * ring + 0.22f * (pores - 0.5f) - 0.10f * seam;
}

// ---- mattress cover: woven ticking with stripes and quilted puffs, 0.96 m tile -------------
// u runs along the bed length: eight 12 cm stripe groups per tile.
float stripeMask(float pos, float a, float b, float edge) { return sstep(a, a + edge, pos) * (1.0f - sstep(b, b + edge, pos)); }
vec4 tickAlbedo(float u, float v) {
    float pos = u * 8.0f - std::floor(u * 8.0f);
    float pv = v * 8.0f - std::floor(v * 8.0f);
    float weave = 0.93f + 0.07f * tn(u * 320.0f, v * 320.0f, 320, 320, 801) + 0.015f * std::sin(u * 3.1415f * 320.0f) * std::sin(v * 3.1415f * 320.0f);
    vec3 base = srgb(214, 208, 198);
    vec3 taupe = srgb(139, 124, 108);
    vec3 pale = srgb(176, 164, 150);
    float wide = stripeMask(pos, 0.08f, 0.30f, 0.012f);
    float thin1 = stripeMask(pos, 0.44f, 0.475f, 0.008f);
    float thin2 = stripeMask(pos, 0.545f, 0.58f, 0.008f);
    vec3 c = base;
    c = c * (1 - thin1) + pale * thin1;
    c = c * (1 - thin2) + pale * thin2;
    c = c * (1 - wide) + taupe * wide;
    // quilting seams between the puffs
    float seam = std::exp(-std::pow(std::min(pos, 1.0f - pos) / 0.025f, 2.0f)) * 0.5f;
    seam += std::exp(-std::pow(std::min(pv, 1.0f - pv) / 0.04f, 2.0f)) * 0.5f;
    float soil = tf(u, v, 4, 4, 802, 3);
    c = c * (0.93f + 0.1f * soil) * (1.0f - 0.22f * clampf(seam, 0.0f, 1.0f)) * weave;
    return vec4(c.x, c.y, c.z, 0.88f);
}
float tickHeight(float u, float v) {
    float pos = u * 8.0f - std::floor(u * 8.0f);
    float pv = v * 8.0f - std::floor(v * 8.0f);
    float a = std::sin(3.1415927f * pos), b = std::sin(3.1415927f * pv);
    float puff = std::sqrt(std::max(a * b, 0.0f));
    float weave = 0.5f + 0.5f * std::sin(u * 6.2831853f * 320.0f) * std::sin(v * 6.2831853f * 320.0f);
    return 0.5f * puff + 0.012f * weave;
}

// ---- geometry helpers ----------------------------------------------------------------------
// Re-maps UVs of the vertices from `from` on so that texture u runs along the grain axis `g`
// (0=x,1=y,2=z), v across it; end faces go to the end-grain band of the texture. Coordinates
// are taken relative to the part so that every part shows a different slice of the grain
// (`off`), and the long-grain v never reaches the end-grain band.
void grainUV(MeshBuilder& b, size_t from, int g, float off) {
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (size_t i = from; i < b.vertices.size(); ++i) {
        const auto& v = b.vertices[i];
        float p[3] = {v.px, v.py, v.pz};
        for (int k = 0; k < 3; ++k) {
            mn[k] = std::min(mn[k], p[k]);
            mx[k] = std::max(mx[k], p[k]);
        }
    }
    const float vOff = 0.13f + 0.09f * (off * 3.0f - std::floor(off * 3.0f));   // metres
    for (size_t i = from; i < b.vertices.size(); ++i) {
        auto& v = b.vertices[i];
        float p[3] = {v.px - mn[0], v.py - mn[1], v.pz - mn[2]};
        float n[3] = {std::fabs(v.nx), std::fabs(v.ny), std::fabs(v.nz)};
        int a = n[0] >= n[1] && n[0] >= n[2] ? 0 : (n[1] >= n[2] ? 1 : 2);
        if (a != g) {
            v.u = p[g] + off;
            v.v = p[3 - a - g] + vOff;
        } else {
            int o = (g + 1) % 3, q = (g + 2) % 3;
            float sz = std::max(mx[q] - mn[q], 1e-4f);
            v.u = p[o] + off;
            v.v = 0.004f + 0.075f * (p[q] / sz);
        }
    }
}
struct Parts {
    MeshBuilder wood, worn, raw, tick, steel;
    float seed = 0.0f;
    void beam(MeshBuilder& dst, vec3 mn, vec3 mx, float r, int seg, int grain) {
        MeshBuilder t;
        t.roundedBox(mn, mx, r, seg);
        seed += 0.173f;
        grainUV(t, 0, grain, seed - std::floor(seed));
        dst.append(t);
    }
    void w(vec3 mn, vec3 mx, int grain, float r = 0.004f, int seg = 2) { beam(wood, mn, mx, r, seg, grain); }
    void hw(vec3 mn, vec3 mx, int grain, float r = 0.004f, int seg = 2) { beam(worn, mn, mx, r, seg, grain); }
    void r(vec3 mn, vec3 mx, int grain, float r = 0.002f, int seg = 1) { beam(raw, mn, mx, r, seg, grain); }
};

// Orients a +Y built shape so that +Y points along axis (0=x,1=y,2=z) * sign, then moves it to c.
void placeOnFace(MeshBuilder& dst, const MeshBuilder& shape, vec3 c, int axis, float sign) {
    MeshBuilder t = shape;
    if (axis == 0) t.transform(rotZ(sign > 0 ? -90.0f : 90.0f));
    else if (axis == 2) t.transform(rotX(sign > 0 ? 90.0f : -90.0f));
    else if (sign < 0) t.transform(rotX(180.0f));
    t.transform(translate(c));
    dst.append(t);
}
// Wooden screw cover plug (domed, 1.2 cm) sitting on a face; centre c is on the face.
void plug(MeshBuilder& dst, vec3 c, int axis, float sign) {
    MeshBuilder s;
    s.lathe({0, -0.0012f, 0}, {{0.0f, 0.0f}, {0.0062f, 0.0f}, {0.0062f, 0.0014f}, {0.0052f, 0.0026f}, {0.0030f, 0.0033f}, {0.0f, 0.0035f}}, 14, false, false);
    placeOnFace(dst, s, c, axis, sign);
}
// Pan-head screw (steel), 9 mm head with a cross recess suggested by a darker disc is skipped.
void screw(MeshBuilder& dst, vec3 c, int axis, float sign) {
    MeshBuilder s;
    s.lathe({0, -0.001f, 0}, {{0.0f, 0.0f}, {0.0048f, 0.0f}, {0.0048f, 0.0012f}, {0.0040f, 0.0024f}, {0.0020f, 0.0030f}, {0.0f, 0.0030f}}, 8, false, false);
    placeOnFace(dst, s, c, axis, sign);
}

// Outline (x, y) of a drawer front with a scooped handle in the top edge, inset by `in` all
// round (corners rounded with radius `rc`).
std::vector<vec2> drawerOutline(float x0, float x1, float fy0, float fh, float in, float rc) {
    std::vector<vec2> poly;
    const float hw = 0.095f, dep = 0.034f;
    float R = (hw * hw + dep * dep) / (2 * dep), cx = 0.5f * (x0 + x1);
    float cyc = fy0 + fh - dep + R, top = fy0 + fh;
    float xa = x0 + in, xb = x1 - in, ya = fy0 + in, yb = top - in;
    auto corner = [&](float cxp, float cyp, float a0deg) {
        for (int k = 0; k <= 3; ++k) {
            float a = (a0deg + 90.0f * float(k) / 3.0f) * kDegToRad;
            poly.push_back({cxp + rc * std::cos(a), cyp + rc * std::sin(a)});
        }
    };
    corner(xa + rc, ya + rc, 180.0f);   // bottom left
    corner(xb - rc, ya + rc, 270.0f);   // bottom right
    corner(xb - rc, yb - rc, 0.0f);     // top right
    float Rr = R + in, dy = cyc - yb;
    float xs = std::sqrt(std::max(Rr * Rr - dy * dy, 0.0f));
    float a1 = std::asin(clampf(xs / Rr, 0.0f, 1.0f));
    const int na = 18;
    for (int i = 0; i <= na; ++i) {
        float a = a1 - 2 * a1 * float(i) / float(na);
        poly.push_back({cx + Rr * std::sin(a), cyc - Rr * std::cos(a)});
    }
    corner(xa + rc, yb - rc, 90.0f);    // top left
    return poly;
}

// Panel in the XY plane (x, y polygon), thickness t along +Z starting at z0, wood grain along x.
void panelXY(MeshBuilder& dst, const std::vector<vec2>& polyXY, float z0, float t, float off) {
    std::vector<vec2> p;
    for (const vec2& q : polyXY) p.push_back(vec2(q.x, -q.y));
    MeshBuilder tmp;
    tmp.extrude(p, 0.0f, t);
    tmp.transform(translate({0, 0, z0}) * rotX(90.0f));
    grainUV(tmp, 0, 0, off);
    dst.append(tmp);
}
// Rounded front edge of a panel: a tube following the (inset) outline at depth z.
void edgeLip(MeshBuilder& dst, const std::vector<vec2>& polyXY, float z, float r, float off) {
    std::vector<vec3> path;
    for (const vec2& q : polyXY) path.push_back({q.x, q.y, z});
    path.push_back(path.front());
    MeshBuilder tmp;
    tmp.tube(path, r, 8, false);
    // texture: u along the path (grain), v around, inside the long-grain range
    for (auto& v : tmp.vertices) {
        float along = v.v, around = v.u;
        v.u = along + off;
        v.v = 0.15f + around;
    }
    dst.append(tmp);
}
}  // namespace

D3_MODEL(bunk_bed, "Stained solid wood bunk bed with ladder, drawers and mattresses", 2.04f, 1.70f, 0.94f) {
    using namespace showcase;

    Material wm;
    wm.name = "bunk_bed/wood";
    wm.albedo = vec3(1.0f);
    wm.albedoTexture = m.texture("bunk_bed/wood", woodAlbedo, woodHeight, 0.07f);
    wm.normalTexture = wm.albedoTexture;
    wm.uvScaleU = 1.0f / 0.6f;
    wm.uvScaleV = 1.0f / 0.6f;
    uint32_t woodMat = m.material(wm);

    Material hm = wm;  // ladder and hand-worn parts: the lacquer is rubbed lighter
    hm.name = "bunk_bed/wood_hand";
    hm.albedo = vec3(1.16f, 1.2f, 1.28f);
    uint32_t wornMat = m.material(hm);

    Material rm = wm;  // unfinished inside of the drawers and screw plugs: same grain, much lighter
    rm.name = "bunk_bed/raw";
    rm.albedo = vec3(1.45f, 1.5f, 1.6f);
    uint32_t rawMat = m.material(rm);

    Material sm;       // zinc-plated screws and ladder plates
    sm.name = "bunk_bed/steel";
    sm.albedo = vec3(0.55f, 0.56f, 0.57f);
    sm.metallic = 1.0f;
    sm.roughness = 0.38f;
    uint32_t steelMat = m.material(sm);

    Material tm;
    tm.name = "bunk_bed/tick";
    tm.albedo = vec3(1.0f);
    tm.albedoTexture = m.texture("bunk_bed/tick", tickAlbedo, tickHeight, 0.35f);
    tm.normalTexture = tm.albedoTexture;
    tm.uvScaleU = 1.0f / 0.96f;
    tm.uvScaleV = 1.0f / 0.96f;
    uint32_t tickMat = m.material(tm);

    Material tg;       // woven care label
    tg.name = "bunk_bed/label";
    tg.albedo = srgb(206, 202, 192);
    tg.roughness = 0.9f;
    tg.pattern = Pattern::Fabric;
    tg.patternScale = 160.0f;
    tg.tint = srgb(150, 146, 136);
    tg.variation = 0.25f;
    uint32_t labelMat = m.material(tg);

    Parts P;
    const float X = 0.95f;          // inner face of the end posts
    const float Zo = 0.47f;         // outer plane of the long sides
    const float bt = 0.035f;        // side board thickness
    const float Zi = Zo - bt;       // inner face of the side boards

    // ---- posts, 7 x 7 cm, full height 1.70 m ----
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        float x0 = sx > 0 ? X : -X - 0.07f, z0 = sz > 0 ? Zo - 0.07f : -Zo;
        P.w({x0, 0.0f, z0}, {x0 + 0.07f, 1.70f, z0 + 0.07f}, 1, 0.009f, 3);
    }

    // ---- side and end boards, ledgers and slats for both bunks ----
    const float lowY0 = 0.28f, lowY1 = 0.44f;     // lower bunk board
    const float upY0 = 1.06f, upY1 = 1.24f;       // upper bunk board
    const float levels[2][2] = {{lowY0, lowY1}, {upY0, upY1}};
    const float slatTop[2] = {0.385f, 1.165f};
    for (int L = 0; L < 2; ++L) {
        float y0 = levels[L][0], y1 = levels[L][1];
        P.w({-X, y0, Zi}, {X, y1, Zo}, 0, 0.004f, 2);              // front board
        P.w({-X, y0, -Zo}, {X, y1, -Zi}, 0, 0.004f, 2);            // back board
        P.w({X - 0.03f, y0, -Zi}, {X, y1, Zi}, 2, 0.004f, 2);      // end boards
        P.w({-X, y0, -Zi}, {-X + 0.03f, y1, Zi}, 2, 0.004f, 2);
        // ledgers carrying the slats
        float ly0 = slatTop[L] - 0.020f - 0.030f, ly1 = slatTop[L] - 0.020f;
        P.w({-X + 0.03f, ly0, Zi - 0.03f}, {X - 0.03f, ly1, Zi}, 0, 0.002f, 1);
        P.w({-X + 0.03f, ly0, -Zi}, {X - 0.03f, ly1, -Zi + 0.03f}, 0, 0.002f, 1);
        // screws through the ledgers into the boards (seen from below the upper bunk)
        for (int k = 0; k < 9; ++k) {
            float x = -0.80f + 0.20f * float(k) + m.rng.range(-0.012f, 0.012f);
            float y = 0.5f * (ly0 + ly1) + m.rng.range(-0.002f, 0.002f);
            screw(P.steel, {x, y, Zi - 0.03f}, 2, -1.0f);
            screw(P.steel, {x + 0.07f, y, -Zi + 0.03f}, 2, 1.0f);
        }
        // slats, loosely laid: tiny differences in spacing and a hair of skew
        const int n = 13;
        const float span = 2 * (X - 0.03f);
        for (int s = 0; s < n; ++s) {
            float cx = -(X - 0.03f) + 0.05f + (span - 0.10f) * float(s) / float(n - 1) + m.rng.range(-0.0035f, 0.0035f);
            float sk = m.rng.range(-0.0015f, 0.0015f);
            MeshBuilder t;
            t.roundedBox({cx - 0.03f, slatTop[L] - 0.020f, -Zi + 0.002f}, {cx + 0.03f, slatTop[L], Zi - 0.002f}, 0.002f, 1);
            grainUV(t, 0, 2, 0.17f * float(s));
            t.transform(translate({0, 0, 0}) * rotateY(sk * 2.0f));
            P.wood.append(t);
        }
    }

    // ---- guard rails of the upper bunk ----
    const float ladderX0 = -0.615f, ladderX1 = -0.665f;
    const float rails[2][2] = {{1.40f, 1.47f}, {1.555f, 1.635f}};
    for (const auto& r : rails) {
        P.w({ladderX0, r[0], Zi - 0.002f}, {X, r[1], Zo - 0.005f}, 0, 0.004f, 2);       // front, open at the ladder
        P.w({-X, r[0], -Zo + 0.005f}, {X, r[1], -Zi + 0.002f}, 0, 0.004f, 2);           // back
        P.w({X - 0.03f, r[0], -Zi + 0.05f}, {X, r[1], Zi - 0.05f}, 2, 0.004f, 2);        // far end
        P.w({-X, r[0], -Zi + 0.05f}, {-X + 0.03f, r[1], Zi - 0.05f}, 2, 0.004f, 2);      // ladder end
    }
    // ladder-side post that ends the front rails
    P.hw({ladderX1, upY1, Zi - 0.004f}, {ladderX0, 1.635f, Zo - 0.004f}, 1, 0.005f, 2);
    // lower bunk end rails at the far end
    for (int k = 0; k < 2; ++k) {
        float y = k ? 0.90f : 0.66f;
        P.w({X - 0.03f, y, -Zi + 0.05f}, {X, y + 0.075f, Zi - 0.05f}, 2, 0.004f, 2);
    }

    // ---- ladder: free stile, rungs reaching to the corner post, hooked over the upper board ----
    P.hw({ladderX1, lowY0, Zo}, {ladderX0, 1.305f, Zo + 0.026f}, 1, 0.005f, 2);
    const float stileX = 0.5f * (ladderX0 + ladderX1), stileZ = Zo + 0.026f;
    for (int k = 0; k < 4; ++k) {
        float y = 0.50f + 0.22f * float(k);
        P.hw({-X, y - 0.027f, Zo}, {ladderX1, y + 0.027f, Zo + 0.024f}, 0, 0.004f, 2);
        plug(P.raw, {stileX, y, stileZ}, 2, 1.0f);
    }
    // steel plates hold the stile to the bunk boards
    for (int k = 0; k < 2; ++k) {
        float yc = k ? 1.10f : 0.36f;
        MeshBuilder pl;
        pl.roundedBox({stileX - 0.016f, yc - 0.035f, stileZ}, {stileX + 0.016f, yc + 0.035f, stileZ + 0.0025f}, 0.0008f, 1);
        P.steel.append(pl);
        screw(P.steel, {stileX, yc - 0.022f, stileZ + 0.0025f}, 2, 1.0f);
        screw(P.steel, {stileX, yc + 0.022f, stileZ + 0.0025f}, 2, 1.0f);
    }

    // ---- screw cover plugs on the outer faces of the corner posts (rail and board joints) ----
    {
        const float jointY[4][2] = {{0.33f, 0.39f}, {1.11f, 1.17f}, {1.435f, 1.435f}, {1.595f, 1.595f}};
        for (int i = 0; i < 4; ++i) {
            float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
            float xf = sx * (X + 0.07f), zc = sz * (Zo - 0.035f);
            for (int j = 0; j < 4; ++j) {
                int cnt = j < 2 ? 2 : 1;
                for (int c = 0; c < cnt; ++c) plug(P.raw, {xf, jointY[j][c] + m.rng.range(-0.002f, 0.002f), zc + m.rng.range(-0.002f, 0.002f)}, 0, sx);
            }
        }
        // lower end rails at the far end bolt through the posts as well
        for (int sz = -1; sz <= 1; sz += 2)
            for (int k = 0; k < 2; ++k) plug(P.raw, {X + 0.07f, (k ? 0.90f : 0.66f) + 0.0375f, float(sz) * (Zo - 0.035f)}, 0, 1.0f);
    }

    // ---- under-bunk frame and drawers ----
    P.w({-X, 0.045f, -Zo}, {X, 0.20f, -Zi}, 0, 0.004f, 2);                      // rear rail at the floor
    P.w({X - 0.03f, 0.045f, -Zi}, {X, 0.20f, Zi}, 2, 0.004f, 2);                // end rails at the floor
    P.w({-X, 0.045f, -Zi}, {-X + 0.03f, 0.20f, Zi}, 2, 0.004f, 2);
    P.w({-0.012f, 0.04f, -Zi}, {0.012f, lowY0 + 0.002f, Zi - 0.04f}, 2, 0.002f, 1);  // divider
    for (int d = 0; d < 2; ++d) {
        float sx = d ? 1.0f : -1.0f;
        float pull = d ? 0.09f : 0.003f;                      // the right drawer is pulled out a bit, the left sits slightly proud
        float x0 = sx > 0 ? 0.016f : -0.936f, x1 = sx > 0 ? 0.936f : -0.016f;
        const float zf = 0.462f + pull;                       // inner side of the front panel
        const float fy0 = 0.045f + (d ? 0.002f : 0.0f), fh = 0.215f;
        const float lr = 0.004f, tt = 0.022f;
        // front panel with a scooped handle in the middle of its top edge; edges rounded with a lip
        std::vector<vec2> poly = drawerOutline(x0, x1, fy0, fh, lr, 0.010f);
        panelXY(P.wood, poly, zf, tt - lr, 0.31f + 0.2f * float(d));
        edgeLip(P.wood, poly, zf + tt - lr, lr, 0.31f + 0.2f * float(d));
        // box behind the front: sides, back, floor
        float zb = -0.30f + pull;
        P.r({x0 + 0.01f, 0.058f, zb}, {x1 - 0.01f, 0.070f, zf}, 0, 0.002f, 1);                       // floor
        P.r({x0 + 0.01f, 0.058f, zb}, {x0 + 0.025f, 0.235f, zf}, 2, 0.002f, 1);                      // sides
        P.r({x1 - 0.025f, 0.058f, zb}, {x1 - 0.01f, 0.235f, zf}, 2, 0.002f, 1);
        P.r({x0 + 0.025f, 0.058f, zb}, {x1 - 0.025f, 0.235f, zb + 0.015f}, 0, 0.002f, 1);            // back
        // two screws through the front into the box sides (visible on the pulled drawer)
        screw(P.steel, {x0 + 0.017f, fy0 + 0.17f, zf}, 2, -1.0f);
        screw(P.steel, {x1 - 0.017f, fy0 + 0.17f, zf}, 2, -1.0f);
    }

    // ---- mattresses: 86 x 184 x 14 cm, quilted striped cover with piping, handle and label ----
    for (int L = 0; L < 2; ++L) {
        float y0 = slatTop[L];
        MeshBuilder t;
        t.roundedBox({-0.92f, y0, -0.431f}, {0.92f, y0 + 0.14f, 0.431f}, 0.036f, 4);
        // UVs continuous over the rounded rim (no seam of the quilting crossing it): the stripes
        // depend on u only, so the side bands simply continue the top mapping along x
        for (auto& v : t.vertices) {
            v.u = v.px + 0.27f * float(L);
            v.v = v.pz + (v.py - y0 - 0.07f) * 0.5f;
        }
        P.tick.append(t);
        // piping along the seams between top/bottom panel and the side band
        const float cr = 0.036f, inset = cr * (1.0f - 0.7071f);
        for (int side = 0; side < 2; ++side) {
            float yy = side ? y0 + inset : y0 + 0.14f - inset;
            std::vector<vec3> loop;
            auto cornerPts = [&](float cx, float cz, float a0) {
                for (int k = 0; k <= 4; ++k) {
                    float a = (a0 + 90.0f * float(k) / 4.0f) * kDegToRad;
                    loop.push_back({cx + (cr - inset) * std::cos(a), yy, cz + (cr - inset) * std::sin(a)});
                }
            };
            cornerPts(0.92f - cr, 0.431f - cr, 0.0f);
            cornerPts(-0.92f + cr, 0.431f - cr, 90.0f);
            cornerPts(-0.92f + cr, -0.431f + cr, 180.0f);
            cornerPts(0.92f - cr, -0.431f + cr, 270.0f);
            loop.push_back(loop.front());
            MeshBuilder pt;
            pt.tube(loop, 0.0036f, 6, false);
            // the piping is cut from the pale plain part of the ticking (between two stripes)
            for (auto& v : pt.vertices) { v.u = 0.0f + 0.006f * std::floor(v.u * 40.0f) * 0.0f + 0.075f; v.v = 0.05f; }
            P.tick.append(pt);
        }
        // fabric carry handle and woven care label on the far end face of the upper mattress
        // (the long front side is covered by the sheet and the board)
        if (L == 1) {
            std::vector<vec3> h;
            for (int k = 0; k <= 10; ++k) {
                float a = kPi * float(k) / 10.0f;
                h.push_back({0.92f + 0.026f * std::sin(a), y0 + 0.100f, -0.07f * std::cos(a)});
            }
            MeshBuilder ht;
            ht.tube(h, 0.0055f, 6, true);
            for (auto& v : ht.vertices) { v.u = 0.075f; v.v = 0.05f; }
            P.tick.append(ht);
            MeshBuilder lb;
            lb.roundedBox({0.92f - 0.002f, y0 + 0.085f, 0.20f}, {0.92f + 0.0018f, y0 + 0.128f, 0.248f}, 0.0008f, 1);
            m.b.append(lb);
            m.emit(labelMat);
        }
    }

    m.b.append(P.wood);
    m.emit(woodMat);
    m.b.append(P.worn);
    m.emit(wornMat);
    m.b.append(P.raw);
    m.emit(rawMat);
    m.b.append(P.steel);
    m.emit(steelMat);
    m.b.append(P.tick);
    m.emit(tickMat);
}
