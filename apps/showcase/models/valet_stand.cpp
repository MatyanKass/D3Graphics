// Black lacquered wooden suit valet next to the clothes rack: 0.45 x 1.05 x 0.40 m.
// Two posts on runner feet, shoulder yoke on top, trouser bar, a small tray and a lower
// shelf; a khaki canvas shoulder bag hangs from the yoke by its strap.
#include "model.h"

namespace {
using namespace showcase;

// Black lacquer over wood: dark glossy surface, faint grain, brownish wear spots and
// rubbed (rougher) areas. Tileable.
vec4 lacquerAlbedo(float u, float v) {
    float grain = fbm2(u * 4.0f, v * 70.0f, 901, 3, 0);
    float wear = fbm2(u * 6.0f, v * 6.0f, 902, 4, 6);
    float rub = std::max(0.0f, (wear - 0.60f) * 3.0f);
    vec3 black = vec3(0.020f, 0.018f, 0.018f) * (0.75f + 0.6f * grain);
    vec3 wood = srgb(70, 44, 28) * 0.35f;
    float bare = std::max(0.0f, (wear - 0.80f) * 6.0f);
    vec3 c = black * (1 - std::min(bare, 1.0f)) + wood * std::min(bare, 1.0f);
    float dust = std::max(0.0f, noise2(u * 90.0f, v * 90.0f, 903, 90) - 0.86f) * 5.0f;   // dust / scuff specks
    c = c + vec3(0.05f, 0.048f, 0.045f) * std::min(dust, 1.0f);
    float r = 0.20f + 0.12f * grain + 0.35f * std::min(rub, 1.0f) + 0.25f * std::min(dust, 1.0f);
    return vec4(c.x, c.y, c.z, r);
}
float lacquerHeight(float u, float v) {
    return 0.5f + 0.25f * fbm2(u * 4.0f, v * 70.0f, 901, 3, 0) + 0.1f * fbm2(u * 6.0f, v * 6.0f, 902, 4, 6);
}
vec4 canvasAlbedo(float u, float v) {
    const float N = 48.0f;
    float tu = u * N, tv = v * N;
    float fu = tu - std::floor(tu), fv = tv - std::floor(tv);
    int cell = (int(std::floor(tu)) + int(std::floor(tv))) & 1;
    float t = cell ? 0.5f + 0.5f * std::sin(fu * 3.14159f) : 0.5f + 0.5f * std::sin(fv * 3.14159f);
    float n = fbm2(u * 16.0f, v * 16.0f, 911, 3, 16);
    float a = 0.78f + 0.14f * t + 0.14f * n;
    return vec4(a, a, a, 0.9f);
}
float canvasHeight(float u, float v) {
    const float N = 48.0f;
    float tu = u * N, tv = v * N;
    float fu = tu - std::floor(tu), fv = tv - std::floor(tv);
    int cell = (int(std::floor(tu)) + int(std::floor(tv))) & 1;
    return 0.5f + 0.35f * (cell ? std::sin(fu * 3.14159f) : std::sin(fv * 3.14159f));
}
}  // namespace

