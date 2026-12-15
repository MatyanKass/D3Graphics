// Showcase scenes. Metres, +Y up. The renderer lights a scene through a "window"
// (an opening to the sky and the sun in the +Z wall of the scene's box).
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
// Glass set (sphere, prism, tumbler): on the same table top, between the tray and the
// table's -X end, front towards the default camera
constexpr float kGlassSetX = 6.64f, kGlassSetZ = 7.56f;

Material mat(const char* name, vec3 albedo, float rough, float metal = 0.0f) {
    Material m;
    m.name = name;
    m.albedo = albedo;
    m.roughness = rough;
    m.metallic = metal;
    return m;
}

}  // namespace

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
    // Refraction showcase on the same table, left of the tray (right of it on screen from
    // the default camera): glass sphere, flint prism and a thick tumbler on a checker card.
    placeModel(sc, "glass_set", trs({kGlassSetX, 0.75f, kGlassSetZ}, 180.0f), 3);
    sc.shadowCenter = vec3(kLabTableX, 0.75f, kLabTableZ);
    sc.shadowRadius = 1.6f;
}

// SPIKE gi-probes: a denser variant of the void for GI tests - a floor platform under the
// table, saturated panels (colour bleeding), blocks, columns and stools (occlusion).
void addGiClutter(Scene& sc) {
    MeshBuilder b;
    uint32_t floorM = sc.addMaterial(mat("gi/floor", srgb(196, 178, 150), 0.8f));
    uint32_t redM = sc.addMaterial(mat("gi/red", srgb(200, 30, 24), 0.85f));
    uint32_t greenM = sc.addMaterial(mat("gi/green", srgb(40, 170, 60), 0.85f));
    uint32_t blueM = sc.addMaterial(mat("gi/blue", srgb(40, 70, 190), 0.8f));
    uint32_t yellowM = sc.addMaterial(mat("gi/yellow", srgb(230, 190, 40), 0.8f));
    uint32_t whiteM = sc.addMaterial(mat("gi/white", srgb(235, 235, 230), 0.9f));
    // Platform: the table now stands on a floor (top at y = 0)
    b.box({1.5f, -3.0f, 2.5f}, {12.5f, 0.0f, 11.9f}); sc.add(b, floorM);
    // Red wall to the -X side of the table, green wall behind it (-Z)
    b.box({4.4f, 0.0f, 5.2f}, {4.6f, 2.4f, 10.2f}); sc.add(b, redM);
    b.box({4.6f, 0.0f, 4.8f}, {10.0f, 2.6f, 5.0f}); sc.add(b, greenM);
    // Blocks and columns
    b.box({8.6f, 0.0f, 8.6f}, {9.4f, 0.8f, 9.4f}); sc.add(b, blueM);
    b.box({5.2f, 0.0f, 9.4f}, {5.9f, 1.2f, 10.1f}); sc.add(b, yellowM);
    b.box({9.6f, 0.0f, 6.0f}, {10.2f, 0.5f, 7.4f}); sc.add(b, whiteM);
    for (int i = 0; i < 4; ++i) {
        b.cylinder({3.0f + 2.8f * float(i), 0.0f, 3.4f}, 0.18f, 3.2f, 24); sc.add(b, whiteM);
    }
    b.box({10.6f, 0.0f, 9.0f}, {11.4f, 1.6f, 9.8f}); sc.add(b, redM);
    b.sphere({8.0f, 0.35f, 10.4f}, 0.35f, 32, 16); sc.add(b, yellowM);
    // Stools around the table
    const float sx[6] = {5.6f, 6.3f, 7.8f, 8.4f, 6.0f, 9.0f}, sz[6] = {6.2f, 8.9f, 8.9f, 6.2f, 5.6f, 7.6f};
    for (int i = 0; i < 6; ++i) placeModel(sc, "wooden_stool", trs({sx[i], 0.0f, sz[i]}, 37.0f * float(i)), uint64_t(10 + i));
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
    Material paneM = mat("studio/glass", vec3(1.0f), 0.0f);
    paneM.ior = 1.52f;
    paneM.thinGlass = true;  // a single quad: thin slab, no bending
    uint32_t glassM = sc.addMaterial(paneM);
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
