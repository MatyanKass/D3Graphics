// Orange day-night ("zebra") roller blinds, two side by side as in the owner's room.
// Each blind: white cassette with a curved fascia, a two-layer fabric with 7 cm opaque orange
// stripes and 5 cm sheer (gauze) stripes. The cloth is not a row of tubes: every opaque
// stripe leans out towards its lower edge and the sheer stripe folds back under it, with a
// different amount per stripe and along the width, plus a slight tilt and sag. White bottom
// bar, white bead chain at the outer end with a clutch housing and a cream weight.
// The left blind hangs lower than the right one (as in the photos).
// Origin: top centre of the pair (y = 0 is the top of the cassettes, the fabric hangs to
// negative y), z = 0 is the middle of the cassette, the front (+Z) faces into the room.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kPeriod = 0.12f;   // one opaque + one sheer stripe
constexpr float kOpaque = 0.07f;   // opaque part of the period
constexpr float kTile = 0.36f;     // texture tile = three periods (variation between stripes)

float smooth(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Weave and gauze patterns shared by albedo and height.
struct Cloth { float inOp; float weave; float thread; float hem; float fade; float tone; };
Cloth clothAt(float u, float v) {
    const float PI2 = 6.2831853f;
    float d = v * 3.0f;
    int k = int(std::floor(d));
    float ph = d - std::floor(d);
    float split = kOpaque / kPeriod;
    Cloth c;
    c.tone = noise2(float(k) * 1.7f + 0.3f, 0.5f, 3001, 3);
    c.fade = fbm2(u * 3.0f, v * 3.0f, 3002, 3, 3);
    // opaque: fine non-woven / polyester weave, 256 threads per tile (1.4 mm)
    float wu = std::sin(PI2 * u * 256.0f), wv = std::sin(PI2 * v * 256.0f);
    c.weave = 0.5f + 0.25f * wu + 0.25f * wv * (0.6f + 0.4f * wu);
    // gauze: horizontal weft lines (every 2.3 mm) are strong, vertical warp lines weaker
    float gu = std::fabs(std::sin(3.14159265f * u * 144.0f)), gv = std::fabs(std::sin(3.14159265f * v * 160.0f));
    c.thread = clampf(std::fmax(std::pow(gv, 3.0f) * 0.95f, std::pow(gu, 3.0f) * 0.55f), 0.0f, 1.0f);
    c.inOp = smooth(0.0f, 0.006f, ph) * (1.0f - smooth(split - 0.006f, split, ph));
    c.hem = std::fmax(1.0f - smooth(0.0f, 0.010f, std::fabs(ph - split)), 1.0f - smooth(0.0f, 0.010f, std::fmin(ph, 1.0f - ph)));
    return c;
}

// u, v in [0, 1) over a kTile x kTile square (metres u: across, v: down the blind).
vec4 fabricAlbedo(float u, float v) {
    Cloth c = clothAt(u, v);
    float mott = fbm2(u * 22.0f, v * 22.0f, 3003, 3, 22);   // fine mottling of the dye
    vec3 orange = srgb(238, 142, 40);
    vec3 faded = srgb(242, 156, 58);
    float fk = clampf((c.fade - 0.4f) * 1.2f + (c.tone - 0.5f) * 0.5f, 0.0f, 1.0f);
    vec3 op = (orange * (1.0f - fk) + faded * fk) * (0.94f + 0.08f * c.weave) * (0.97f + 0.06f * mott);

    vec3 yarn = srgb(244, 184, 92) * (0.95f + 0.06f * c.fade);
    vec3 hole = srgb(204, 108, 32) * (0.96f + 0.06f * mott);
    vec3 sh = hole * (1.0f - c.thread) + yarn * c.thread;

    vec3 col = sh * (1.0f - c.inOp) + op * c.inOp;
    // hem: darker seam where the two fabrics are sewn together
    col = col * (1.0f - 0.14f * c.hem);
    float rough = 0.90f - 0.10f * (1.0f - c.inOp) - 0.05f * c.weave;
    return vec4(col.x, col.y, col.z, rough);
}
// Coverage: the opaque stripes block light, the gauze lets roughly half of it through
// (alpha-masked: the renderer resolves it with stochastic transparency + TAA).
float fabricOpacity(float u, float v) {
    Cloth c = clothAt(u, v);
    return c.inOp + (1.0f - c.inOp) * (0.30f + 0.50f * c.thread);
}
float fabricHeight(float u, float v) {
    Cloth c = clothAt(u, v);
    return 0.1f + 0.32f * c.thread * (1.0f - c.inOp) + (0.45f + 0.35f * c.weave) * c.inOp * 0.6f + 0.12f * c.hem;
}

// Offset of the front cloth in front of the cassette plane, as a function of the distance d
// below the start of the cloth and the lateral parameter s (0..1). Each opaque stripe leans
// out to a rounded lower edge (A), the sheer stripe falls back behind it.
float bulge(float d, float s, uint32_t seed) {
    float fade = smooth(0.04f, 0.22f, d);
    int k = int(std::floor(d / kPeriod));
    float ph = d / kPeriod - float(k);
    float split = kOpaque / kPeriod;
    float A = 0.0075f + 0.0095f * noise2(float(k) * 1.37f + 0.4f, 0.5f, seed + 11);
    float lat = 0.45f + 1.0f * noise2(s * 2.5f, float(k) * 2.3f + 0.5f, seed + 23);
    A *= lat;
    float z;
    if (ph < split) {
        float q = ph / split;
        z = A * (0.55f * q * q + 0.45f * std::pow(q, 5.0f));
    } else {
        float q = (ph - split) / (1.0f - split);
        float c = std::cos(q * 1.5707963f);
        z = A * c * std::sqrt(c) - 0.0012f * std::sin(3.14159265f * q);
    }
    // the stripe edge wanders sideways a little, whole blind bows towards the room
    float drift = 0.010f * (noise2(s * 2.0f + 0.2f, float(k) * 0.8f + 0.7f, seed + 37) - 0.5f);
    float bow = 0.0045f * std::sin(3.14159265f * s) * smooth(0.0f, 0.5f, d);
    return fade * (z + drift) + bow;
}

// Closed profile of the cassette in the (z, y) plane, clockwise seen with z right and y up.
std::vector<vec2> cassetteProfile() {
    std::vector<vec2> p;
    auto arc = [&](float cz, float cy, float r, float a0, float a1, int n) {
        for (int i = 0; i <= n; ++i) {
            float a = (a0 + (a1 - a0) * float(i) / n) * kDegToRad;
            p.push_back({cz + r * std::cos(a), cy + r * std::sin(a)});
        }
    };
    p.push_back({-0.022f, 0.0f});
    arc(0.022f, -0.008f, 0.008f, 90.0f, 0.0f, 4);          // top front corner
    arc(0.023f, -0.056f, 0.007f, 0.0f, -90.0f, 4);         // front face runs down into the fascia lip
    p.push_back({0.023f, -0.0700f});
    arc(0.023f, -0.063f, 0.007f, -90.0f, -180.0f, 4);      // lip inner edge
    p.push_back({0.016f, -0.0620f});
    arc(-0.022f, -0.054f, 0.008f, -90.0f, -180.0f, 4);     // bottom back corner
    arc(-0.022f, -0.008f, 0.008f, 180.0f, 90.0f, 4);       // top back corner
    return p;
}
}  // namespace

