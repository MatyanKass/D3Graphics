// The showcase room: an almost empty room (window, radiators, door) that exists for
// its light, with a lab table and a glass tray of water in the middle. Metres.
// Room space: +X along the window wall, +Z towards the window (the window wall is
// z = D), +Y up. The compass direction the window faces is a setting
// (RenderSettings::windowFacingDeg); the renderer rotates the sun into room space.
//
// Models are placed by name (apps/showcase/models/*.cpp); a missing one is skipped.
#include <algorithm>
#include <cmath>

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
// Lab table with the water tray: near the window, in the sun patch
constexpr float kLabTableX = 7.0f, kLabTableZ = 7.5f;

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
            float rough = 0.24f + 0.10f * grain;  // lacquered laminate: clear sheen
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

// Wall paint: warm off-white (greige), roller texture ("orange peel") in the normal map.
int paintTexture(Scene& sc) {
    return sc.addTexture(
        "room/paint",
        [](float u, float v) {
            float n = fbm2(u * 64.0f, v * 64.0f, 11, 4, 64);
            float stain = fbm2(u * 6.0f, v * 6.0f, 12, 3, 6);
            vec3 c = srgb(216, 207, 192) * (0.97f + 0.05f * n - 0.03f * stain);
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
    R.windowGlassZ = D + 0.25f;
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
    Material paint = mat("room/paint", vec3(1.0f), 0.85f);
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
    // Skirting: 70 x 16 mm laminate-matching PVC profile with a rounded top edge, a
    // decorative groove and a cable channel, swept along each wall. Inner corners get
    // corner caps, the ends at the door casing get end caps.
    {
        Material sk = mat("room/skirting", vec3(1.0f), 0.42f);
        sk.albedoTexture = sc.addTexture(
            "room/skirting-print",
            [](float u, float v) {
                // Wood print along the profile (u = along the wall in metres-ish, v = across)
                float g = fbm2(u * 3.0f, v * 40.0f, 91, 4, 0);
                float s2 = fbm2(u * 0.8f, v * 6.0f, 92, 3, 0);
                vec3 c = srgb(220, 202, 170) * (0.93f + 0.1f * g) * (0.97f + 0.06f * s2);
                return vec4(c.x, c.y, c.z, 0.38f + 0.08f * g);
            });
        sk.uvScaleU = 1.0f / 2.5f;
        sk.uvScaleV = 1.0f / 0.07f;
        uint32_t skirtM = sc.addMaterial(sk);
        // Profile in (distance from wall d, height y), from the floor at the front, up the
        // face, over the rounded top, back to the wall.
        std::vector<vec2> prof;
        prof.push_back({0.016f, 0.0006f});  // a hair above the floor plane: no z-fighting
        prof.push_back({0.016f, 0.040f});
        prof.push_back({0.0135f, 0.041f});   // groove
        prof.push_back({0.0135f, 0.044f});
        prof.push_back({0.016f, 0.045f});
        prof.push_back({0.016f, 0.056f});
        for (int i = 1; i <= 6; ++i) {        // rounded top edge, r = 9 mm
            float a = float(i) / 6.0f * 1.5707963f;
            prof.push_back({0.007f + 0.009f * std::cos(a), 0.061f + 0.009f * std::sin(a)});
        }
        prof.push_back({0.0006f, 0.070f});  // stop just short of the wall: no z-fighting
        // Sweep along a wall: start point a (on the wall base), direction along the wall,
        // inward normal n (into the room), length L.
        auto sweep = [&](vec3 a, vec3 along, vec3 n, float L) {
            int np = int(prof.size());
            b.sheet(1, np - 1, [&](float s, float t) {
                float fi = t * float(np - 1);
                int i0 = std::min(int(fi), np - 2);
                float f = fi - float(i0);
                vec2 q{prof[i0].x + (prof[i0 + 1].x - prof[i0].x) * f, prof[i0].y + (prof[i0 + 1].y - prof[i0].y) * f};
                return a + along * (s * L) + n * (q.x + 0.0004f) + vec3(0, q.y, 0);
            });
            // End caps (flat, slightly inset look comes from the profile itself)
            for (int e = 0; e < 2; ++e) {
                vec3 o = a + along * (e ? L : 0.0f);
                for (int i = 0; i + 1 < np; ++i) {
                    vec3 p0 = o + n * prof[i].x + vec3(0, prof[i].y, 0);
                    vec3 p1 = o + n * prof[i + 1].x + vec3(0, prof[i + 1].y, 0);
                    vec3 base = o + vec3(0, prof[i].y, 0);
                    vec3 base1 = o + vec3(0, prof[i + 1].y, 0);
                    MeshBuilder cap;
                    cap.quad(base, p0 - base, base1 - base);
                    (void)p1;
                    b.append(cap);
                }
            }
            sc.add(b, skirtM);
            sc.draws.back().twoSided = true;
        };
        sweep({0, 0, 0}, {1, 0, 0}, {0, 0, 1}, DX0 - 0.07f);            // door wall, left of the door casing
        sweep({DX1 + 0.07f, 0, 0}, {1, 0, 0}, {0, 0, 1}, W - DX1 - 0.07f);
        sweep({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, D);                       // bed wall
        sweep({W, 0, 0}, {0, 0, 1}, {-1, 0, 0}, D);                      // desk wall
        sweep({0, 0, D}, {1, 0, 0}, {0, 0, -1}, W);                      // window wall
        // Inner corner caps: small rounded blocks hiding the mitre
        const vec3 corners[4] = {{0, 0, 0}, {W, 0, 0}, {0, 0, D}, {W, 0, D}};
        for (const vec3& c : corners) {
            float sx = c.x < 0.5f ? 1.0f : -1.0f, sz = c.z < 0.5f ? 1.0f : -1.0f;
            vec3 mn(std::fmin(c.x, c.x + sx * 0.022f), 0.0f, std::fmin(c.z, c.z + sz * 0.022f));
            vec3 mx(std::fmax(c.x, c.x + sx * 0.022f), 0.074f, std::fmax(c.z, c.z + sz * 0.022f));
            b.roundedBox(mn, mx, 0.004f, 2);
            sc.add(b, skirtM);
        }
    }

    // Ceiling light: flat round fixture
    b.lathe(vec3(R.lampPos.x, H - 0.07f, R.lampPos.z), {{0.0f, 0.0f}, {0.20f, 0.0f}, {0.22f, 0.03f}, {0.22f, 0.07f}}, 48, true, false);
    sc.add(b, lampM, DrawKind::Opaque, false);

    // ---- Window glass (a window model may add frames and sashes) ----
    b.quad({WX0, WY0, D + 0.25f}, {WX1 - WX0, 0, 0}, {0, WY1 - WY0, 0});
    sc.add(b, glassM, DrawKind::Glass, false);

    // ---- Outside: our building, the street, houses across it, street lights ----
    b.box({-60, -12.05f, -20}, {60, -12.0f, 120}); sc.add(b, groundM, DrawKind::Opaque, false);
    {
        uint32_t asphaltM = sc.addMaterial(mat("room/asphalt", srgb(52, 52, 54), 0.85f));
        b.box({-60, -12.0f, 14}, {60, -11.98f, 24}); sc.add(b, asphaltM, DrawKind::Opaque, false);
        Material fa = mat("room/houses-a", srgb(196, 186, 170), 0.85f);
        fa.pattern = Pattern::Facade; fa.seed = 31;
        Material fb = mat("room/houses-b", srgb(150, 158, 170), 0.85f);
        fb.pattern = Pattern::Facade; fb.seed = 47;
        uint32_t ha = sc.addMaterial(fa), hb = sc.addMaterial(fb);
        struct Hs { float x0, x1, z0, z1, h; uint32_t m; };
        const Hs houses[] = {{-40, -12, 30, 44, 27, ha}, {-8, 18, 32, 46, 30, hb}, {22, 50, 30, 42, 24, ha},
                             {-30, 0, 62, 76, 45, hb}, {8, 40, 66, 80, 39, ha}};
        for (const Hs& h : houses) { b.box({h.x0, -12, h.z0}, {h.x1, -12 + h.h, h.z1}); sc.add(b, h.m, DrawKind::Opaque, false); }
        // Street lights: poles and warm emissive lamp heads (~20 000 cd/m2 sodium-ish LED)
        uint32_t poleM = sc.addMaterial(mat("room/pole", srgb(70, 72, 74), 0.5f, 0.0f));
        Material lampHead = mat("room/street-lamp", srgb(250, 240, 220), 0.4f);
        lampHead.emission = vec3(26000.0f, 20000.0f, 13000.0f);
        uint32_t headM = sc.addMaterial(lampHead);
        for (int i = 0; i < 5; ++i) {
            float x = -32.0f + i * 16.0f;
            b.cylinder({x, -12.0f, 25.0f}, 0.08f, 8.0f, 10); sc.add(b, poleM, DrawKind::Opaque, false);
            b.roundedBox({x - 0.35f, -4.15f, 24.6f}, {x + 0.35f, -4.0f, 25.1f}, 0.03f, 2); sc.add(b, headM, DrawKind::Opaque, false);
        }
    }
    // Corridor behind the door: a short dim hall so the opening never shows the void
    {
        uint32_t hallM = sc.addMaterial(mat("room/hall", srgb(200, 190, 172), 0.85f));
        b.box({DX0 - 1.0f, -0.2f, -1.6f - T}, {DX1 + 1.0f, 0.0f, -T}); sc.add(b, floorM);
        b.box({DX0 - 1.0f, H, -1.6f - T}, {DX1 + 1.0f, H + 0.2f, -T}); sc.add(b, ceilM);
        b.box({DX0 - 1.0f, 0, -1.8f - T}, {DX1 + 1.0f, H, -1.6f - T}); sc.add(b, hallM);
        b.box({DX0 - 1.2f, 0, -1.6f - T}, {DX0 - 1.0f, H, -T}); sc.add(b, hallM);
        b.box({DX1 + 1.0f, 0, -1.6f - T}, {DX1 + 1.2f, H, -T}); sc.add(b, hallM);
    }
    b.box({-12, -12, -10}, {-T, 14, D + TW}); sc.add(b, facadeM);
    b.box({W + T, -12, -10}, {16, 14, D + TW}); sc.add(b, facadeM);
    b.box({-T, -12, -10}, {W + T, -0.2f, D + TW}); sc.add(b, facadeM);
    b.box({-T, H + 0.2f, -10}, {W + T, 14, D + TW}); sc.add(b, facadeM);

    // ---- Furniture and objects (models; missing ones are skipped) ----
    // The room is a quiet backdrop for the light: window, sill, radiators, door. In the
    // middle stands a lab table with a glass tray of water (D3Physics).
    struct P { const char* name; mat4 xf; };
    const P items[] = {
        {"window_unit", trs({(WX0 + WX1) * 0.5f, WY0, D + 0.25f}, 180.0f)},
        {"window_sill", trs({(WX0 + WX1) * 0.5f, WY0 - 0.04f, D}, 180.0f)},
        {"radiator_long", trs({2.95f, 0.12f, D - 0.06f}, 180.0f)},
        {"radiator_short", trs({1.85f, 0.12f, D - 0.06f}, 180.0f)},
        {"interior_door", trs({(DX0 + DX1) * 0.5f, 0, 0}, 0.0f)},
        {"lab_table", trs({kLabTableX, 0, kLabTableZ}, 0.0f)},
        {"water_tank", trs({kLabTableX, 0.75f + 0.0016f, kLabTableZ}, 0.0f)},
    };
    uint64_t s = 1;
    for (const P& p : items) placeModel(sc, p.name, p.xf, s++);

    sc.shadowCenter = vec3(W * 0.5f, 1.2f, D * 0.5f + 0.3f);
    sc.shadowRadius = 5.5f;
}

// The water scene: nothing but a table top floating in a grey void, a glass tray on it
// and the water. The "void" is a very large seamless matte grey box; one wall has a big
// opening to the sky that works as the light source (soft daylight and the sun), because
// water without anything bright to reflect and refract does not read as water.
void buildVoid(Scene& sc) {
    sc = Scene{};
    const float SW = 14.0f, SD = 12.0f, SH = 7.0f, FY = -3.0f;   // floor far below the table
    const float X0 = 3.5f, X1 = 10.5f, Y0 = 0.9f, Y1 = 5.6f;
    RoomInfo& R = sc.room;
    R.interiorMin = vec3(0, FY, 0);
    R.interiorMax = vec3(SW, SH, SD);
    R.windowMin = vec3(X0, Y0, SD);
    R.windowMax = vec3(X1, Y1, SD);
    R.lampPos = vec3(SW * 0.5f, SH - 0.1f, SD * 0.5f);
    R.lampRadius = 0.5f;
    R.lampLumens = 30000.0f;
    R.lampColor = vec3(1.0f, 0.92f, 0.84f);
    R.averageReflectance = 0.55f;
    MeshBuilder b;
    uint32_t greyM = sc.addMaterial(mat("void/grey", srgb(200, 200, 200), 0.95f));
    uint32_t lampM = sc.addMaterial(mat("void/lamp", srgb(250, 248, 240), 0.5f));
    uint32_t groundM = sc.addMaterial(mat("void/outside", srgb(120, 120, 120), 0.95f));
    R.lampMaterial = lampM;
    const float t = 0.3f;
    b.box({-t, FY - t, -t}, {SW + t, FY, SD + t}); sc.add(b, greyM);
    b.box({-t, SH, -t}, {SW + t, SH + t, SD + t}); sc.add(b, greyM);
    b.box({-t, FY, -t}, {0, SH, SD}); sc.add(b, greyM);
    b.box({SW, FY, -t}, {SW + t, SH, SD}); sc.add(b, greyM);
    b.box({0, FY, -t}, {SW, SH, 0}); sc.add(b, greyM);
    b.box({-t, FY, SD}, {X0, SH, SD + t}); sc.add(b, greyM);
    b.box({X1, FY, SD}, {SW + t, SH, SD + t}); sc.add(b, greyM);
    b.box({X0, FY, SD}, {X1, Y0, SD + t}); sc.add(b, greyM);
    b.box({X0, Y1, SD}, {X1, SH, SD + t}); sc.add(b, greyM);
    b.sphere(R.lampPos, 0.3f, 24, 12); sc.add(b, lampM, DrawKind::Opaque, false);
    b.box({-200, FY - 0.6f, SD + t}, {200, FY - 0.5f, 400}); sc.add(b, groundM, DrawKind::Opaque, false);
    placeModel(sc, "lab_table", trs({kLabTableX, 0, kLabTableZ}, 0.0f), 1);
    placeModel(sc, "water_tank", trs({kLabTableX, 0.75f + 0.0016f, kLabTableZ}, 0.0f), 2);
    sc.shadowCenter = vec3(kLabTableX, 0.75f, kLabTableZ);
    sc.shadowRadius = 1.6f;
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
