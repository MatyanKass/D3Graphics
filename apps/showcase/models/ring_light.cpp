// LED ring light on a black telescopic tripod (owner's room, by the radiator): three legs
// of three tubes each spread about 0.6 m, a three-section telescopic column with clamp
// collars, a swivel head, a 26 cm ring (black back housing, frosted white diffuser with
// the LED row faintly visible), a phone clamp in the middle of the ring and a USB cable
// that hangs down the column and lies on the floor. The light is off. y = 0 is the floor,
// the ring faces +Z, the tripod footprint is centred on the origin.
#include "model.h"

namespace {
using namespace showcase;

constexpr float kHubY = 0.55f;          // top of the leg hub
constexpr float kLegFoot = 0.30f;       // foot radius -> 0.6 m spread
constexpr float kC1 = 0.745f, kC2 = 0.870f;   // tops of the first and second column sections (collars here)
constexpr float kPoleTop = 0.985f;      // top of the third column section
constexpr float kRingY = 1.150f;        // ring centre height (measured against the radiator and desk in the photos)
constexpr float kRi = 0.092f, kRo = 0.130f;   // ring inner / outer radius (26 cm diameter)

// Matte ABS with a fine leather-like grain; very dark, slightly rougher in the grain pits.
vec4 absAlbedo(float u, float v) {
    float g = fbm2(u * 24.0f, v * 24.0f, 6101, 3, 24);
    float fine = fbm2(u * 120.0f, v * 120.0f, 6102, 2, 120);
    float wear = fbm2(u * 5.0f, v * 5.0f, 6103, 3, 5);
    float k = 0.018f + 0.010f * g + 0.006f * fine + 0.012f * std::max(0.0f, wear - 0.62f);
    return vec4(k, k, k * 1.05f, 0.50f + 0.25f * (1.0f - g));
}
float absHeight(float u, float v) { return 0.6f * fbm2(u * 24.0f, v * 24.0f, 6101, 3, 24) + 0.4f * fbm2(u * 120.0f, v * 120.0f, 6102, 2, 120); }

// Frosted diffuser: 36 LED beads per tile along u (tile = 0.1775 m of ring length), two rows
// across the width (v tile = 0.035 m, the width of the dome) seen faintly through the plastic.
vec4 diffAlbedo(float u, float v) {
    float fx = u * 36.0f, fy = v;
    fx -= std::floor(fx);
    float du = (fx - 0.5f) * 0.1775f / 36.0f;         // metres
    float dv0 = (fy - 0.30f) * 0.035f, dv1 = (fy - 0.70f) * 0.035f;
    float d0 = std::sqrt(du * du + dv0 * dv0), d1 = std::sqrt(du * du + dv1 * dv1);
    float bead = std::max(0.0f, 1.0f - std::min(d0, d1) / 0.0016f);
    float n = fbm2(u * 80.0f, v * 80.0f, 6111, 2, 80);
    vec3 base = srgb(226, 226, 220) * (0.97f + 0.05f * n);
    vec3 warm = srgb(214, 204, 168);
    vec3 c = base * (1.0f - 0.55f * bead) + warm * (0.55f * bead);
    return vec4(c.x, c.y, c.z, 0.38f + 0.08f * n);
}

void addTo(MeshBuilder& dst, MeshBuilder& src, const mat4& xf) {
    src.transform(xf);
    dst.append(src);
    src.vertices.clear();
    src.indices.clear();
}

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

// Ridged control knob (axis along +Y at the origin).
void knob(MeshBuilder& out, float r, float h, int ribs) {
    MeshBuilder k;
    k.lathe({0, 0, 0}, {{0.0f, 0.0f}, {r * 0.85f, 0.0f}, {r * 0.95f, h * 0.15f}, {r * 0.95f, h * 0.85f}, {r * 0.8f, h}, {0.0f, h}}, 20, false, false);
    for (int i = 0; i < ribs; ++i) {
        float a = 2.0f * kPi * i / ribs;
        MeshBuilder rb;
        rb.box({-0.0012f, h * 0.12f, -0.0006f}, {0.0012f, h * 0.88f, 0.0006f});
        addTo(k, rb, translate({std::cos(a) * r * 0.96f, 0, std::sin(a) * r * 0.96f}) * rotateY(-a));
    }
    out.append(k);
}
}  // namespace

