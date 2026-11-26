// CPU-side scene description: meshes built from primitives, materials, lights,
// and the room description used by the window-light and interreflection models.
#pragma once

#include <cstdint>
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
    MaterialGPU gpu() const {
        MaterialGPU m;
        m.albedoRough = vec4(albedo, roughness);
        m.params = vec4(metallic, float(uint32_t(pattern)), patternScale, seed);
        m.emission = vec4(emission, 0.0f);
        m.tint = vec4(tint, variation);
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
};

struct Scene {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Material> materials;
    std::vector<DrawItem> draws;
    RoomInfo room;
    vec3 shadowCenter{2, 1.35f, 1.75f};
    float shadowRadius = 7.0f;

    uint32_t addMaterial(const Material& m) {
        materials.push_back(m);
        return uint32_t(materials.size() - 1);
    }
    // Moves the builder geometry into the scene as one draw.
    void add(MeshBuilder& b, uint32_t material, DrawKind kind = DrawKind::Opaque, bool shadow = true);
};

}  // namespace d3::gfx
