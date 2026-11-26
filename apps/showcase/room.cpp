// The showcase room: a lived-in bedroom/workroom with a south window, built from
// primitives for v0.1. Units: metres. World: +X east, +Y up, +Z south.
#include "showcase.h"

using namespace d3;
using namespace d3::gfx;

namespace showcase {

static Material mat(const char* name, vec3 albedo, float rough, float metal = 0.0f, Pattern pat = Pattern::Plain,
                    float scale = 1.0f, vec3 tint = vec3(0.5f), float variation = 0.0f, float seed = 0.0f) {
    Material m;
    m.name = name;
    m.albedo = albedo;
    m.roughness = rough;
    m.metallic = metal;
    m.pattern = pat;
    m.patternScale = scale;
    m.tint = tint;
    m.variation = variation;
    m.seed = seed;
    return m;
}

void buildRoom(Scene& sc, uint64_t seed) {
    Rng rng(seed);
    MeshBuilder b;
    RoomInfo& R = sc.room;
    R.interiorMin = vec3(0, 0, 0);
    R.interiorMax = vec3(4.0f, 2.7f, 3.5f);
    R.windowMin = vec3(1.2f, 0.9f, 3.5f);
    R.windowMax = vec3(2.8f, 2.3f, 3.5f);
    const float t = 0.15f;  // wall thickness

    uint32_t paint = sc.addMaterial(mat("wall paint", {0.78f, 0.76f, 0.72f}, 0.85f, 0, Pattern::Paint, 9.0f, {}, 0.05f, 1));
    uint32_t ceiling = sc.addMaterial(mat("ceiling", {0.86f, 0.86f, 0.84f}, 0.9f, 0, Pattern::Paint, 6.0f, {}, 0.03f, 2));
    uint32_t floor = sc.addMaterial(mat("wood-look tiles", {0.40f, 0.27f, 0.16f}, 0.42f, 0, Pattern::Planks, 1.0f,
                                        {0.60f, 0.44f, 0.28f}, 1.0f, 3));
    uint32_t pvc = sc.addMaterial(mat("window frame", {0.82f, 0.82f, 0.80f}, 0.35f));
    uint32_t oak = sc.addMaterial(mat("oak", {0.34f, 0.22f, 0.12f}, 0.5f, 0, Pattern::WoodGrain, 1.0f, {0.52f, 0.36f, 0.20f}, 0.7f, 4));
    uint32_t steel = sc.addMaterial(mat("steel", {0.56f, 0.57f, 0.58f}, 0.35f, 1.0f));
    uint32_t blackPlastic = sc.addMaterial(mat("black plastic", {0.03f, 0.03f, 0.035f}, 0.35f));
    uint32_t screen = sc.addMaterial(mat("screen", {0.01f, 0.01f, 0.01f}, 0.08f));
    sc.materials[screen].emission = vec3(140.0f, 150.0f, 165.0f);  // ~150 cd/m2 desktop
    uint32_t blanket = sc.addMaterial(mat("blanket", {0.22f, 0.30f, 0.45f}, 0.9f, 0, Pattern::Fabric, 140.0f,
                                          {0.14f, 0.19f, 0.30f}, 1.0f, 5));
    uint32_t sheet = sc.addMaterial(mat("sheet", {0.80f, 0.78f, 0.74f}, 0.85f, 0, Pattern::Fabric, 200.0f, {0.7f, 0.68f, 0.64f}, 0.5f, 6));
    uint32_t wardrobe = sc.addMaterial(mat("wardrobe", {0.72f, 0.68f, 0.62f}, 0.4f, 0, Pattern::WoodGrain, 0.6f, {0.62f, 0.57f, 0.5f}, 0.3f, 7));
    uint32_t hoodie = sc.addMaterial(mat("hoodie", {0.08f, 0.09f, 0.10f}, 0.95f, 0, Pattern::Fabric, 160.0f, {0.12f, 0.13f, 0.15f}, 1.0f, 8));
    uint32_t matte = sc.addMaterial(mat("white matte", {0.80f, 0.80f, 0.80f}, 0.9f));
    uint32_t redPlastic = sc.addMaterial(mat("red plastic", {0.60f, 0.05f, 0.04f}, 0.25f));
    uint32_t gold = sc.addMaterial(mat("gold", {1.0f, 0.78f, 0.34f}, 0.2f, 1.0f));
    uint32_t chrome = sc.addMaterial(mat("chrome", {0.55f, 0.56f, 0.57f}, 0.04f, 1.0f));
    uint32_t copper = sc.addMaterial(mat("copper", {0.95f, 0.64f, 0.54f}, 0.5f, 1.0f));
    uint32_t plaOrange = sc.addMaterial(mat("PLA orange", {0.80f, 0.28f, 0.04f}, 0.4f));
    uint32_t plaGreen = sc.addMaterial(mat("PLA green", {0.10f, 0.45f, 0.18f}, 0.4f));
    uint32_t petgClear = sc.addMaterial(mat("PETG grey", {0.35f, 0.36f, 0.38f}, 0.3f));
    uint32_t paper = sc.addMaterial(mat("paper", {0.82f, 0.82f, 0.80f}, 0.9f));
    uint32_t gravel = sc.addMaterial(mat("gravel", {0.30f, 0.27f, 0.22f}, 0.9f, 0, Pattern::Ground, 30.0f, {0.45f, 0.42f, 0.36f}, 1.0f, 9));
    uint32_t glass = sc.addMaterial(mat("glass", {1, 1, 1}, 0.0f));
    uint32_t lamp = sc.addMaterial(mat("lamp", {0.9f, 0.9f, 0.9f}, 0.5f));
    R.lampMaterial = lamp;
    uint32_t ground = sc.addMaterial(mat("ground", {0.16f, 0.17f, 0.10f}, 0.95f, 0, Pattern::Ground, 0.3f, {0.26f, 0.23f, 0.17f}, 1.0f, 10));
    uint32_t asphalt = sc.addMaterial(mat("asphalt", {0.07f, 0.07f, 0.075f}, 0.85f, 0, Pattern::Ground, 2.0f, {0.10f, 0.10f, 0.10f}, 1.0f, 11));
    uint32_t facadeOwn = sc.addMaterial(mat("facade", {0.62f, 0.56f, 0.48f}, 0.85f, 0, Pattern::Facade, 1.0f, {}, 0.0f, 12));
    uint32_t facadeA = sc.addMaterial(mat("facade A", {0.55f, 0.52f, 0.50f}, 0.85f, 0, Pattern::Facade, 1.0f, {}, 0.0f, 13));
    uint32_t facadeB = sc.addMaterial(mat("facade B", {0.66f, 0.50f, 0.40f}, 0.85f, 0, Pattern::Facade, 1.0f, {}, 0.0f, 14));

    // ---- Shell: floor, ceiling, walls (window opening in the south wall) ----
    b.box({-t, -t, -t}, {4 + t, 0, 3.5f + t}); sc.add(b, floor);
    b.box({-t, 2.7f, -t}, {4 + t, 2.7f + t, 3.5f + t}); sc.add(b, ceiling);
    b.box({-t, 0, -t}, {0, 2.7f, 3.5f + t}); sc.add(b, paint);          // west
    b.box({4, 0, -t}, {4 + t, 2.7f, 3.5f + t}); sc.add(b, paint);       // east
    b.box({0, 0, -t}, {4, 2.7f, 0}); sc.add(b, paint);                  // north
    // south wall around the opening
    b.box({0, 0, 3.5f}, {1.2f, 2.7f, 3.5f + t}); sc.add(b, paint);
    b.box({2.8f, 0, 3.5f}, {4, 2.7f, 3.5f + t}); sc.add(b, paint);
    b.box({1.2f, 0, 3.5f}, {2.8f, 0.9f, 3.5f + t}); sc.add(b, paint);
    b.box({1.2f, 2.3f, 3.5f}, {2.8f, 2.7f, 3.5f + t}); sc.add(b, paint);
    // window frame (thin) and sill, glass pane in the middle of the wall
    b.box({1.2f, 0.9f, 3.53f}, {2.8f, 0.96f, 3.6f}); sc.add(b, pvc);
    b.box({1.2f, 2.24f, 3.53f}, {2.8f, 2.3f, 3.6f}); sc.add(b, pvc);
    b.box({1.2f, 0.9f, 3.53f}, {1.26f, 2.3f, 3.6f}); sc.add(b, pvc);
    b.box({2.74f, 0.9f, 3.53f}, {2.8f, 2.3f, 3.6f}); sc.add(b, pvc);
    b.box({1.97f, 0.96f, 3.53f}, {2.03f, 2.24f, 3.6f}); sc.add(b, pvc);  // mullion
    b.box({1.1f, 0.86f, 3.25f}, {2.9f, 0.9f, 3.55f}); sc.add(b, pvc);    // sill inside
    b.quad({1.26f, 0.96f, 3.565f}, {1.48f, 0, 0}, {0, 1.28f, 0}); sc.add(b, glass, DrawKind::Glass, false);

    // ---- Desk under the window with a monitor and material spheres ----
    b.box({1.3f, 0.72f, 2.75f}, {2.7f, 0.75f, 3.45f}); sc.add(b, oak);
    for (float x : {1.33f, 2.63f})
        for (float z : {2.78f, 3.38f}) { b.box({x, 0, z}, {x + 0.04f, 0.72f, z + 0.04f}); sc.add(b, steel); }
    b.box({1.65f, 0.86f, 3.24f}, {2.35f, 1.26f, 3.27f}); sc.add(b, blackPlastic);  // monitor body
    b.quad({2.33f, 0.88f, 3.238f}, {-0.66f, 0, 0}, {0, 0.36f, 0}); sc.add(b, screen);  // screen faces -Z
    b.box({1.97f, 0.75f, 3.25f}, {2.03f, 0.88f, 3.3f}); sc.add(b, blackPlastic);
    b.box({1.8f, 0.75f, 3.28f}, {2.2f, 0.76f, 3.38f}); sc.add(b, blackPlastic);   // stand foot
    b.box({1.75f, 0.75f, 2.85f}, {2.2f, 0.77f, 3.0f}); sc.add(b, blackPlastic);   // keyboard
    const uint32_t sphereMats[5] = {matte, redPlastic, gold, chrome, copper};
    for (int i = 0; i < 5; ++i) { b.sphere({1.42f + i * 0.055f, 0.775f, 3.05f}, 0.025f, 24, 12); sc.add(b, sphereMats[i]); }
    // PC case on the floor
    b.box({2.75f, 0.0f, 2.85f}, {2.95f, 0.46f, 3.35f}); sc.add(b, blackPlastic);
    // Chair
    b.box({1.75f, 0.45f, 2.2f}, {2.25f, 0.5f, 2.65f}); sc.add(b, hoodie);
    b.box({1.75f, 0.5f, 2.15f}, {2.25f, 1.05f, 2.2f}); sc.add(b, hoodie);
    b.cylinder({2.0f, 0.0f, 2.42f}, 0.025f, 0.45f, 12); sc.add(b, steel);

    // ---- Bed along the west wall ----
    b.box({0.02f, 0.0f, 0.15f}, {1.0f, 0.28f, 2.2f}); sc.add(b, oak);
    b.box({0.04f, 0.28f, 0.17f}, {0.98f, 0.48f, 2.18f}); sc.add(b, sheet);
    b.box({0.03f, 0.40f, 0.85f}, {0.99f, 0.53f, 2.19f}); sc.add(b, blanket);
    b.box({0.12f, 0.48f, 0.22f}, {0.88f, 0.6f, 0.58f}); sc.add(b, sheet);  // pillow

    // ---- Wardrobe in the north-east corner, right door ajar ----
    b.box({2.9f, 0.0f, 0.02f}, {3.98f, 2.2f, 0.62f}); sc.add(b, wardrobe);
    {
        // Door: 0.53 x 2.1 m panel hinged at its east edge, opened 28 degrees.
        b.box({-0.53f, 0.05f, 0.0f}, {0.0f, 2.15f, 0.02f});
        sc.add(b, wardrobe);
        sc.draws.back().model = translate({3.97f, 0.0f, 0.62f}) * rotateY(28.0f * kDegToRad);
    }

    // ---- 3D printer on a side table by the east wall, filament spools ----
    b.box({3.3f, 0.68f, 1.35f}, {3.96f, 0.72f, 2.25f}); sc.add(b, oak);
    for (float x : {3.32f, 3.9f})
        for (float z : {1.37f, 2.19f}) { b.box({x, 0, z}, {x + 0.04f, 0.68f, z + 0.04f}); sc.add(b, steel); }
    b.box({3.42f, 0.72f, 1.5f}, {3.88f, 0.8f, 2.05f}); sc.add(b, blackPlastic);  // base
    b.box({3.45f, 0.8f, 1.52f}, {3.48f, 1.25f, 1.55f}); sc.add(b, blackPlastic); // posts
    b.box({3.45f, 0.8f, 2.0f}, {3.48f, 1.25f, 2.03f}); sc.add(b, blackPlastic);
    b.box({3.45f, 1.22f, 1.52f}, {3.5f, 1.27f, 2.03f}); sc.add(b, blackPlastic); // gantry
    b.box({3.6f, 0.8f, 1.62f}, {3.82f, 0.81f, 1.95f}); sc.add(b, steel);         // bed plate
    b.box({3.66f, 0.81f, 1.72f}, {3.74f, 0.88f, 1.84f}); sc.add(b, plaGreen);    // a print
    b.cylinder({3.72f, 1.27f, 1.78f}, 0.1f, 0.07f, 28); sc.add(b, plaOrange);   // spool on top
    const uint32_t spoolMats[3] = {plaOrange, plaGreen, petgClear};
    for (int i = 0; i < 3; ++i) { b.cylinder({3.55f + 0.0f, 0.0f, 2.6f + i * 0.24f}, 0.1f, 0.07f, 28); sc.add(b, spoolMats[i]); }

    // ---- Coat stand with a hoodie in the south-east corner ----
    b.cylinder({3.7f, 0.0f, 3.25f}, 0.018f, 1.75f, 12); sc.add(b, steel);
    b.cylinder({3.7f, 0.0f, 3.25f}, 0.18f, 0.02f, 24); sc.add(b, steel);
    b.box({3.52f, 0.95f, 3.12f}, {3.88f, 1.62f, 3.3f}); sc.add(b, hoodie);
    b.box({3.58f, 1.55f, 3.08f}, {3.82f, 1.72f, 3.34f}); sc.add(b, hoodie);  // hood

    // ---- Aquarium on a stand by the west wall ----
    b.box({0.05f, 0.0f, 2.55f}, {0.55f, 0.7f, 3.4f}); sc.add(b, oak);
    b.box({0.08f, 0.7f, 2.58f}, {0.52f, 0.74f, 3.37f}); sc.add(b, gravel);
    b.box({0.07f, 0.7f, 2.57f}, {0.53f, 1.12f, 3.38f}); sc.add(b, glass, DrawKind::Glass, false);
    b.box({0.07f, 1.12f, 2.57f}, {0.53f, 1.15f, 3.38f}); sc.add(b, blackPlastic);  // lid

    // ---- Ceiling lamp ----
    b.cylinder({R.lampPos.x, R.lampPos.y + 0.1f, R.lampPos.z}, 0.006f, 0.1f, 8); sc.add(b, blackPlastic, DrawKind::Opaque, false);
    b.sphere(R.lampPos, R.lampRadius, 32, 16); sc.add(b, lamp, DrawKind::Opaque, false);

    // ---- Clutter: crumpled paper, a bottle, a box (seeded) ----
    for (int i = 0; i < 7; ++i) {
        float r = rng.range(0.025f, 0.045f);
        vec3 p(rng.range(1.1f, 3.0f), r * 0.8f, rng.range(1.2f, 2.6f));
        b.sphere(p, r, 10, 6); sc.add(b, paper);
    }
    b.cylinder({1.15f, 0.0f, 2.6f}, 0.035f, 0.26f, 20); sc.add(b, plaGreen);
    b.box({2.95f, 0.0f, 1.0f}, {3.35f, 0.25f, 1.3f}); sc.add(b, paper);

    // ---- Our building (outside the room) and the street ----
    b.box({-8, -9, -10}, {12, -t, 3.5f + t}); sc.add(b, facadeOwn);        // floors below
    b.box({-8, 2.7f + t, -10}, {12, 12, 3.5f + t}); sc.add(b, facadeOwn);  // floors above
    b.box({-8, -t, -10}, {-t, 2.7f + t, 3.5f + t}); sc.add(b, facadeOwn);  // neighbours west
    b.box({4 + t, -t, -10}, {12, 2.7f + t, 3.5f + t}); sc.add(b, facadeOwn);
    b.box({-t, -t, -10}, {4 + t, 2.7f + t, -t}); sc.add(b, facadeOwn);     // behind north wall
    b.box({-300, -9.05f, -300}, {300, -9.0f, 300}); sc.add(b, ground, DrawKind::Opaque, false);
    b.box({-300, -9.0f, 12}, {300, -8.98f, 22}); sc.add(b, asphalt, DrawKind::Opaque, false);
    // Houses across the street
    struct H { float x0, x1, z0, z1, h; uint32_t m; };
    const H houses[] = {{-60, -25, 30, 45, 24, facadeA}, {-18, 14, 32, 46, 18, facadeB}, {20, 52, 30, 44, 27, facadeA},
                        {-40, -10, 70, 85, 36, facadeB}, {5, 40, 75, 90, 30, facadeA}};
    for (const H& h : houses) { b.box({h.x0, -9, h.z0}, {h.x1, -9 + h.h, h.z1}); sc.add(b, h.m, DrawKind::Opaque, false); }

    sc.shadowCenter = vec3(2.0f, 1.0f, 2.5f);
    sc.shadowRadius = 6.0f;
}

}  // namespace showcase
