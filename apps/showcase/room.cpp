// The showcase room: a replica of the owner's room (photos 2026-11-27), metres.
// Room space: +X along the window wall, +Z towards the window (the window wall is
// z = D), +Y up. The compass direction the window faces is a setting
// (RenderSettings::windowFacingDeg); the renderer rotates the sun into room space.
//
// Layout (owner's room, approximate until measured):
//   window wall  z = D : window + deep sill + two radiators, aquarium on the sill
//   desk wall    x = W : chest of drawers (near the door wall), desk, ring light
//   bed wall     x = 0 : bunk bed, wardrobe in the corner by the window wall
//   door wall    z = 0 : door near the desk corner, world map, clothes rack
// Furniture and objects are models (apps/showcase/models/*.cpp) placed by name;
// a model that does not exist yet is simply skipped.
#include "models/model.h"
#include "showcase.h"

using namespace d3;
using namespace d3::gfx;

namespace showcase {

namespace {

constexpr float W = 4.40f;   // along the window wall
constexpr float D = 3.20f;   // from the door wall to the window wall
constexpr float H = 2.65f;   // ceiling
constexpr float T = 0.20f;   // inner wall thickness
constexpr float TW = 0.45f;  // window wall thickness (outer wall)
// Window opening in the window wall (inner face at z = D)
constexpr float WX0 = 1.30f, WX1 = 3.50f, WY0 = 0.86f, WY1 = 2.36f;
// Door opening in the door wall
constexpr float DX0 = 3.05f, DX1 = 3.90f, DY1 = 2.05f;

Material mat(const char* name, vec3 albedo, float rough, float metal = 0.0f) {
    Material m;
    m.name = name;
    m.albedo = albedo;
    m.roughness = rough;
    m.metallic = metal;
    return m;
}

// Light laminate (pale birch/maple look), 1.38 x 0.19 m boards, seeded per board.
int laminateTexture(Scene& sc) {
    return sc.addTexture(
        "room/laminate",
        [](float u, float v) {
            // One texture tile = 4 board rows x 1 board length (1.38 m x 0.76 m).
            float rowF = v * 4.0f;
            int row = int(rowF);
            float off = float((row * 7) % 5) / 5.0f;
            float x = u + off;
            int board = int(std::floor(x * 1.0f)) + row * 13;
            float lx = x - std::floor(x), ly = rowF - row;
            float tone = noise2(float(board) * 3.1f, 0.5f, 77);
            float grain = fbm2(lx * 6.0f + board * 1.7f, ly * 60.0f, 78, 4);
            float streak = fbm2(lx * 1.5f + board, ly * 8.0f, 79, 3);
            vec3 base = srgb(222, 204, 172) * (0.92f + 0.12f * tone);
            vec3 dark = srgb(196, 172, 136);
            float k = clampf(0.35f * grain + 0.45f * streak - 0.25f, 0.0f, 1.0f);
            vec3 c = base * (1 - k) + dark * k;
            // Bevel seams between boards: thin darker lines.
            float seamX = std::fmin(lx, 1 - lx) * 1.38f, seamY = std::fmin(ly, 1 - ly) * 0.19f;
            float seam = std::fmin(seamX, seamY);
            if (seam < 0.0008f) c = c * 0.55f;
            float rough = 0.38f + 0.12f * grain;
            return vec4(c.x, c.y, c.z, rough);
        },
        [](float u, float v) {
            float rowF = v * 4.0f;
            int row = int(rowF);
            float x = u + float((row * 7) % 5) / 5.0f;
            float lx = x - std::floor(x), ly = rowF - row;
            float seam = std::fmin(std::fmin(lx, 1 - lx) * 1.38f, std::fmin(ly, 1 - ly) * 0.19f);
            float h = seam < 0.0012f ? 0.0f : 1.0f;
            h -= 0.05f * fbm2(lx * 6.0f, ly * 60.0f, 78, 3);
            return h;
        },
        2.0f);
}

// Wall paint: light blue, roller texture ("orange peel") in the normal map.
int paintTexture(Scene& sc) {
    return sc.addTexture(
        "room/paint-blue",
        [](float u, float v) {
            float n = fbm2(u * 64.0f, v * 64.0f, 11, 4, 64);
            float stain = fbm2(u * 6.0f, v * 6.0f, 12, 3, 6);
            vec3 c = srgb(170, 196, 222) * (0.97f + 0.05f * n - 0.03f * stain);
            return vec4(c.x, c.y, c.z, 0.82f + 0.08f * n);
        },
        [](float u, float v) { return fbm2(u * 160.0f, v * 160.0f, 13, 3, 160); }, 0.06f);
}

}  // namespace

void buildRoom(Scene& sc, uint64_t seed) {
    (void)seed;
    RoomInfo& R = sc.room;
    R.interiorMin = vec3(0, 0, 0);
    R.interiorMax = vec3(W, H, D);
    R.windowMin = vec3(WX0, WY0, D);
    R.windowMax = vec3(WX1, WY1, D);
    R.lampPos = vec3(W * 0.5f, H - 0.06f, D * 0.5f);
    R.lampRadius = 0.18f;
    R.lampLumens = 1800.0f;
    R.lampColor = vec3(1.0f, 0.80f, 0.60f);  // ~3000 K
    R.averageReflectance = 0.55f;            // light walls, white ceiling, light floor

    MeshBuilder b;
    // ---- Materials ----
    Material lam = mat("room/laminate", vec3(1.0f), 0.4f);
    lam.albedoTexture = laminateTexture(sc);
    lam.normalTexture = lam.albedoTexture;
    lam.uvScaleU = 1.0f / 1.38f;
    lam.uvScaleV = 1.0f / 0.76f;
    uint32_t floorM = sc.addMaterial(lam);
    Material paint = mat("room/paint-blue", vec3(1.0f), 0.85f);
    paint.albedoTexture = paintTexture(sc);
    paint.normalTexture = paint.albedoTexture;
    paint.uvScaleU = paint.uvScaleV = 1.0f / 1.5f;
    uint32_t wallM = sc.addMaterial(paint);
    uint32_t ceilM = sc.addMaterial(mat("room/ceiling", srgb(236, 236, 232), 0.9f));
    uint32_t trimM = sc.addMaterial(mat("room/trim-white", srgb(240, 240, 236), 0.45f));
    uint32_t revealM = sc.addMaterial(mat("room/reveal", srgb(238, 238, 234), 0.7f));
    uint32_t lampM = sc.addMaterial(mat("room/ceiling-lamp", srgb(250, 248, 240), 0.5f));
    R.lampMaterial = lampM;
    uint32_t facadeM = sc.addMaterial(mat("room/facade", srgb(190, 182, 168), 0.85f));
    uint32_t groundM = sc.addMaterial(mat("room/ground", srgb(70, 78, 52), 0.95f));
    uint32_t glassM = sc.addMaterial(mat("room/glass", vec3(1.0f), 0.0f));

    // ---- Shell ----
    auto add = [&](uint32_t m) { sc.add(b, m); };
    b.box({-T, -0.2f, -T}, {W + T, 0, D + TW}); add(floorM);
    b.box({-T, H, -T}, {W + T, H + 0.2f, D + TW}); add(ceilM);
    b.box({-T, 0, -T}, {0, H, D}); add(wallM);                 // bed wall
    b.box({W, 0, -T}, {W + T, H, D}); add(wallM);              // desk wall
    // door wall with the door opening
    b.box({0, 0, -T}, {DX0, H, 0}); add(wallM);
    b.box({DX1, 0, -T}, {W, H, 0}); add(wallM);
    b.box({DX0, DY1, -T}, {DX1, H, 0}); add(wallM);
    // window wall around the opening (thick outer wall)
    b.box({-T, 0, D}, {WX0, H, D + TW}); add(wallM);
    b.box({WX1, 0, D}, {W + T, H, D + TW}); add(wallM);
    b.box({WX0, 0, D}, {WX1, WY0, D + TW}); add(wallM);
    b.box({WX0, WY1, D}, {WX1, H, D + TW}); add(wallM);
    // Reveal (plastered window jambs) painted white: thin skins inside the opening
    b.box({WX0, WY0, D}, {WX0 + 0.01f, WY1, D + TW - 0.12f}); add(revealM);
    b.box({WX1 - 0.01f, WY0, D}, {WX1, WY1, D + TW - 0.12f}); add(revealM);
    b.box({WX0, WY1 - 0.01f, D}, {WX1, WY1, D + TW - 0.12f}); add(revealM);
    // Crown moulding: quarter-round-ish profile along all four walls
    // Crown moulding: concave quarter-round (cove) of radius 7.5 cm along each wall.
    auto crown = [&](vec3 a, vec3 c) {
        bool alongX = std::fabs(c.x - a.x) > std::fabs(c.z - a.z);
        float len = alongX ? std::fabs(c.x - a.x) : std::fabs(c.z - a.z);
        b.sheet(24, 6, [&](float s, float t) {
            const float r = 0.075f;
            float ang = t * 1.5707963f;
            float out = r - r * std::cos(ang);     // distance from the wall
            float yy = H - r * (1.0f - std::sin(ang));
            float along = s * len;
            if (alongX) return vec3(std::fmin(a.x, c.x) + along, yy, a.z + (a.z < 0.5f ? out : -out));
            return vec3(a.x + (a.x < 0.5f ? out : -out), yy, std::fmin(a.z, c.z) + along);
        });
        sc.add(b, trimM);
        sc.draws.back().twoSided = true;
    };
    crown({0, 0, 0}, {W, 0, 0});
    crown({0, 0, D}, {W, 0, D});
    crown({0, 0, 0}, {0, 0, D});
    crown({W, 0, 0}, {W, 0, D});
    // Baseboards (laminate-matching skirting, 6 cm)
    uint32_t skirtM = sc.addMaterial(mat("room/skirting", srgb(214, 196, 166), 0.45f));
    b.roundedBox({0, 0, 0}, {DX0, 0.06f, 0.012f}, 0.003f); add(skirtM);
    b.roundedBox({DX1, 0, 0}, {W, 0.06f, 0.012f}, 0.003f); add(skirtM);
    b.roundedBox({0, 0, 0}, {0.012f, 0.06f, D}, 0.003f); add(skirtM);
    b.roundedBox({W - 0.012f, 0, 0}, {W, 0.06f, D}, 0.003f); add(skirtM);
    // Ceiling light: flat round fixture
    b.lathe(vec3(R.lampPos.x, H - 0.07f, R.lampPos.z), {{0.0f, 0.0f}, {0.20f, 0.0f}, {0.22f, 0.03f}, {0.22f, 0.07f}}, 48, true, false);
    sc.add(b, lampM, DrawKind::Opaque, false);

    // ---- Window glass (a window model may add frames and sashes) ----
    b.quad({WX0, WY0, D + 0.25f}, {WX1 - WX0, 0, 0}, {0, WY1 - WY0, 0});
    sc.add(b, glassM, DrawKind::Glass, false);

    // ---- Outside: building and street ----
    b.box({-40, -12.05f, -20}, {40, -12.0f, 60}); sc.add(b, groundM, DrawKind::Opaque, false);
    b.box({-12, -12, -10}, {-T, 14, D + TW}); sc.add(b, facadeM);
    b.box({W + T, -12, -10}, {16, 14, D + TW}); sc.add(b, facadeM);
    b.box({-T, -12, -10}, {W + T, -0.2f, D + TW}); sc.add(b, facadeM);
    b.box({-T, H + 0.2f, -10}, {W + T, 14, D + TW}); sc.add(b, facadeM);

    // ---- Furniture and objects (models; missing ones are skipped) ----
    struct P { const char* name; mat4 xf; };
    const P items[] = {
        // window wall
        {"window_unit", trs({(WX0 + WX1) * 0.5f, WY0, D + 0.25f}, 180.0f)},
        {"window_sill", trs({(WX0 + WX1) * 0.5f, WY0 - 0.04f, D}, 180.0f)},
        {"radiator_long", trs({2.95f, 0.12f, D - 0.06f}, 180.0f)},
        {"radiator_short", trs({1.85f, 0.12f, D - 0.06f}, 180.0f)},
        {"zebra_blind", trs({(WX0 + WX1) * 0.5f, WY1 + 0.20f, D - 0.06f}, 180.0f)},
        {"aquarium", trs({1.70f, WY0 + 0.02f, D + 0.10f}, 180.0f)},
        {"sill_clutter", trs({2.75f, WY0 + 0.02f, D + 0.08f}, 180.0f)},
        {"bluetooth_speaker", trs({1.32f + 0.08f, WY0 + 0.02f, D - 0.05f}, 180.0f)},
        // desk wall
        {"chest_of_drawers", trs({W - 0.24f, 0, 0.75f}, -90.0f)},
        {"kids_desk", trs({W - 0.36f, 0, 1.95f}, -90.0f)},
        {"desk_clutter", trs({W - 0.36f, 0.76f, 1.95f}, -90.0f)},
        {"bentwood_chair", trs({W - 1.05f, 0, 2.05f}, -110.0f)},
        {"ring_light", trs({W - 0.55f, 0, D - 0.45f}, -135.0f)},
        {"cardboard_boxes", trs({W - 0.30f, 0.80f, 0.70f}, -90.0f)},
        // bed wall
        {"bunk_bed", trs({0.47f, 0, 1.20f}, 90.0f)},
        {"wardrobe", trs({0.31f, 0, D - 0.48f}, 90.0f)},
        {"wooden_stool", trs({0.85f, 0, D - 0.18f}, 180.0f)},
        // door wall
        {"interior_door", trs({(DX0 + DX1) * 0.5f, 0, 0}, 0.0f)},
        {"world_map_poster", trs({1.75f, 1.25f, 0.005f}, 0.0f)},
        {"clothes_rack", trs({1.65f, 0, 0.42f}, 0.0f)},
        {"valet_stand", trs({0.80f, 0, 0.30f}, 0.0f)},
        // floor
        {"play_rug", trs({2.30f, 0, 1.55f}, 90.0f)},
        {"floor_clutter", trs({1.40f, 0, 0.75f}, 0.0f)},
    };
    uint64_t s = 1;
    for (const P& p : items) placeModel(sc, p.name, p.xf, s++);

    sc.shadowCenter = vec3(W * 0.5f, 1.2f, D * 0.5f + 0.3f);
    sc.shadowRadius = 5.5f;
}

// Studio for checking a single model: an 8 x 8 m neutral room with a big south
// window and a ceiling lamp. The model stands in the middle with its front (+Z in model
// space) turned towards +X, so the window light comes from its side.
void buildModelStudio(Scene& sc, const std::string& model) {
    sc = Scene{};
    const float SW = 8.0f, SD = 8.0f, SH = 3.2f, X0 = 2.5f, X1 = 5.5f, Y0 = 0.8f, Y1 = 2.6f;
    RoomInfo& R = sc.room;
    R.interiorMin = vec3(0, 0, 0);
    R.interiorMax = vec3(SW, SH, SD);
    R.windowMin = vec3(X0, Y0, SD);
    R.windowMax = vec3(X1, Y1, SD);
    R.lampPos = vec3(SW * 0.5f, SH - 0.1f, SD * 0.5f);
    R.lampRadius = 0.15f;
    R.lampLumens = 2500.0f;
    R.lampColor = vec3(1.0f, 0.85f, 0.70f);
    R.averageReflectance = 0.5f;
    MeshBuilder b;
    uint32_t floorM = sc.addMaterial(mat("studio/floor", srgb(150, 150, 146), 0.6f));
    uint32_t wallM = sc.addMaterial(mat("studio/wall", srgb(205, 205, 200), 0.9f));
    uint32_t lampM = sc.addMaterial(mat("studio/lamp", srgb(250, 248, 240), 0.5f));
    uint32_t glassM = sc.addMaterial(mat("studio/glass", vec3(1.0f), 0.0f));
    R.lampMaterial = lampM;
    const float t = 0.2f;
    b.box({-t, -0.2f, -t}, {SW + t, 0, SD + t}); sc.add(b, floorM);
    b.box({-t, SH, -t}, {SW + t, SH + 0.2f, SD + t}); sc.add(b, wallM);
    b.box({-t, 0, -t}, {0, SH, SD}); sc.add(b, wallM);
    b.box({SW, 0, -t}, {SW + t, SH, SD}); sc.add(b, wallM);
    b.box({0, 0, -t}, {SW, SH, 0}); sc.add(b, wallM);
    b.box({-t, 0, SD}, {X0, SH, SD + t}); sc.add(b, wallM);
    b.box({X1, 0, SD}, {SW + t, SH, SD + t}); sc.add(b, wallM);
    b.box({X0, 0, SD}, {X1, Y0, SD + t}); sc.add(b, wallM);
    b.box({X0, Y1, SD}, {X1, SH, SD + t}); sc.add(b, wallM);
    b.sphere(R.lampPos, 0.1f, 24, 12); sc.add(b, lampM, DrawKind::Opaque, false);
    b.quad({X0, Y0, SD + 0.1f}, {X1 - X0, 0, 0}, {0, Y1 - Y0, 0}); sc.add(b, glassM, DrawKind::Glass, false);
    placeModel(sc, model, trs({SW * 0.5f, 0, SD * 0.5f}, 90.0f), 1);
    sc.shadowCenter = vec3(SW * 0.5f, 1.0f, SD * 0.5f);
    sc.shadowRadius = 4.5f;
}

}  // namespace showcase
