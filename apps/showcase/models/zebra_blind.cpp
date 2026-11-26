// Orange day-night ("zebra") roller blinds, two side by side as in the owner's room.
// Each blind: white cassette, a two-layer fabric with 7 cm opaque orange stripes and
// 5 cm lighter sheer (gauze) stripes that bulge slightly and unevenly, white bottom bar,
// a white bead chain at the outer end with a weight. The left blind hangs lower than
// the right one (as in the photos). Origin: top centre of the pair (y = 0 is the top of
// the cassettes, the fabric hangs to negative y), z = 0 is the middle of the cassette,
// the front (+Z) faces into the room.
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

// u, v in [0, 1) over a kTile x kTile square (metres u: across, v: down the blind).
// Stripe k = 0..2: opaque for the first 7/12 of each period, sheer gauze for the rest.
vec4 fabricAlbedo(float u, float v) {
    float d = v * 3.0f;
    int k = int(std::floor(d));
    float ph = d - std::floor(d);  // 0..1 in the period
    float split = kOpaque / kPeriod;
    const float PI2 = 6.2831853f;
    float stripeTone = noise2(float(k) * 1.7f + 0.3f, 0.5f, 3001, 3);  // per stripe variation
    float fade = fbm2(u * 3.0f, v * 3.0f, 3002, 3, 3);                 // sun fade / unevenness

    // weave of the opaque cloth (256 threads per tile = 1.4 mm)
    float wu = std::sin(PI2 * u * 256.0f), wv = std::sin(PI2 * v * 256.0f);
    float weave = 0.5f + 0.25f * wu + 0.25f * wv * (0.6f + 0.4f * wu);
    vec3 orange = srgb(236, 136, 38);
    vec3 faded = srgb(240, 154, 56);
    float fk = clampf((fade - 0.4f) * 1.2f + (stripeTone - 0.5f) * 0.5f, 0.0f, 1.0f);
    vec3 op = (orange * (1.0f - fk) + faded * fk) * (0.94f + 0.08f * weave);

    // gauze: 144 x 144 net, thin lighter threads over darker openings
    float gu = std::fabs(std::sin(3.14159265f * u * 144.0f)), gv = std::fabs(std::sin(3.14159265f * v * 144.0f));
    float thread = clampf(std::fmax(std::pow(gu, 2.5f), std::pow(gv, 2.5f)) * 1.15f, 0.0f, 1.0f);
    vec3 yarn = srgb(246, 202, 116) * (0.95f + 0.06f * fade);
    vec3 hole = srgb(216, 126, 40);
    vec3 sh = hole * (1.0f - thread) + yarn * thread;

    float inOp = smooth(0.0f, 0.006f, ph) * (1.0f - smooth(split - 0.006f, split, ph));
    vec3 c = sh * (1.0f - inOp) + op * inOp;
    // hem: a thin darker seam where the two kinds of fabric meet
    float hem = std::fmax(1.0f - smooth(0.0f, 0.012f, std::fabs(ph - split)), 1.0f - smooth(0.0f, 0.012f, std::fmin(ph, 1.0f - ph)));
    c = c * (1.0f - 0.10f * hem);
    float rough = 0.92f - 0.10f * (1.0f - inOp) - 0.05f * weave;
    return vec4(c.x, c.y, c.z, rough);
}
float fabricHeight(float u, float v) {
    float d = v * 3.0f, ph = d - std::floor(d);
    float split = kOpaque / kPeriod;
    float wu = std::sin(6.2831853f * u * 256.0f), wv = std::sin(6.2831853f * v * 256.0f);
    float weave = 0.5f + 0.25f * wu + 0.25f * wv * (0.6f + 0.4f * wu);
    float gu = std::fabs(std::sin(3.14159265f * u * 144.0f)), gv = std::fabs(std::sin(3.14159265f * v * 144.0f));
    float thread = clampf(std::fmax(std::pow(gu, 2.5f), std::pow(gv, 2.5f)), 0.0f, 1.0f);
    float inOp = smooth(0.0f, 0.006f, ph) * (1.0f - smooth(split - 0.006f, split, ph));
    return 0.3f * thread * (1.0f - inOp) + (0.45f + 0.35f * weave) * inOp * 0.6f + 0.1f;
}

// Height of the fabric surface in front of the cassette plane, as a function of the
// distance d below the start of the cloth and the lateral parameter s (0..1).
float bulge(float d, float s, uint32_t seed) {
    float fade = smooth(0.05f, 0.20f, d);
    int k = int(std::floor(d / kPeriod));
    float ph = d / kPeriod - float(k);
    float split = kOpaque / kPeriod;
    float ak = 0.65f + 0.7f * noise2(float(k) * 1.37f + 0.4f, 0.5f, seed + 11);
    float lat = 0.55f + 0.95f * noise2(s * 3.0f, float(k) * 2.3f + 0.5f, seed + 23);
    float z;
    if (ph < split) {
        float q = ph / split;
        z = 0.014f * ak * lat * std::pow(std::sin(3.14159265f * q), 0.7f);
    } else {
        float q = (ph - split) / (1.0f - split);
        z = -0.0025f * std::sin(3.14159265f * q);
    }
    float drift = 0.012f * (noise2(s * 2.0f + 0.2f, float(k) * 0.8f + 0.7f, seed + 37) - 0.5f);
    return fade * (z + drift);
}
}  // namespace

