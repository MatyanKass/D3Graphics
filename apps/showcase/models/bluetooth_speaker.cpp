// Portable bluetooth speaker standing on the window sill: black cylinder, 8 cm diameter,
// 20 cm tall, woven fabric grille, soft-touch rubber end caps, a control panel recessed in
// the top cap, a rubber flap over the charging port and a flat webbing strap hanging from a
// lug on the top cap. Own design, no markings. y = 0 is the surface, front faces +Z.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kR = 0.040f;         // body radius (8 cm diameter)
constexpr float kH = 0.200f;
constexpr float kCapLow = 0.022f;    // top of the lower rubber cap
constexpr float kCapHigh = 0.176f;   // bottom of the upper rubber cap
constexpr float kPortYaw = -1.15f;   // the charging port faces left-front: the cable runs towards the aquarium

// Plain-woven black polyester: 40 threads per 5 cm tile, over/under checker, soft grey dust.
constexpr int kThreads = 40;
vec4 fabricAlbedo(float u, float v) {
    float x = u * kThreads, y = v * kThreads;
    int i = int(std::floor(x)), j = int(std::floor(y));
    float fu = x - i, fv = y - j;
    bool warpOver = ((i + j) & 1) == 0;
    float h = warpOver ? std::sin(3.14159f * fu) : std::sin(3.14159f * fv);
    float gap = 0.75f + 0.25f * h;                     // darker where threads dive under (soft: no grid at distance)
    float yarn = fbm2(u * 90.0f, v * 90.0f, 5101, 2, 90);
    float dust = fbm2(u * 7.0f, v * 7.0f, 5102, 3, 7);
    float k = (0.020f + 0.014f * yarn) * gap + 0.012f * std::max(0.0f, dust - 0.55f);
    vec3 c = vec3(k, k, k * 1.04f);
    return vec4(c.x, c.y, c.z, 0.90f - 0.1f * h);
}
float fabricHeight(float u, float v) {
    float x = u * kThreads, y = v * kThreads;
    int i = int(std::floor(x)), j = int(std::floor(y));
    float fu = x - i, fv = y - j;
    bool warpOver = ((i + j) & 1) == 0;
    return 0.2f + 0.8f * (warpOver ? std::sin(3.14159f * fu) : std::sin(3.14159f * fv));
}

// Soft-touch rubber: very fine grain, slightly lighter on high points.
vec4 rubberAlbedo(float u, float v) {
    float g = fbm2(u * 160.0f, v * 160.0f, 5111, 2, 160);
    float wear = fbm2(u * 6.0f, v * 6.0f, 5112, 3, 6);
    float k = 0.016f + 0.010f * g + 0.010f * std::max(0.0f, wear - 0.6f);
    return vec4(k, k, k * 1.03f, 0.62f + 0.2f * g);
}
float rubberHeight(float u, float v) { return fbm2(u * 160.0f, v * 160.0f, 5111, 2, 160); }

void addTo(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src.vertices.clear();
    src.indices.clear();
}

// Catmull-Rom subdivision so cables are smooth curves instead of polylines.
std::vector<vec3> smooth(const std::vector<vec3>& p, int sub = 8) {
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

vec3 bez(const vec3& a, const vec3& b, const vec3& c, const vec3& d, float t) {
    float u = 1.0f - t;
    return a * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) + d * (t * t * t);
}
}  // namespace