D3_MODEL(ring_light, "LED ring light on a black telescopic tripod with phone clamp", 0.62f, 1.28f, 0.62f) {
    using namespace showcase;

    Material ab; ab.name = "ring_light/abs"; ab.albedo = vec3(1.0f);
    ab.albedoTexture = m.texture("ring_light/abs", absAlbedo, absHeight, 0.6f);
    ab.normalTexture = ab.albedoTexture;
    ab.uvScaleU = ab.uvScaleV = 1.0f / 0.05f;
    uint32_t abs_ = m.material(ab);

    Material df; df.name = "ring_light/diffuser"; df.albedo = vec3(1.0f);
    df.albedoTexture = m.texture("ring_light/diffuser", diffAlbedo, nullptr, 1.0f);
    df.uvScaleU = 1.0f / 0.1775f; df.uvScaleV = 1.0f / 0.035f;
    uint32_t diffuser = m.material(df);

    Material rb; rb.name = "ring_light/rubber"; rb.albedo = srgb(22, 22, 23); rb.roughness = 0.8f;
    uint32_t rubber = m.material(rb);
    Material pad; pad.name = "ring_light/pad"; pad.albedo = srgb(30, 30, 32); pad.roughness = 0.9f;
    uint32_t padM = m.material(pad);
    Material st; st.name = "ring_light/steel"; st.albedo = vec3(0.50f); st.metallic = 1.0f; st.roughness = 0.35f;
    uint32_t steel = m.material(st);
    Material al; al.name = "ring_light/anodized"; al.albedo = srgb(30, 30, 32); al.metallic = 0.0f; al.roughness = 0.42f;
    uint32_t anod = m.material(al);
    Material cb; cb.name = "ring_light/cable"; cb.albedo = srgb(18, 18, 19); cb.roughness = 0.5f;
    uint32_t cable = m.material(cb);

    // ---- Legs: three telescopic tubes each, hinged at the hub ---------------------------
    {
        const float topX = 0.030f, topY = kHubY - 0.015f;     // hinge on the hub
        const float dx = kLegFoot - topX, dy = topY;
        const float L = std::sqrt(dx * dx + dy * dy);
        const float tilt = std::atan2(dx, dy) * 180.0f / kPi;
        const float yaws[3] = {180.0f, 60.0f, -60.0f};
        for (int i = 0; i < 3; ++i) {
            MeshBuilder leg, tip, collarB;
            // sections from foot to hub
            leg.cylinder({0, 0.014f, 0}, 0.0052f, 0.24f - 0.014f, 10);
            leg.cylinder({0, 0.23f, 0}, 0.0064f, 0.20f, 12);
            leg.cylinder({0, 0.42f, 0}, 0.0078f, L - 0.42f, 12);
            // collars at the telescoping joints
            for (float y : {0.235f, 0.425f}) {
                collarB.cylinder({0, y - 0.012f, 0}, y < 0.3f ? 0.0082f : 0.0098f, 0.026f, 16);
                collarB.roundedBox({0.0075f, y - 0.006f, -0.003f}, {0.0170f, y + 0.004f, 0.003f}, 0.0015f, 1);   // lever
            }
            tip.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0048f, 0.0f}, {0.0078f, 0.003f}, {0.0080f, 0.015f}, {0.0058f, 0.0165f}}, 14, true, false);
            mat4 xf = rotateY(yaws[i] * kDegToRad) * translate({kLegFoot, 0, 0}) * rotZ(tilt);
            addTo(m.b, leg, xf);
            addTo(m.b, collarB, xf);
            addTo(m.b, tip, xf);
            // hinge lug on the hub
            MeshBuilder lug;
            lug.roundedBox({0.018f, kHubY - 0.040f, -0.012f}, {0.046f, kHubY - 0.004f, 0.012f}, 0.003f, 1);
            addTo(m.b, lug, rotateY(yaws[i] * kDegToRad));
            // spreader brace: flat strut from a sliding collar on the column to a clamp on the leg
            {
                const float lt = 0.40f;   // along the leg from the foot
                vec3 a = vec3(0.012f, kHubY - 0.150f, 0.0f);
                vec3 b = vec3(kLegFoot - dx * lt / L, dy * lt / L, 0.0f);
                MeshBuilder br;
                br.tube({a, b}, 0.0032f, 8, true);
                br.roundedBox({b.x - 0.010f, b.y - 0.008f, -0.007f}, {b.x + 0.006f, b.y + 0.008f, 0.007f}, 0.0025f, 1);
                br.cylinder({b.x - 0.002f, b.y, -0.0085f}, 0.0022f, 0.017f, 8);
                addTo(m.b, br, rotateY(yaws[i] * kDegToRad));
            }
        }
        // sliding collar for the braces
        m.b.lathe({0, kHubY - 0.165f, 0}, {{0.0125f, 0.0f}, {0.0185f, 0.0f}, {0.0195f, 0.004f}, {0.0195f, 0.026f}, {0.0185f, 0.030f}, {0.0125f, 0.030f}}, 24, false, false);
        m.b.cylinder({0, kHubY - 0.170f, 0}, 0.0080f, 0.150f, 14);   // centre rod down from the hub
        m.emit(abs_);
    }

    // ---- Hub and telescopic column -------------------------------------------------------
    {
        m.b.lathe({0, kHubY - 0.050f, 0}, {{0.0f, 0.0f}, {0.026f, 0.0f}, {0.032f, 0.008f}, {0.032f, 0.050f}, {0.026f, 0.062f},
                                          {0.019f, 0.068f}, {0.0165f, 0.075f}, {0.0165f, 0.100f}}, 28, true, false);
        // lock knob on the hub collar
        MeshBuilder k;
        knob(k, 0.011f, 0.016f, 10);
        addTo(m.b, k, translate({0.0165f, kHubY + 0.040f, 0.0f}) * rotZ(-90.0f));
        // column sections
        m.b.cylinder({0, kHubY + 0.020f, 0}, 0.0120f, kC1 - (kHubY + 0.020f), 24);
        m.b.cylinder({0, kC1 - 0.020f, 0}, 0.0105f, kC2 - (kC1 - 0.020f), 22);
        m.b.cylinder({0, kC2 - 0.020f, 0}, 0.0088f, kPoleTop - (kC2 - 0.020f), 20);
        m.emit(anod);
        // clamp collars with cam levers
        for (float y : {kC1, kC2}) {
            float r = (y < kC2 - 0.01f) ? 0.0175f : 0.0155f;
            m.b.cylinder({0, y - 0.016f, 0}, r, 0.034f, 24);
            m.b.roundedBox({r - 0.003f, y - 0.010f, -0.004f}, {r + 0.026f, y + 0.002f, 0.004f}, 0.002f, 1);
            m.b.roundedBox({r + 0.020f, y - 0.014f, -0.0045f}, {r + 0.028f, y + 0.012f, 0.0045f}, 0.002f, 1);
        }
        // hook-and-loop cable straps holding the USB cable against the column
        for (float y : {0.80f, 0.55f}) {
            m.b.lathe({0, y, 0}, {{0.0140f, 0.0f}, {0.0150f, 0.0f}, {0.0150f, 0.012f}, {0.0140f, 0.012f}}, 20, false, false);
            m.b.roundedBox({0.0130f, y - 0.001f, -0.005f}, {0.0215f, y + 0.0130f, 0.005f}, 0.0015f, 1);   // folded-over tail
        }
        m.emit(abs_);
    }

    // ---- Head: column adapter, swivel ball, bracket, tilt knobs ------------------------
    const float hy = kPoleTop;
    {
        m.b.cylinder({0, hy, 0}, 0.0115f, 0.014f, 20);
        m.b.sphere({0, hy + 0.024f, -0.004f}, 0.0155f, 16, 10);
        // bracket behind the bottom of the ring
        m.b.roundedBox({-0.020f, hy + 0.020f, -0.030f}, {0.020f, kRingY - kRo + 0.010f, -0.006f}, 0.004f, 2);
        m.emit(abs_);
        // tilt knobs on both sides of the bracket
        MeshBuilder k1, k2;
        knob(k1, 0.0105f, 0.014f, 10);
        knob(k2, 0.0105f, 0.014f, 10);
        addTo(m.b, k1, translate({0.019f, hy + 0.040f, -0.018f}) * rotZ(-90.0f));
        addTo(m.b, k2, translate({-0.019f, hy + 0.040f, -0.018f}) * rotZ(90.0f));
        m.emit(abs_);
        // screw heads
        MeshBuilder s;
        s.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0042f, 0.0f}, {0.0042f, 0.0022f}, {0.0f, 0.0025f}}, 10, false, true);
        addTo(m.b, s, translate({0.019f + 0.0145f, hy + 0.040f, -0.018f}) * rotZ(-90.0f));
        m.emit(steel);
    }

    // ---- The ring ----------------------------------------------------------------------
    {
        const int seg = 64;
        auto sweep = [&](const std::vector<vec2>& prof, bool dome) {
            // prof: (r, z); swept around the ring axis (z), seam at the bottom
            const int np = int(prof.size());
            m.b.sheet(seg, np - 1, [&](float s, float t) {
                float ph = -kPi * 0.5f + 2.0f * kPi * s;
                float f = t * (np - 1);
                int i = std::min(int(f), np - 2);
                float w = f - i;
                float r = prof[i].x + (prof[i + 1].x - prof[i].x) * w;
                float z = prof[i].y + (prof[i + 1].y - prof[i].y) * w;
                (void)dome;
                return vec3(std::cos(ph) * r, kRingY + std::sin(ph) * r, z);
            });
        };
        // black back housing: inner wall, back wall, outer wall (as one open channel)
        sweep({{kRi, 0.0040f}, {kRi, -0.0090f}, {kRi + 0.0015f, -0.0115f}, {kRi + 0.0045f, -0.0125f}, {kRo - 0.0045f, -0.0125f},
               {kRo - 0.0015f, -0.0115f}, {kRo, -0.0090f}, {kRo, 0.0040f}}, false);
        m.emit(abs_, true);
        // frosted diffuser: half-round cap on the channel
        std::vector<vec2> d;
        const int n = 10;
        for (int i = 0; i <= n; ++i) {
            float t = float(i) / n;
            d.push_back({kRi + 0.0015f + (kRo - kRi - 0.003f) * t, 0.0040f + 0.0125f * std::sin(kPi * t)});
        }
        sweep(d, true);
        m.emit(diffuser, true);
        // back of the housing: six screw heads, a small control plate with three touch dots at the bottom
        for (int i = 0; i < 6; ++i) {
            float a = 2.0f * kPi * (i + 0.5f) / 6.0f;
            MeshBuilder sc;
            sc.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0034f, 0.0f}, {0.0034f, 0.0012f}, {0.0f, 0.0016f}}, 10, false, true);
            addTo(m.b, sc, translate({std::cos(a) * (kRi + kRo) * 0.5f, kRingY + std::sin(a) * (kRi + kRo) * 0.5f, -0.0125f}) * rotX(-90.0f));
        }
        m.emit(steel);
        m.b.roundedBox({-0.022f, kRingY - kRo + 0.006f, -0.0132f}, {0.022f, kRingY - kRo + 0.0165f, -0.0120f}, 0.002f, 1);
        m.emit(padM);
        for (int i = 0; i < 3; ++i) {
            MeshBuilder dot;
            dot.cylinder({0, -0.0004f, 0}, 0.0032f, 0.0008f, 12);
            addTo(m.b, dot, translate({-0.012f + 0.012f * i, kRingY - kRo + 0.0112f, -0.0134f}) * rotX(90.0f));
        }
        m.emit(steel);
    }

    // ---- Phone clamp in the middle of the ring ----------------------------------------
    {
        const float cy = kRingY;
        // arm from the inner bottom of the ring up to the clamp, behind the diffuser plane
        m.b.roundedBox({-0.0055f, cy - kRi + 0.004f, -0.0125f}, {0.0055f, cy - 0.018f, -0.0025f}, 0.002f, 1);
        // clamp body
        m.b.roundedBox({-0.020f, cy - 0.018f, -0.0125f}, {0.020f, cy + 0.014f, 0.0100f}, 0.004f, 1);
        // spring rods
        m.b.tube({{-0.060f, cy + 0.001f, 0.0f}, {-0.016f, cy + 0.001f, 0.0f}}, 0.0035f, 8, true);
        m.b.tube({{0.016f, cy + 0.001f, 0.0f}, {0.060f, cy + 0.001f, 0.0f}}, 0.0035f, 8, true);
        // jaws
        m.b.roundedBox({-0.067f, cy - 0.022f, -0.010f}, {-0.058f, cy + 0.024f, 0.016f}, 0.003f, 1);
        m.b.roundedBox({0.058f, cy - 0.022f, -0.010f}, {0.067f, cy + 0.024f, 0.016f}, 0.003f, 1);
        m.emit(abs_);
        // rubber pads on the jaws
        m.b.roundedBox({-0.058f, cy - 0.018f, -0.006f}, {-0.0555f, cy + 0.020f, 0.012f}, 0.001f, 1);
        m.b.roundedBox({0.0555f, cy - 0.018f, -0.006f}, {0.058f, cy + 0.020f, 0.012f}, 0.001f, 1);
        m.b.roundedBox({-0.012f, cy - 0.020f, 0.0100f}, {0.012f, cy - 0.016f, 0.0112f}, 0.0008f, 1);
        m.emit(padM);
        // knurled thumb wheel on the clamp
        MeshBuilder k;
        knob(k, 0.0085f, 0.010f, 12);
        addTo(m.b, k, translate({0.0f, cy + 0.014f, 0.0f}));
        m.emit(abs_);
    }

    // ---- USB cable down the column, across the floor to a plug ---------------------------
    {
        std::vector<vec3> p = {{0.012f, kRingY - kRo + 0.004f, -0.032f}, {0.020f, hy + 0.010f, -0.030f}, {0.026f, 0.930f, -0.020f},
                               {0.020f, 0.850f, 0.016f}, {-0.014f, 0.780f, 0.022f}, {-0.012f, 0.700f, -0.022f}, {0.026f, 0.620f, -0.014f},
                               {0.030f, 0.540f, 0.022f}, {0.020f, 0.460f, 0.034f}, {0.060f, 0.330f, 0.060f}, {0.095f, 0.150f, 0.090f},
                               {0.135f, 0.012f, 0.120f}, {0.20f, 0.0026f, 0.170f}, {0.27f, 0.0026f, 0.255f}, {0.35f, 0.0026f, 0.225f},
                               {0.335f, 0.0026f, 0.130f}, {0.405f, 0.0026f, 0.105f}, {0.485f, 0.0026f, 0.185f}, {0.52f, 0.0026f, 0.285f},
                               {0.58f, 0.0026f, 0.360f}};
        m.b.tube(smooth(p, 4), 0.0020f, 5, true);
        m.emit(cable);
        // inline dimmer box on the cable, hanging below the head, with a little thumb wheel
        {
            MeshBuilder box, wheel;
            box.roundedBox({-0.0075f, -0.030f, -0.0055f}, {0.0075f, 0.030f, 0.0055f}, 0.003f, 2);
            wheel.cylinder({0, -0.0045f, 0}, 0.0085f, 0.009f, 14);
            mat4 xf = translate({0.028f, 0.505f, 0.020f}) * rotateY(0.5f);
            addTo(m.b, box, xf);
            m.emit(abs_);
            addTo(m.b, wheel, xf * translate({0.0f, 0.004f, 0.0f}) * rotX(90.0f) * translate({0, 0, 0}));
            m.emit(rubber);
        }
        // strain-relief boot where the cable leaves the ring housing
        m.b.lathe({0, 0, 0}, {{0.0030f, 0.0f}, {0.0052f, 0.0f}, {0.0048f, 0.012f}, {0.0034f, 0.024f}}, 10, false, false);
        m.b.transform(translate({0.012f, kRingY - kRo + 0.004f, -0.032f}) * rotX(180.0f));
        m.emit(rubber);
        // USB-A plug at the end
        MeshBuilder shell, metal;
        shell.roundedBox({-0.008f, 0.0f, -0.009f}, {0.008f, 0.0085f, 0.009f}, 0.0015f, 1);
        metal.box({-0.0062f, 0.0012f, 0.009f}, {0.0062f, 0.0060f, 0.021f});
        mat4 xf = translate({0.58f, 0.0f, 0.360f}) * rotateY(-0.35f) * translate({0, 0, 0.007f});
        addTo(m.b, shell, xf);
        m.emit(rubber);
        addTo(m.b, metal, xf);
        m.emit(steel);
    }
}
