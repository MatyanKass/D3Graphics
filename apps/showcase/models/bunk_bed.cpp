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
float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// ---- stained, lacquered solid wood. u runs along the grain, v across it --------------------
float woodRing(float u, float v) {
    float warp = tf(u, v, 2, 5, 701, 3);
    float ph = v * 30.0f + warp * 1.3f + 0.5f * tf(u, v, 3, 30, 702, 2);
    float s = 0.5f + 0.5f * std::sin(ph * 6.2831853f);
    return s * s * (0.6f + 0.4f * s);
}
vec4 woodAlbedo(float u, float v) {
    float ring = woodRing(u, v);
    float streak = tf(u, v, 6, 150, 703, 3);
    float pores = tf(u, v, 14, 260, 704, 2);
    float cloud = tf(u, v, 3, 3, 705, 3);
    vec3 light = srgb(178, 102, 50), dark = srgb(114, 58, 26);
    float k = clampf(0.25f + 0.42f * ring + 0.30f * (streak - 0.5f) + 0.40f * (cloud - 0.5f), 0.0f, 1.0f);
    vec3 c = light * (1 - k) + dark * k;
    c = c * (0.92f + 0.16f * pores);
    // a few knots
    float kn = 0;
    const float kx[3] = {0.23f, 0.71f, 0.52f}, ky[3] = {0.35f, 0.62f, 0.12f};
    for (int i = 0; i < 3; ++i) {
        float du = (u - kx[i]) / 0.05f, dv = (v - ky[i]) / 0.012f;
        float d = du * du + dv * dv;
        kn += std::exp(-d * 0.7f);
    }
    c = c * (1.0f - 0.38f * clampf(kn, 0.0f, 1.0f));
    float rough = 0.30f + 0.10f * (streak - 0.5f) + 0.07f * ring + 0.05f * pores;
    return vec4(c.x, c.y, c.z, rough);
}
float woodHeight(float u, float v) {
    float ring = woodRing(u, v);
    float pores = tf(u, v, 14, 260, 704, 2);
    return 0.5f + 0.18f * ring + 0.30f * (pores - 0.5f);
}

// ---- mattress cover: woven ticking with stripes and quilted puffs, 0.96 m tile -------------
// u runs along the bed length: eight 12 cm stripe groups per tile.
float stripeMask(float pos, float a, float b, float edge) { return sstep(a, a + edge, pos) * (1.0f - sstep(b, b + edge, pos)); }
vec4 tickAlbedo(float u, float v) {
    float pos = u * 8.0f - std::floor(u * 8.0f);
    float pv = v * 8.0f - std::floor(v * 8.0f);
    float weave = 0.93f + 0.07f * tn(u * 320.0f, v * 320.0f, 320, 320, 801) + 0.04f * std::sin(u * 3.1415f * 320.0f) * std::sin(v * 3.1415f * 320.0f);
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
    return 0.5f * puff + 0.03f * weave;
}

// ---- geometry helpers ----------------------------------------------------------------------
// Re-maps UVs (metres) so that u runs along the grain axis `g` (0=x,1=y,2=z); `off` shifts the
// pattern so that parts do not repeat each other.
void grainUV(MeshBuilder& b, size_t from, int g, float off) {
    for (size_t i = from; i < b.vertices.size(); ++i) {
        auto& v = b.vertices[i];
        float p[3] = {v.px, v.py, v.pz};
        float n[3] = {std::fabs(v.nx), std::fabs(v.ny), std::fabs(v.nz)};
        int a = n[0] >= n[1] && n[0] >= n[2] ? 0 : (n[1] >= n[2] ? 1 : 2);
        if (a != g) {
            v.u = p[g] + off;
            v.v = p[3 - a - g] + off * 0.37f;
        } else {
            v.u = p[(g + 1) % 3] + off;
            v.v = p[(g + 2) % 3] + off * 0.37f;
        }
    }
}
struct Parts {
    MeshBuilder wood, raw, tick;
    float seed = 0.0f;
    void beam(MeshBuilder& dst, vec3 mn, vec3 mx, float r, int seg, int grain) {
        MeshBuilder t;
        t.roundedBox(mn, mx, r, seg);
        seed += 0.173f;
        grainUV(t, 0, grain, seed - std::floor(seed));
        dst.append(t);
    }
    void w(vec3 mn, vec3 mx, int grain, float r = 0.004f, int seg = 2) { beam(wood, mn, mx, r, seg, grain); }
    void r(vec3 mn, vec3 mx, int grain, float r = 0.002f, int seg = 1) { beam(raw, mn, mx, r, seg, grain); }
};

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
}  // namespace