D3_MODEL(zebra_blind, "Pair of orange day-night roller blinds, 2.25 m", 2.25f, 1.40f, 0.07f) {
    using namespace showcase;
    Material fab;
    fab.name = "zebra_blind/fabric";
    fab.albedo = vec3(1.0f);
    fab.albedoTexture = m.texture("zebra_blind/fabric", fabricAlbedo, fabricHeight, 0.35f);
    fab.normalTexture = fab.albedoTexture;
    fab.uvScaleU = fab.uvScaleV = 1.0f / kTile;
    uint32_t fabM = m.material(fab);

    Material pl;
    pl.name = "zebra_blind/plastic";
    pl.albedo = srgb(234, 233, 226);
    pl.roughness = 0.42f;
    uint32_t plM = m.material(pl);

    MeshBuilder cloth, white;
    auto toBuilder = [&](MeshBuilder& dst) {
        dst.append(m.b);
        m.b = MeshBuilder();
    };

    struct Blind { float cx, drop; int dir; uint32_t seed; };
    // Left blind (as seen from the room) hangs lower; the chain is on the outer end.
    const Blind blinds[2] = {{-0.575f, 1.27f, -1, 17}, {0.575f, 1.04f, +1, 53}};
    const float width = 1.10f, fw = 1.06f;  // cassette width / visible cloth width
    const float yStart = -0.02f;           // cloth starts inside the cassette

    for (const Blind& B : blinds) {
        const float x0 = B.cx - width / 2, x1 = B.cx + width / 2;
        const float cx0 = B.cx - fw / 2;
        const float yEnd = -B.drop + 0.012f;  // cloth ends inside the bottom bar
        const float len = yStart - yEnd;
        const int nv = int(std::lround(len / 0.01f));
        const uint32_t seed = B.seed;

        // ---- front layer: stripes bulge, sheer parts recede ----
        size_t first = m.b.vertices.size();
        m.b.sheet(24, nv, [&](float s, float t) {
            float y = yStart - t * len;
            float x = cx0 + s * fw;
            float z = 0.012f + bulge(yStart - y, s, seed);
            return vec3(x, y, z);
        });
        for (size_t i = first; i < m.b.vertices.size(); ++i) {
            d3::gfx::Vertex& v = m.b.vertices[i];
            v.u = v.px - cx0 + 0.07f * float(B.dir);
            v.v = yStart - v.py;
        }
        // ---- back layer: plain, stripes offset so the opaque bands sit behind the gauze ----
        first = m.b.vertices.size();
        m.b.sheet(2, 4, [&](float s, float t) { return vec3(cx0 + s * fw, yStart - t * len, -0.004f); });
        for (size_t i = first; i < m.b.vertices.size(); ++i) {
            d3::gfx::Vertex& v = m.b.vertices[i];
            v.u = v.px - cx0 + 0.07f * float(B.dir);
            v.v = yStart - v.py + 0.07f;
        }
        toBuilder(cloth);

        // ---- cassette, caps, bottom bar ----
        m.b.roundedBox({x0, -0.062f, -0.030f}, {x1, 0.0f, 0.030f}, 0.009f, 3);
        // thin lower lip of the cassette in front of the cloth slot
        m.b.roundedBox({x0 + 0.006f, -0.070f, 0.018f}, {x1 - 0.006f, -0.056f, 0.030f}, 0.004f, 2);
        // end caps, slightly bigger than the tube (mechanism side outside)
        float outer = B.dir < 0 ? x0 : x1;
        float inner = B.dir < 0 ? x0 + 0.030f : x1 - 0.030f;
        m.b.roundedBox({std::fmin(outer, inner) - 0.0f, -0.066f, -0.033f}, {std::fmax(outer, inner), 0.002f, 0.034f}, 0.007f, 3);
        // bottom bar (rounded profile) with end caps
        m.b.roundedBox({cx0 - 0.004f, -B.drop - 0.012f, -0.006f}, {cx0 + fw + 0.004f, -B.drop + 0.020f, 0.030f}, 0.010f, 3);
        toBuilder(white);

        // ---- bead chain at the outer end: two strands and a weight ----
        float xc = B.dir < 0 ? x0 + 0.012f : x1 - 0.012f;
        float yTop = -0.064f, yBot = -(B.drop + 0.14f);
        {
            // beaded front strand
            std::vector<vec2> prof;
            const float pitch = 0.008f;
            int n = int((yTop - yBot) / pitch);
            prof.push_back({0.0016f, 0.0f});
            for (int i = 0; i < n; ++i) {
                prof.push_back({0.0027f, (float(i) + 0.5f) * pitch});
                prof.push_back({0.0016f, (float(i) + 1.0f) * pitch});
            }
            m.b.lathe({xc, yBot, 0.0360f}, prof, 5, false, false);
            // plain back strand
            m.b.tube({{xc, yTop, 0.0430f}, {xc, (yTop + yBot) * 0.5f, 0.0432f}, {xc, yBot + 0.02f, 0.0430f}}, 0.0016f, 5, false);
            // weight (teardrop) joining the loop
            m.b.lathe({xc, yBot - 0.052f, 0.0395f},
                      {{0.0f, 0.0f}, {0.0060f, 0.004f}, {0.0108f, 0.016f}, {0.0112f, 0.028f}, {0.0090f, 0.040f}, {0.0040f, 0.050f}, {0.0022f, 0.056f}},
                      14, true, true);
        }
        toBuilder(white);
    }

#ifdef ZEBRA_PREVIEW  // studio floor is y = 0: lift the pair so the hanging cloth is visible
    cloth.transform(translate({0, 1.6f, 0}));
    white.transform(translate({0, 1.6f, 0}));
#endif
    m.b = cloth;
    m.emit(fabM, true);
    m.b = white;
    m.emit(plM);
}
