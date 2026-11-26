// Model registry for the showcase. Every model is a C++ function in its own file under
// apps/showcase/models/, registered with D3_MODEL. Rooms place models by name, so a
// model file can be added, rewritten or missing without touching anything else.
//
// Conventions (read docs/MODELING.md before writing a model):
//   * metres; +Y up; model origin at the centre of its footprint on the floor (y = 0);
//     the model's front faces +Z (towards the viewer standing in front of it);
//   * real-world dimensions; every visible edge bevelled (roundedBox, r >= 1-3 mm);
//   * physically plausible materials: albedo in linear RGB within 0.02..0.9,
//     metals with metallic = 1 and albedo = F0 colour;
//   * everything deterministic: randomness only from ModelCtx::rng (seeded).
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "d3/graphics/scene.h"

namespace showcase {

using d3::mat4;
using d3::vec2;
using d3::vec3;
using d3::vec4;
using d3::clampf;
using d3::cross;
using d3::dot;
using d3::kDegToRad;
using d3::kPi;
using d3::length;
using d3::lerpf;
using d3::normalize;
using d3::rotateY;
using d3::scale;
using d3::translate;
using d3::gfx::DrawKind;
using d3::gfx::Material;
using d3::gfx::MeshBuilder;
using d3::gfx::Pattern;
using d3::gfx::Scene;

struct ModelCtx {
    Scene& scene;
    mat4 placement;   // model space -> world
    d3::Rng rng;      // seeded per placed instance
    MeshBuilder b;    // geometry being built, in model space

    ModelCtx(Scene& s, const mat4& p, uint64_t seed) : scene(s), placement(p), rng(seed) {}

    // Material by name: created on first use, reused afterwards (names are global,
    // so prefix them with the model name unless the material is meant to be shared).
    uint32_t material(const Material& m);
    // Emits the builder content as one draw (transformed by `placement`) and clears it.
    void emit(uint32_t material, bool twoSided = false, bool castsShadow = true, DrawKind kind = DrawKind::Opaque);
    // Adds a pile surface (real strands near the camera). `p.placement` is in model space
    // and gets the model placement applied.
    void pile(d3::gfx::PileSurface p) {
        p.placement = placement * p.placement;
        scene.piles.push_back(p);
    }
    // Procedural texture (see Scene::addTexture). Names are global: prefix them too.
    // `opacity` (0..1) is stored for alpha-masked materials (Material::alphaMask).
    int texture(const std::string& name, const std::function<vec4(float u, float v)>& albedoRough,
                const std::function<float(float u, float v)>& height = nullptr, float bump = 1.0f,
                const std::function<float(float u, float v)>& opacity = nullptr) {
        return scene.addTexture(name, albedoRough, height, bump, opacity);
    }
};

using ModelFn = void (*)(ModelCtx&);
struct ModelInfo {
    const char* name;
    const char* summary;
    vec3 size;  // nominal bounding box (width x, height y, depth z), metres
    ModelFn build;
};

std::vector<ModelInfo>& modelRegistry();
const ModelInfo* findModel(const std::string& name);
struct ModelRegistrar {
    ModelRegistrar(const char* name, const char* summary, vec3 size, ModelFn fn) {
        modelRegistry().push_back({name, summary, size, fn});
    }
};

// Places a registered model; returns false (and places nothing) if it does not exist.
bool placeModel(Scene& scene, const std::string& name, const mat4& placement, uint64_t seed = 1);

// ---- Helpers shared by models ---------------------------------------------
// Value noise / fbm in [0, 1], tileable with period `period` (in noise cells) when > 0.
float noise2(float x, float y, uint32_t seed, int period = 0);
float fbm2(float x, float y, uint32_t seed, int octaves = 4, int period = 0);
float noise3(float x, float y, float z, uint32_t seed);
// sRGB colour (0..255) to linear RGB albedo.
vec3 srgb(int r, int g, int b);
// Convenience: transform helpers.
mat4 trs(vec3 t, float rotYDeg = 0.0f, vec3 s = vec3(1.0f));
mat4 rotX(float deg);
mat4 rotZ(float deg);

}  // namespace showcase

#define D3_MODEL(ID, SUMMARY, SX, SY, SZ)                                                                       \
    static void d3model_##ID(::showcase::ModelCtx& m);                                                          \
    static ::showcase::ModelRegistrar d3reg_##ID(#ID, SUMMARY, ::d3::vec3(SX, SY, SZ), d3model_##ID);          \
    static void d3model_##ID(::showcase::ModelCtx& m)