D3_MODEL(bunk_bed, "Stained solid wood bunk bed with ladder, drawers and mattresses", 2.04f, 1.70f, 0.94f) {
    using namespace showcase;

    Material wm;
    wm.name = "bunk_bed/wood";
    wm.albedo = vec3(1.0f);
    wm.albedoTexture = m.texture("bunk_bed/wood", woodAlbedo, woodHeight, 0.10f);
    wm.normalTexture = wm.albedoTexture;
    wm.uvScaleU = 1.0f / 0.6f;
    wm.uvScaleV = 1.0f / 0.6f;
    uint32_t woodMat = m.material(wm);

    Material rm = wm;  // unfinished inside of the drawers: same grain, much lighter
    rm.name = "bunk_bed/raw";
    rm.albedo = vec3(1.45f, 1.5f, 1.6f);
    uint32_t rawMat = m.material(rm);

    Material tm;
    tm.name = "bunk_bed/tick";
    tm.albedo = vec3(1.0f);
    tm.albedoTexture = m.texture("bunk_bed/tick", tickAlbedo, tickHeight, 0.35f);
    tm.normalTexture = tm.albedoTexture;
    tm.uvScaleU = 1.0f / 0.96f;
    tm.uvScaleV = 1.0f / 0.96f;
    uint32_t tickMat = m.material(tm);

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
        // slats
        const int n = 13;
        const float span = 2 * (X - 0.03f);
        for (int s = 0; s < n; ++s) {
            float cx = -(X - 0.03f) + 0.05f + (span - 0.10f) * float(s) / float(n - 1);
            P.w({cx - 0.03f, slatTop[L] - 0.020f, -Zi + 0.002f}, {cx + 0.03f, slatTop[L], Zi - 0.002f}, 2, 0.002f, 1);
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
    P.w({ladderX1, upY1, Zi - 0.004f}, {ladderX0, 1.635f, Zo - 0.004f}, 1, 0.005f, 2);
    // lower bunk end rails at the far end
    for (int k = 0; k < 2; ++k) {
        float y = k ? 0.90f : 0.66f;
        P.w({X - 0.03f, y, -Zi + 0.05f}, {X, y + 0.075f, Zi - 0.05f}, 2, 0.004f, 2);
    }

    // ---- ladder: free stile, rungs reaching to the corner post, hooked over the upper board ----
    P.w({ladderX1, lowY0, Zo}, {ladderX0, 1.305f, Zo + 0.026f}, 1, 0.005f, 2);
    for (int k = 0; k < 4; ++k) {
        float y = 0.50f + 0.22f * float(k);
        P.w({-X, y - 0.027f, Zo}, {ladderX1, y + 0.027f, Zo + 0.024f}, 0, 0.004f, 2);
    }

    // ---- under-bunk frame and drawers ----
    P.w({-X, 0.045f, -Zo}, {X, 0.20f, -Zi}, 0, 0.004f, 2);                      // rear rail at the floor
    P.w({X - 0.03f, 0.045f, -Zi}, {X, 0.20f, Zi}, 2, 0.004f, 2);                // end rails at the floor
    P.w({-X, 0.045f, -Zi}, {-X + 0.03f, 0.20f, Zi}, 2, 0.004f, 2);
    P.w({-0.012f, 0.04f, -Zi}, {0.012f, lowY0 + 0.002f, Zi - 0.04f}, 2, 0.002f, 1);  // divider
    for (int d = 0; d < 2; ++d) {
        float sx = d ? 1.0f : -1.0f;
        float pull = d ? 0.09f : 0.0f;                       // the right drawer is pulled out a bit
        float x0 = sx > 0 ? 0.014f : -0.936f, x1 = sx > 0 ? 0.936f : -0.014f;
        const float zf = 0.462f + pull;                       // inner side of the front panel
        const float fy0 = 0.045f, fh = 0.215f;
        // front panel with a scooped handle in the middle of its top edge
        std::vector<vec2> poly;
        float cx = 0.5f * (x0 + x1), hw = 0.095f, dep = 0.034f;
        float R = (hw * hw + dep * dep) / (2 * dep), cyc = fy0 + fh - dep + R;
        float a0 = std::asin(hw / R);
        poly.push_back({x0, fy0});
        poly.push_back({x1, fy0});
        poly.push_back({x1, fy0 + fh});
        const int na = 16;
        for (int i = 0; i <= na; ++i) {
            float a = a0 - 2 * a0 * float(i) / float(na);
            poly.push_back({cx + R * std::sin(a), cyc - R * std::cos(a)});
        }
        poly.push_back({x0, fy0 + fh});
        panelXY(P.wood, poly, zf, 0.022f, 0.31f + 0.2f * float(d));
        // box behind the front: sides, back, floor
        float zb = -0.30f + pull;
        P.r({x0 + 0.01f, 0.058f, zb}, {x1 - 0.01f, 0.070f, zf}, 0, 0.002f, 1);                       // floor
        P.r({x0 + 0.01f, 0.058f, zb}, {x0 + 0.025f, 0.235f, zf}, 2, 0.002f, 1);                      // sides
        P.r({x1 - 0.025f, 0.058f, zb}, {x1 - 0.01f, 0.235f, zf}, 2, 0.002f, 1);
        P.r({x0 + 0.025f, 0.058f, zb}, {x1 - 0.025f, 0.235f, zb + 0.015f}, 0, 0.002f, 1);            // back
    }

    // ---- mattresses: 86 x 184 x 14 cm, quilted striped cover ----
    for (int L = 0; L < 2; ++L) {
        float y0 = slatTop[L];
        MeshBuilder t;
        t.roundedBox({-0.92f, y0, -0.431f}, {0.92f, y0 + 0.14f, 0.431f}, 0.036f, 4);
        for (auto& v : t.vertices) {
            float an[3] = {std::fabs(v.nx), std::fabs(v.ny), std::fabs(v.nz)};
            if (an[1] >= an[0] && an[1] >= an[2]) { v.u = v.px + 0.27f * float(L); v.v = v.pz; }
            else if (an[2] >= an[0]) { v.u = v.px + 0.27f * float(L); v.v = v.py * 1.0f + 0.31f; }
            else { v.u = v.pz; v.v = v.py + 0.31f; }
        }
        P.tick.append(t);
    }

    m.b.append(P.wood);
    m.emit(woodMat);
    m.b.append(P.raw);
    m.emit(rawMat);
    m.b.append(P.tick);
    m.emit(tickMat);
}