D3_MODEL(zebra_blind, "Pair of orange day-night roller blinds, 2.25 m", 2.25f, 1.40f, 0.07f) {
    using namespace showcase;
    Material fab;
    fab.name = "zebra_blind/fabric";
    fab.albedo = vec3(1.0f);
    fab.albedoTexture = m.texture("zebra_blind/fabric", fabricAlbedo, fabricHeight, 0.35f, fabricOpacity);
    fab.alphaMask = true;
    fab.transmission = 0.45f;  // thin polyester: back-lit stripes glow
    fab.normalTexture = fab.albedoTexture;
    fab.uvScaleU = fab.uvScaleV = 1.0f / kTile;
    uint32_t fabM = m.material(fab);

    Material pl;
    pl.name = "zebra_blind/plastic";
    pl.albedo = srgb(234, 233, 226);
    pl.roughness = 0.40f;
    uint32_t plM = m.material(pl);

    Material cream;   // chain weight and plugs: slightly yellowed, satin
    cream.name = "zebra_blind/cream";
    cream.albedo = srgb(226, 218, 194);
    cream.roughness = 0.35f;
    uint32_t creamM = m.material(cream);

    MeshBuilder cloth, white, creamB;
    auto toBuilder = [&](MeshBuilder& dst) {
        dst.append(m.b);
        m.b = MeshBuilder();
    };

    struct Blind { float cx, drop; int dir; uint32_t seed; float tilt; };
    // Left blind (as seen from the room) hangs lower; the chain is on the outer end.
    const Blind blinds[2] = {{-0.575f, 1.40f, -1, 17, 0.007f}, {0.575f, 1.10f, +1, 53, -0.005f}};
    const float width = 1.10f, fw = 1.06f;  // cassette width / visible cloth width
    const float yStart = -0.02f;            // cloth starts inside the cassette
    const std::vector<vec2> prof = cassetteProfile();

    // arclength table of the profile
    std::vector<float> cum(prof.size(), 0.0f);
    for (size_t i = 1; i < prof.size(); ++i) {
        vec2 d(prof[i].x - prof[i - 1].x, prof[i].y - prof[i - 1].y);
        cum[i] = cum[i - 1] + std::sqrt(d.x * d.x + d.y * d.y);
    }
    // close the loop
    std::vector<vec2> loop = prof;
    loop.push_back(prof[0]);
    {
        vec2 d(prof[0].x - prof.back().x, prof[0].y - prof.back().y);
        cum.push_back(cum.back() + std::sqrt(d.x * d.x + d.y * d.y));
    }
    auto profAt = [&](float s) {
        float L = cum.back() * s;
        size_t i = 1;
        while (i + 1 < cum.size() && cum[i] < L) ++i;
        float t = (L - cum[i - 1]) / std::fmax(cum[i] - cum[i - 1], 1e-6f);
        return vec2(loop[i - 1].x + (loop[i].x - loop[i - 1].x) * t, loop[i - 1].y + (loop[i].y - loop[i - 1].y) * t);
    };

    for (const Blind& B : blinds) {
        const float x0 = B.cx - width / 2, x1 = B.cx + width / 2;
        const float cx0 = B.cx - fw / 2;
        const float yEnd = -B.drop + 0.012f;  // cloth ends inside the bottom bar
        const float len = yStart - yEnd;
        const int nv = int(std::lround(len / 0.01f));
        const int nu = 36;
        const uint32_t seed = B.seed;
        const float sinTilt = B.tilt;

        // ---- front layer: stripes lean out, sheer parts fall back ----
        size_t first = m.b.vertices.size();
        m.b.sheet(nu, nv, [&](float s, float t) {
            float x = cx0 + s * fw;
            float y = yStart - t * len + sinTilt * (x - B.cx) * t;
            float z = 0.012f + bulge(t * len, s, seed);
            return vec3(x, y, z);
        });
        for (size_t i = first; i < m.b.vertices.size(); ++i) {
            d3::gfx::Vertex& v = m.b.vertices[i];
            size_t idx = i - first;
            size_t j = idx / size_t(nu + 1);
            v.u = v.px - cx0 + 0.07f * float(B.dir);
            v.v = float(j) * len / float(nv);
        }
        // ---- back layer: plain, stripes offset so the opaque bands sit behind the gauze ----
        first = m.b.vertices.size();
        m.b.sheet(2, 4, [&](float s, float t) {
            float x = cx0 + s * fw;
            return vec3(x, yStart - t * len + sinTilt * (x - B.cx) * t, -0.004f);
        });
        for (size_t i = first; i < m.b.vertices.size(); ++i) {
            d3::gfx::Vertex& v = m.b.vertices[i];
            size_t j = (i - first) / 3;
            v.u = v.px - cx0 + 0.07f * float(B.dir);
            v.v = float(j) * len / 4.0f + 0.07f;
        }
        toBuilder(cloth);

        // ---- cassette: curved profile, end caps, mechanism housing ----
        m.b.sheet(44, 1, [&](float s, float t) {
            vec2 p = profAt(s);
            return vec3(x0 + 0.002f + t * (width - 0.004f), p.y, p.x);
        });
        // fascia seam: a hairline groove-like step between body and front fascia
        m.b.roundedBox({x0 + 0.004f, -0.0245f, 0.0298f}, {x1 - 0.004f, -0.0238f, 0.0316f}, 0.0003f, 1);
        // end caps, slightly bigger than the tube (mechanism side outside)
        float outer = B.dir < 0 ? x0 : x1;
        float inner = B.dir < 0 ? x0 + 0.032f : x1 - 0.032f;
        m.b.roundedBox({std::fmin(outer, inner), -0.066f, -0.033f}, {std::fmax(outer, inner), 0.002f, 0.034f}, 0.007f, 3);
        float outer2 = B.dir < 0 ? x1 : x0;
        float inner2 = B.dir < 0 ? x1 - 0.012f : x0 + 0.012f;
        m.b.roundedBox({std::fmin(outer2, inner2), -0.066f, -0.033f}, {std::fmax(outer2, inner2), 0.002f, 0.034f}, 0.006f, 3);
        // chain clutch housing on the outer end, below the cap
        {
            float cxm = B.dir < 0 ? x0 - 0.002f : x1 + 0.002f;
            m.b.roundedBox({cxm - 0.017f, -0.098f, 0.010f}, {cxm + 0.017f, -0.058f, 0.046f}, 0.007f, 3);
        }
        toBuilder(white);

        // ---- bottom bar: tilted with the cloth, end plugs ----
        {
            float xc0 = cx0 - 0.004f, xc1 = cx0 + fw + 0.004f;
            float yb = -B.drop;
            m.b.roundedBox({xc0, yb - 0.012f, -0.006f}, {xc1, yb + 0.020f, 0.030f}, 0.010f, 3);
            // top edge groove where the cloth enters (slightly narrower upper lip)
            m.b.roundedBox({xc0 + 0.002f, yb + 0.016f, 0.004f}, {xc1 - 0.002f, yb + 0.024f, 0.020f}, 0.003f, 2);
            m.b.transform(translate({B.cx, yb, 0}) * rotZ(std::atan(sinTilt) / kDegToRad) * translate({-B.cx, -yb, 0}));
            toBuilder(white);
            // cream end plugs
            for (int e = 0; e < 2; ++e) {
                float xe = e ? xc1 : xc0;
                m.b.roundedBox({xe - (e ? 0.002f : 0.003f), yb - 0.0125f, -0.0065f}, {xe + (e ? 0.003f : 0.002f), yb + 0.0205f, 0.0305f}, 0.004f, 2);
            }
            m.b.transform(translate({B.cx, yb, 0}) * rotZ(std::atan(sinTilt) / kDegToRad) * translate({-B.cx, -yb, 0}));
            toBuilder(creamB);
        }

        // ---- bead chain at the outer end: two strands, a clip and a weight ----
        float xc = B.dir < 0 ? x0 - 0.002f : x1 + 0.002f;
        float yTop = -0.092f, yBot = -(B.drop + 0.16f);
        {
            const float sway = 0.7f * float(B.dir);   // degrees: the loop hangs a little off plumb
            // beaded front strand
            std::vector<vec2> beadProf;
            const float pitch = 0.008f;
            int n = int((yTop - yBot) / pitch);
            beadProf.push_back({0.0016f, 0.0f});
            for (int i = 0; i < n; ++i) {
                beadProf.push_back({0.0028f, (float(i) + 0.5f) * pitch});
                beadProf.push_back({0.0016f, (float(i) + 1.0f) * pitch});
            }
            m.b.lathe({0, yBot, 0}, beadProf, 6, false, false);
            m.b.transform(translate({xc, 0, 0.0380f}) * translate({0, yTop, 0}) * rotZ(sway) * translate({0, -yTop, 0}));
            // plain back strand
            std::vector<vec3> back;
            for (int i = 0; i <= 6; ++i) {
                float t = float(i) / 6.0f;
                float y = yTop + (yBot + 0.02f - yTop) * t;
                back.push_back({xc + 0.0012f * std::sin(t * 5.0f), y, 0.0468f + 0.0012f * std::sin(t * 3.0f)});
            }
            m.b.tube(back, 0.0016f, 5, false);
            // joining clip on the strands (white), about 40 cm below the housing
            m.b.roundedBox({xc - 0.0045f, -0.55f, 0.0346f}, {xc + 0.0045f, -0.53f, 0.0498f}, 0.0022f, 2);
            toBuilder(white);
            // cream teardrop weight joining the loop
            m.b.lathe({xc, yBot - 0.052f, 0.0430f},
                      {{0.0f, 0.0f}, {0.0060f, 0.004f}, {0.0108f, 0.016f}, {0.0112f, 0.028f}, {0.0090f, 0.040f}, {0.0040f, 0.050f}, {0.0022f, 0.056f}},
                      14, true, true);
            toBuilder(creamB);
        }
    }

#ifdef ZEBRA_PREVIEW  // studio floor is y = 0: lift the pair so the hanging cloth is visible
    cloth.transform(translate({0, 1.6f, 0}));
    white.transform(translate({0, 1.6f, 0}));
    creamB.transform(translate({0, 1.6f, 0}));
#endif
    m.b = cloth;
    m.emit(fabM, true);
    m.b = white;
    m.emit(plM, true);
    m.b = creamB;
    m.emit(creamM);
}