D3_MODEL(valet_stand, "Black lacquered suit valet stand with a khaki shoulder bag", 0.45f, 1.05f, 0.44f) {
    using namespace showcase;
    Material lk;
    lk.name = "valet_stand/lacquer";
    lk.albedo = vec3(1.0f);
    lk.albedoTexture = m.texture("valet_stand/lacquer", lacquerAlbedo, lacquerHeight, 0.12f);
    lk.normalTexture = lk.albedoTexture;
    lk.uvScaleU = 1.0f / 0.5f; lk.uvScaleV = 1.0f / 0.5f;
    uint32_t lacquer = m.material(lk);

    Material ck;
    ck.name = "valet_stand/canvas";
    ck.albedo = srgb(138, 120, 70);
    ck.albedoTexture = m.texture("valet_stand/canvas", canvasAlbedo, canvasHeight, 0.5f);
    ck.normalTexture = ck.albedoTexture;
    ck.uvScaleU = ck.uvScaleV = 1.0f / 0.08f;
    uint32_t canvas = m.material(ck);
    Material nk = ck;
    nk.name = "valet_stand/knit";
    nk.albedo = srgb(16, 16, 18);
    nk.roughness = 0.95f;
    uint32_t knit = m.material(nk);
    Material bk; bk.name = "valet_stand/brass"; bk.albedo = vec3(0.65f, 0.5f, 0.22f); bk.metallic = 1.0f; bk.roughness = 0.3f;
    uint32_t brass = m.material(bk);
    Material fk; fk.name = "valet_stand/felt"; fk.albedo = srgb(22, 20, 20); fk.roughness = 0.95f;
    uint32_t felt = m.material(fk);
    Material sk; sk.name = "valet_stand/strap"; sk.albedo = srgb(96, 90, 56); sk.roughness = 0.85f;
    uint32_t strapM = m.material(sk);
    Material rk; rk.name = "valet_stand/rope"; rk.albedo = srgb(110, 100, 70); rk.roughness = 0.9f;
    uint32_t rope = m.material(rk);

    const float PX = 0.195f, PZ = -0.09f;
    // ---- curved runner feet (upturned ends, like a sleigh), felt pads, a back stretcher ----
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        std::vector<vec3> run;
        const int n = 20;
        for (int k = 0; k <= n; ++k) {
            float t = float(k) / n * 2.0f - 1.0f;           // -1..1 along z
            float z = t * 0.225f;
            float lift = std::pow(std::abs(t), 8.0f);
            run.push_back({sx * PX, 0.021f + 0.050f * lift, z});
        }
        m.b.tube(run, 0.0155f, 12);
        // turned post: swelling near the top, ball finial
        m.b.lathe({sx * PX, 0.035f, PZ}, {{0.0150f, 0.0f}, {0.0150f, 0.030f}, {0.0108f, 0.060f}, {0.0100f, 0.55f}, {0.0118f, 0.62f},
                                          {0.0136f, 0.70f}, {0.0136f, 0.78f}, {0.0112f, 0.835f}, {0.0128f, 0.845f}, {0.0128f, 0.862f}, {0.0100f, 0.870f}}, 14);
        m.b.sphere({sx * PX, 0.035f + 0.895f, PZ}, 0.0185f, 16, 10);
    }
    m.b.tube({{-PX, 0.080f, PZ}, {PX, 0.080f, PZ}}, 0.0085f, 8);        // low stretcher (joins the runners)
    m.b.tube({{-PX, 0.170f, PZ}, {PX, 0.170f, PZ}}, 0.0085f, 8);
    // lower shelf: board with a raised back and side lips, resting on two rails
    const float sy = 0.30f;
    m.b.roundedBox({-PX - 0.012f, sy, -0.115f}, {PX + 0.012f, sy + 0.014f, 0.145f}, 0.004f, 3);
    m.b.roundedBox({-PX - 0.012f, sy + 0.010f, -0.115f}, {PX + 0.012f, sy + 0.032f, -0.100f}, 0.003f, 2);
    m.b.roundedBox({-PX - 0.012f, sy + 0.010f, -0.115f}, {-PX - 0.0f, sy + 0.030f, 0.145f}, 0.003f, 2);
    m.b.roundedBox({PX - 0.0f, sy + 0.010f, -0.115f}, {PX + 0.012f, sy + 0.030f, 0.145f}, 0.003f, 2);
    m.b.roundedBox({-PX, sy - 0.020f, -0.085f}, {PX, sy, -0.070f}, 0.003f, 2);      // apron under the board
    // top rail (a little longer than the post spacing), then centre stem up to the yoke
    m.b.roundedBox({-PX - 0.030f, 0.880f, PZ - 0.015f}, {PX + 0.030f, 0.912f, PZ + 0.015f}, 0.0075f, 3);
    m.b.roundedBox({-0.017f, 0.905f, PZ - 0.012f}, {0.017f, 1.000f, PZ + 0.012f}, 0.005f, 3);
    // trouser bar with arms to the posts
    const float by = 0.70f;
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        m.b.roundedBox({sx * PX - 0.012f, by - 0.014f, PZ - 0.012f}, {sx * PX + 0.012f, by + 0.014f, PZ + 0.012f}, 0.004f, 2);   // block on the post
        m.b.tube({{sx * PX, by, PZ}, {sx * PX, by, 0.055f}}, 0.0088f, 8);
    }
    m.b.tube({{-PX, by, 0.055f}, {PX, by, 0.055f}}, 0.0105f, 10);
    // shoulder yoke: stem then a curved bar with drooping ends
    m.b.tube({{0.0f, 0.995f, PZ}, {0.0f, 1.012f, -0.04f}, {0.0f, 1.030f, 0.0f}}, 0.012f, 8);
    {
        std::vector<vec3> arch;
        const int n = 18;
        for (int i = 0; i <= n; ++i) {
            float t = float(i) / n * 2.0f - 1.0f;           // -1 .. 1
            float x = t * 0.225f;
            float y = 1.032f + 0.024f * (1.0f - t * t) - 0.058f * std::pow(std::abs(t), 3.0f);
            arch.push_back({x, y, 0.004f * (1.0f - t * t)});
        }
        m.b.tube(arch, 0.0115f, 10);
    }
    m.emit(lacquer);
    // felt pads under the runner ends
    for (int i = 0; i < 2; ++i)
        for (int k = 0; k < 2; ++k) m.b.cylinder({(i ? PX : -PX), 0.0f, (k ? 0.145f : -0.145f)}, 0.0130f, 0.0045f, 12);
    m.emit(felt);

    // brass hinge pins / screws on the arm blocks and rail ends
    for (int i = 0; i < 2; ++i) {
        float sx = i ? 1.0f : -1.0f;
        for (int k = 0; k < 2; ++k) {
            MeshBuilder c;
            c.cylinder({0, 0, 0}, 0.0042f, 0.003f, 8);
            c.transform(translate({sx * (PX + 0.012f), by, PZ + (k ? 0.006f : -0.006f)}) * rotZ(sx > 0 ? -90.0f : 90.0f));
            m.b.append(c);
        }
        m.b.cylinder({sx * (PX + 0.030f), 0.8965f, PZ + 0.015f}, 0.0040f, 0.002f, 8);
    }
    m.emit(brass);

    // ---- khaki canvas shoulder bag: crumpled pouch, flap with a buckle, long single strap with a knotted tail ----
    {
        const float bx = -0.045f, bTop = 0.80f, bz = 0.045f;
        m.b.sheet(34, 22, [=](float s, float t) {
            float a = s * 6.28318f;
            float ca = std::cos(a), sa = std::sin(a);
            float px = std::copysign(std::pow(std::abs(ca), 0.6f), ca);
            float pz = std::copysign(std::pow(std::abs(sa), 0.6f), sa);
            float bulge = 1.0f + 0.45f * std::sin(3.14159f * t) * 0.8f;
            float n = fbm2(s * 8.0f, t * 6.0f, 921, 3, 8);
            float k = 1.0f + 0.34f * (n - 0.5f);
            float w = 0.100f * (0.90f + 0.12f * t) * k, d = 0.046f * bulge * k;
            return vec3(bx + w * px, bTop - 0.19f + t * 0.19f, bz + d * pz);
        });
        // flap: folds over the opening, rounded corners, slightly wrinkled
        m.b.sheet(18, 12, [=](float s, float t) {
            float x = bx - 0.108f + 0.216f * s;
            float round = 1.0f - 0.25f * std::pow(std::abs(2 * s - 1), 4.0f) * t;
            float y = bTop + 0.012f - 0.125f * t * round;
            float z = bz + 0.050f + 0.016f * t + 0.006f * (fbm2(s * 6.0f, t * 4.0f, 922, 3) - 0.5f) - 0.006f * std::sin(3.14159f * s) * t;
            return vec3(x, y, z);
        });
        m.emit(canvas, true);
        // bottom
        m.b.roundedBox({bx - 0.092f, bTop - 0.198f, bz - 0.040f}, {bx + 0.092f, bTop - 0.185f, bz + 0.040f}, 0.006f, 2);
        m.emit(canvas);
        // strap: wide flat band over the left arm of the yoke, down behind to the far bag corner
        std::vector<vec3> sp = {{bx - 0.095f, bTop - 0.010f, bz + 0.010f}, {bx - 0.110f, 0.90f, 0.020f}, {-0.165f, 1.000f, 0.012f},
                                {-0.175f, 1.062f, 0.0f}, {-0.185f, 1.040f, -0.020f}, {-0.150f, 0.96f, -0.025f},
                                {bx + 0.085f, bTop - 0.010f, bz - 0.010f}};
        {
            // ribbon with the width across the strap (mostly along X near the yoke)
            const int cnt = int(sp.size());
            auto at = [&](float t) {
                float f = t * float(cnt - 1);
                int i = std::min(cnt - 2, int(f));
                float u = f - float(i);
                vec3 p0 = sp[size_t(std::max(0, i - 1))], p1 = sp[size_t(i)], p2 = sp[size_t(i + 1)], p3 = sp[size_t(std::min(cnt - 1, i + 2))];
                float u2 = u * u, u3 = u2 * u;
                return (p1 * 2.0f + (p2 - p0) * u + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * u2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * u3) * 0.5f;
            };
            m.b.sheet(2, 46, [=](float s, float t) { return at(t) + vec3(1, 0, 0.2f) * ((s - 0.5f) * 0.022f); });
        }
        m.emit(strapM, true);
        // knotted rope tail hanging from the bag bottom
        m.b.tube({{bx + 0.020f, bTop - 0.19f, bz}, {bx + 0.026f, bTop - 0.24f, bz + 0.006f}, {bx + 0.020f, bTop - 0.285f, bz + 0.004f}}, 0.0028f, 6);
        m.b.sphere({bx + 0.021f, bTop - 0.262f, bz + 0.006f}, 0.0065f, 8, 6);
        m.b.tube({{bx + 0.020f, bTop - 0.285f, bz + 0.004f}, {bx + 0.014f, bTop - 0.35f, bz + 0.002f}, {bx + 0.018f, bTop - 0.42f, bz}}, 0.0022f, 5);
        m.emit(rope);
        // buckle on the flap
        m.b.roundedBox({bx - 0.014f, bTop - 0.138f, bz + 0.066f}, {bx + 0.014f, bTop - 0.108f, bz + 0.0705f}, 0.0015f, 2);
        m.emit(brass);
    }

    // ---- a black knit garment (trousers / socks) dropped on the floor in front of the stand ----
    m.b.sheet(34, 14, [](float s, float t) {
        float x = -0.20f + 0.40f * s + 0.03f * (fbm2(s * 4.0f, t * 3.0f, 931, 3) - 0.5f);
        float zc = 0.26f + 0.04f * std::sin(s * 6.0f);
        float w = 0.085f * (0.55f + 0.7f * std::sin(3.14159f * std::min(1.0f, s * 1.1f)) * (0.6f + 0.6f * fbm2(s * 3.0f, 1.0f, 932, 2)));
        float z = zc + (t - 0.5f) * 2.0f * w;
        float edge = std::min(t, 1.0f - t);
        float y = 0.003f + 0.018f * std::pow(fbm2(s * 9.0f, t * 6.0f, 933, 4), 2.0f) * (0.3f + 0.7f * std::min(1.0f, edge * 6.0f))
                  + (s > 0.45f && s < 0.62f ? 0.020f * std::sin((s - 0.45f) / 0.17f * 3.14159f) : 0.0f);
        return vec3(x, y, z);
    });
    m.emit(knit, true);
}