D3_MODEL(bluetooth_speaker, "Black cylindrical bluetooth speaker with fabric grille and strap", 0.100f, 0.200f, 0.090f) {
    using namespace showcase;

    Material fab; fab.name = "bluetooth_speaker/fabric"; fab.albedo = vec3(1.0f);
    fab.albedoTexture = m.texture("bluetooth_speaker/fabric", fabricAlbedo, fabricHeight, 0.9f);
    fab.normalTexture = fab.albedoTexture;
    fab.uvScaleU = 5.0f / (2.0f * kPi * kR); fab.uvScaleV = 1.0f / 0.05f;   // 5 weave tiles around the body: seamless
    uint32_t fabric = m.material(fab);

    Material web = fab; web.name = "bluetooth_speaker/webbing"; web.uvScaleU = web.uvScaleV = 1.0f / 0.03f;
    uint32_t webbing = m.material(web);

    Material rub; rub.name = "bluetooth_speaker/rubber"; rub.albedo = vec3(1.0f);
    rub.albedoTexture = m.texture("bluetooth_speaker/rubber", rubberAlbedo, rubberHeight, 0.5f);
    rub.normalTexture = rub.albedoTexture;
    rub.uvScaleU = rub.uvScaleV = 1.0f / 0.05f;
    uint32_t rubber = m.material(rub);

    Material pl; pl.name = "bluetooth_speaker/plastic"; pl.albedo = srgb(18, 18, 20); pl.roughness = 0.32f;
    uint32_t plastic = m.material(pl);
    Material mt; mt.name = "bluetooth_speaker/steel"; mt.albedo = vec3(0.45f); mt.metallic = 1.0f; mt.roughness = 0.35f;
    uint32_t steel = m.material(mt);
    Material ld; ld.name = "bluetooth_speaker/led"; ld.albedo = srgb(176, 184, 190); ld.roughness = 0.3f;
    uint32_t ledM = m.material(ld);
    Material cab; cab.name = "bluetooth_speaker/cable"; cab.albedo = srgb(16, 16, 17); cab.roughness = 0.55f;
    uint32_t cable = m.material(cab);

    const int seg = 56;
    // lower rubber cap with a rounded edge and a recessed foot
    m.b.lathe({0, 0, 0}, {{0.0f, 0.001f}, {0.028f, 0.001f}, {0.031f, 0.0f}, {0.0345f, 0.0f}, {0.0385f, 0.002f}, {0.0402f, 0.007f},
                          {0.0405f, 0.014f}, {0.0403f, kCapLow}, {0.0392f, kCapLow}}, seg, true, false);
    // upper cap: ring, then a recessed control panel
    m.b.lathe({0, 0, 0}, {{0.0392f, kCapHigh}, {0.0403f, kCapHigh}, {0.0405f, kCapHigh + 0.003f}, {0.0405f, 0.190f},
                          {0.0392f, 0.1975f}, {0.0368f, kH}, {0.0300f, kH}, {0.0292f, kH - 0.0015f}, {0.0f, kH - 0.0015f}},
              seg, false, true);
    m.emit(rubber);

    // fabric grille wrapped around the body, slight barrel
    m.b.lathe({0, 0, 0}, {{0.0394f, kCapLow - 0.001f}, {0.0399f, 0.06f}, {0.0402f, 0.10f}, {0.0399f, 0.14f}, {0.0394f, kCapHigh + 0.001f}},
              seg, false, false);
    m.emit(fabric);

    // glossy trim rings where the fabric meets the rubber caps, and the overlapped fabric seam on the back
    {
        for (float y : {kCapLow, kCapHigh}) {
            m.b.lathe({0, 0, 0}, {{0.0390f, y - 0.0030f}, {0.0397f, y - 0.0030f}, {0.0398f, y + 0.0010f}, {0.0391f, y + 0.0010f}}, seg, false, false);
        }
        m.emit(plastic);
        // vertical seam: the grille fabric overlaps itself and is stitched, a low raised strip on the back
        m.b.roundedBox({-0.0022f, kCapLow + 0.002f, -kR - 0.0001f}, {0.0022f, kCapHigh - 0.002f, -kR + 0.0007f}, 0.0004f, 1);
        // fine stitched edge: tiny dashes along both sides of the seam
        for (int i = 0; i < 46; ++i) {
            float y = kCapLow + 0.006f + i * 0.0032f;
            m.b.box({-0.0033f, y, -kR - 0.00015f}, {-0.0028f, y + 0.0016f, -kR + 0.0003f});
            m.b.box({0.0028f, y, -kR - 0.00015f}, {0.0033f, y + 0.0016f, -kR + 0.0003f});
        }
        m.emit(webbing, true);
    }

    // control panel: five pill buttons + steel-ring bezel in the recess
    {
        const float yb = kH - 0.0015f;
        MeshBuilder t;
        t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0075f, 0.0f}, {0.0078f, 0.0018f}, {0.0f, 0.0018f}}, 24, false, true);
        addTo(m.b, t, translate({0, yb, 0}));
        for (int k = 0; k < 4; ++k) {
            float a = k * kPi * 0.5f + kPi * 0.25f;
            MeshBuilder pill;
            pill.roundedBox({-0.0065f, 0, -0.0035f}, {0.0065f, 0.0016f, 0.0035f}, 0.0012f, 1);
            addTo(m.b, pill, translate({std::cos(a) * 0.0185f, yb, std::sin(a) * 0.0185f}) * rotateY(-a));
        }
        m.emit(plastic);
        // steel ring around the central button
        MeshBuilder ring;
        ring.lathe({0, 0, 0}, {{0.0085f, 0.0f}, {0.0098f, 0.0f}, {0.0098f, 0.0012f}, {0.0085f, 0.0012f}}, 28, false, false);
        addTo(m.b, ring, translate({0, yb, 0}));
        m.emit(steel);
        // status LED window
        m.b.roundedBox({-0.0030f, yb, -0.0125f}, {0.0030f, yb + 0.0008f, -0.0098f}, 0.0005f, 1);
        m.emit(ledM);
        // embossed + and - marks on two of the pill buttons (simple bars)
        MeshBuilder g;
        for (int k = 0; k < 2; ++k) {
            float a = k * kPi + kPi * 0.25f;
            float cx = std::cos(a) * 0.0185f, cz = std::sin(a) * 0.0185f;
            MeshBuilder bar;
            bar.box({-0.0030f, 0, -0.0004f}, {0.0030f, 0.0004f, 0.0004f});
            if (k == 0) bar.box({-0.0004f, 0, -0.0030f}, {0.0004f, 0.0004f, 0.0030f});
            addTo(g, bar, translate({cx, yb + 0.0016f, cz}) * rotateY(-a));
        }
        m.b.append(g);
        m.emit(steel);
    }

    // rubber port flap on the lower cap (front, slightly right) with the cable plugged in below it
    {
        MeshBuilder f;
        f.roundedBox({-0.011f, 0, -0.0015f}, {0.011f, 0.009f, 0.0015f}, 0.0008f, 1);
        addTo(m.b, f, translate({0.0, 0.008f, kR - 0.0004f}));
        m.b.transform(rotateY(kPortYaw));
        m.emit(rubber);
        MeshBuilder pg;
        pg.roundedBox({-0.0045f, 0, -0.0012f}, {0.0045f, 0.0075f, 0.0012f}, 0.0006f, 1);
        addTo(m.b, pg, translate({0.0, 0.0085f, kR + 0.0014f}));
        // plug shell narrower than the port flap, with a small strain-relief boot
        m.b.roundedBox({-0.0060f, 0.0050f, kR + 0.0020f}, {0.0060f, 0.0115f, kR + 0.0145f}, 0.0012f, 1);
        m.b.transform(rotateY(kPortYaw));
        m.emit(plastic);
        // black cable from the port: droops to the sill and runs off towards the aquarium (-X)
        m.b.tube(smooth({{0.0f, 0.0105f, kR + 0.003f}, {0.0f, 0.0105f, kR + 0.016f}, {0.003f, 0.0060f, kR + 0.032f}, {0.008f, 0.0018f, kR + 0.058f},
                         {-0.012f, 0.0018f, kR + 0.100f}, {0.018f, 0.0018f, kR + 0.150f}, {0.002f, 0.0018f, kR + 0.190f},
                         {0.015f, 0.0018f, kR + 0.230f}}),
                 0.0017f, 8, true);
        m.b.transform(rotateY(kPortYaw));
        m.emit(cable);
    }

    // strap: steel lug on the top cap and a flat webbing loop hanging down the side (+X)
    {
        MeshBuilder lug;
        lug.roundedBox({0.0f, 0.0f, -0.009f}, {0.006f, 0.010f, 0.009f}, 0.0015f, 1);
        addTo(m.b, lug, translate({kR - 0.001f, 0.172f, 0.0f}));
        m.emit(rubber);
        {
            MeshBuilder pin;
            pin.cylinder({0, -0.0105f, 0}, 0.0012f, 0.021f, 8);   // steel pin through the lug
            addTo(m.b, pin, translate({kR + 0.0045f, 0.1735f, 0.0f}) * rotX(90.0f));
            m.emit(steel);
        }
        // webbing: leaves the lug, bows outward, hangs down along the body, end drapes onto the surface
        const vec3 p0(kR + 0.004f, 0.178f, 0.0f), p1(kR + 0.040f, 0.172f, 0.004f), p2(kR + 0.030f, 0.070f, 0.010f),
            p3(kR + 0.020f, 0.004f, 0.028f), p4(kR + 0.060f, 0.002f, 0.070f);
        const float wdt = 0.014f;
        m.b.sheet(2, 28, [&](float s, float t) {
            vec3 c = t < 0.7f ? bez(p0, p1, p2, p3, t / 0.7f) : p3 + (p4 - p3) * ((t - 0.7f) / 0.3f);
            if (t >= 0.7f) c.y = 0.003f - 0.001f * ((t - 0.7f) / 0.3f);
            // width direction: across the strap (horizontal, perpendicular to travel)
            float tt = clampf(t, 0.0f, 1.0f);
            vec3 tan = (t < 0.7f ? bez(p0, p1, p2, p3, std::min(1.0f, t / 0.7f + 0.01f)) - bez(p0, p1, p2, p3, std::max(0.0f, t / 0.7f - 0.01f))
                                  : p4 - p3);
            vec3 side = normalize(cross(tan, vec3(1.0f, 0.0f, 0.0f)));
            if (t >= 0.7f) side = normalize(cross(tan, vec3(0.0f, 1.0f, 0.0f)));
            (void)tt;
            return c + side * ((s - 0.5f) * wdt);
        });
        m.emit(webbing, true);
        // plastic slide adjuster on the strap: two bars across the webbing
        {
            vec3 c = bez(p0, p1, p2, p3, 0.40f);
            for (int k = 0; k < 2; ++k)
                m.b.roundedBox({c.x - 0.0030f, c.y - 0.0020f + k * 0.0100f, c.z - 0.0110f}, {c.x + 0.0030f, c.y + 0.0020f + k * 0.0100f, c.z + 0.0110f}, 0.0008f, 1);
            m.b.roundedBox({c.x - 0.0030f, c.y - 0.0020f, c.z - 0.0110f}, {c.x + 0.0030f, c.y + 0.0120f, c.z - 0.0086f}, 0.0008f, 1);
            m.b.roundedBox({c.x - 0.0030f, c.y - 0.0020f, c.z + 0.0086f}, {c.x + 0.0030f, c.y + 0.0120f, c.z + 0.0110f}, 0.0008f, 1);
            m.emit(plastic);
        }
        // sewn end loop at the lug
        m.b.tube({{kR + 0.002f, 0.1825f, -0.007f}, {kR + 0.006f, 0.1825f, 0.0f}, {kR + 0.002f, 0.1825f, 0.007f}}, 0.0014f, 6, true);
        m.emit(plastic);
    }
}
