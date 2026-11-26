// CPU-side scene description: meshes built from primitives, materials, lights,
// and the room description used by the window-light and interreflection models.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "d3/core/math.h"

namespace d3::gfx {

struct Vertex {
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
};

enum class Pattern : uint32_t { Plain = 0, Planks = 1, Paint = 2, Fabric = 3, WoodGrain = 4, Ground = 5, Facade = 6 };

// Matches `Material` in shaders/materials.glsl.
struct MaterialGPU {
    vec4 albedoRough;  // rgb linear, a roughness
    vec4 params;       // x metallic, y pattern, z scale, w seed
    vec4 emission;     // rgb cd/m2
    vec4 tint;         // rgb secondary, w variation
    vec4 tex;          // x albedo layer (-1 none), y normal layer (-1 none), z,w UV scale
};

// A procedural texture, generated on the CPU once at load (seeded, deterministic).
// All layers share kTextureSize so they can live in one 2D array.
// albedoRough: RGBA8, rgb = sRGB albedo, a = linear roughness.
// normal (optional): RGBA8, rg = tangent-space normal xy * 0.5 + 0.5, b = unused.
constexpr uint32_t kTextureSize = 1024;
struct Texture {
    std::string name;
    std::vector<uint32_t> albedoRough;  // kTextureSize^2, 0xAABBGGRR
    std::vector<uint32_t> normal;       // empty or kTextureSize^2
};

struct Material {
    std::string name;
    vec3 albedo{0.5f, 0.5f, 0.5f};
    float roughness = 0.5f;
    float metallic = 0.0f;
    Pattern pattern = Pattern::Plain;
    float patternScale = 1.0f;
    float seed = 0.0f;
    vec3 emission{0, 0, 0};
    vec3 tint{0.5f, 0.5f, 0.5f};
    float variation = 0.0f;
    int albedoTexture = -1;   // index into Scene::textures
    int normalTexture = -1;   // index into Scene::textures (its normal layer)
    float uvScaleU = 1.0f, uvScaleV = 1.0f;  // texture repeats per metre of mesh UV
    MaterialGPU gpu() const {
        MaterialGPU m;
        m.albedoRough = vec4(albedo, roughness);
        m.params = vec4(metallic, float(uint32_t(pattern)), patternScale, seed);
        m.emission = vec4(emission, 0.0f);
        m.tint = vec4(tint, variation);
        m.tex = vec4(float(albedoTexture), float(normalTexture), uvScaleU, uvScaleV);
        return m;
    }
};

enum class DrawKind : uint32_t { Opaque, Glass };

struct DrawItem {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    int32_t vertexOffset = 0;
    uint32_t material = 0;
    mat4 model = mat4::identity();
    DrawKind kind = DrawKind::Opaque;
    bool castsShadow = true;
    bool twoSided = false;  // thin sheets: cloth, paper, blinds
};

struct RoomInfo {
    vec3 interiorMin{0, 0, 0};
    vec3 interiorMax{4, 2.7f, 3.5f};
    // Inner face of the window opening (axis-aligned rectangle in the z = const plane).
    vec3 windowMin{1.2f, 0.9f, 3.5f};
    vec3 windowMax{2.8f, 2.3f, 3.5f};
    vec3 windowOutward{0, 0, 1};
    float averageReflectance = 0.45f;
    vec3 lampPos{2.0f, 2.5f, 1.75f};
    float lampRadius = 0.12f;
    float lampLumens = 800.0f;
    vec3 lampColor{1.0f, 0.72f, 0.45f};  // ~2900 K, luminance-normalised in code
    uint32_t lampMaterial = 0;           // emissive material updated with the lamp state
};

class MeshBuilder {
public:
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    // Axis-aligned box from min to max, outward normals, CCW front faces.
    void box(vec3 mn, vec3 mx);
    void sphere(vec3 c, float r, int seg = 32, int rings = 16);
    void cylinder(vec3 base, float r, float h, int seg = 32);
    // Quad: origin + u + v, normal = normalize(cross(u, v)).
    void quad(vec3 o, vec3 u, vec3 v);

    // Box with rounded edges and corners of radius r (real furniture never has
    // perfectly sharp edges; the highlight on a bevel is what reads as "solid").
    void roundedBox(vec3 mn, vec3 mx, float r, int seg = 3);
    // Surface of revolution around the Y axis through `base`: profile points are
    // (radius, height), bottom to top. Smooth normals. closeBottom/Top add caps.
    void lathe(vec3 base, const std::vector<vec2>& profile, int seg = 32, bool closeBottom = true, bool closeTop = true);
    // Tube of radius r along a polyline (cables, rails, frames). Smooth normals.
    void tube(const std::vector<vec3>& path, float r, int seg = 10, bool caps = true);
    // Parametric sheet over (s,t) in [0,1]^2 with nu x nv quads; normals from the
    // surface. Use for cloth, paper, blinds, cushions. Draw two-sided.
    void sheet(int nu, int nv, const std::function<vec3(float s, float t)>& f);
    // Prism: polygon (x,z pairs, counter-clockwise seen from +Y) extruded from y0 to y1.
    void extrude(const std::vector<vec2>& polygonXZ, float y0, float y1);
    // Applies a transform to everything currently in the builder.
    void transform(const mat4& m);
    // Appends another builder's geometry.
    void append(const MeshBuilder& o);
};

struct Scene {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Material> materials;
    std::vector<DrawItem> draws;
    std::vector<Texture> textures;
    RoomInfo room;
    vec3 shadowCenter{2, 1.35f, 1.75f};
    float shadowRadius = 7.0f;

    uint32_t addMaterial(const Material& m) {
        materials.push_back(m);
        return uint32_t(materials.size() - 1);
    }
    // Moves the builder geometry into the scene as one draw.
    void add(MeshBuilder& b, uint32_t material, DrawKind kind = DrawKind::Opaque, bool shadow = true);
    // Generates a texture by evaluating `fn(u, v)` -> {albedo sRGB 0..1, roughness} for
    // every texel, and optionally `nfn(u, v)` -> height (0..1) turned into a normal map
    // with the given bump strength. Returns the texture index.
    int addTexture(const std::string& name, const std::function<vec4(float u, float v)>& fn,
                   const std::function<float(float u, float v)>& heightFn = nullptr, float bump = 1.0f);
};

}  // namespace d3::gfx
