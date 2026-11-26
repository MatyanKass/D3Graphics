#include "model.h"

#include <cmath>

namespace showcase {

std::vector<ModelInfo>& modelRegistry() {
    static std::vector<ModelInfo> r;
    return r;
}

const ModelInfo* findModel(const std::string& name) {
    for (const ModelInfo& m : modelRegistry())
        if (name == m.name) return &m;
    return nullptr;
}

uint32_t ModelCtx::material(const Material& m) {
    for (size_t i = 0; i < scene.materials.size(); ++i)
        if (scene.materials[i].name == m.name) return uint32_t(i);
    return scene.addMaterial(m);
}

void ModelCtx::emit(uint32_t mat, bool twoSided, bool castsShadow, DrawKind kind) {
    if (b.indices.empty()) return;
    b.transform(placement);
    scene.add(b, mat, kind, castsShadow);
    scene.draws.back().twoSided = twoSided;
}

bool placeModel(Scene& scene, const std::string& name, const mat4& placement, uint64_t seed) {
    const ModelInfo* info = findModel(name);
    if (!info) return false;
    ModelCtx ctx(scene, placement, seed);
    info->build(ctx);
    return true;
}

static inline uint32_t hash3(int x, int y, int z, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u + seed * 144665u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float h01(int x, int y, int z, uint32_t s) { return float(hash3(x, y, z, s) & 0xFFFFFF) / 16777215.0f; }
static inline float fade(float t) { return t * t * (3 - 2 * t); }

float noise2(float x, float y, uint32_t seed, int period) {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - xi, fy = y - yi;
    auto w = [&](int a) { return period > 0 ? ((a % period) + period) % period : a; };
    float a = h01(w(xi), w(yi), 0, seed), b = h01(w(xi + 1), w(yi), 0, seed);
    float c = h01(w(xi), w(yi + 1), 0, seed), d = h01(w(xi + 1), w(yi + 1), 0, seed);
    float u = fade(fx), v = fade(fy);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}

float fbm2(float x, float y, uint32_t seed, int octaves, int period) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < octaves; ++i) {
        s += amp * noise2(x, y, seed + uint32_t(i) * 101u, period);
        norm += amp;
        x *= 2; y *= 2;
        if (period > 0) period *= 2;
        amp *= 0.5f;
    }
    return s / norm;
}

float noise3(float x, float y, float z, uint32_t seed) {
    int xi = int(std::floor(x)), yi = int(std::floor(y)), zi = int(std::floor(z));
    float fx = fade(x - xi), fy = fade(y - yi), fz = fade(z - zi);
    float r = 0;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy) * (k ? fz : 1 - fz);
                r += w * h01(xi + i, yi + j, zi + k, seed);
            }
    return r;
}

vec3 srgb(int r, int g, int b) {
    auto lin = [](int c) {
        float s = float(c) / 255.0f;
        return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
    };
    return vec3(lin(r), lin(g), lin(b));
}

mat4 trs(vec3 t, float rotYDeg, vec3 s) {
    return d3::translate(t) * d3::rotateY(rotYDeg * d3::kDegToRad) * d3::scale(s);
}

mat4 rotX(float deg) {
    float a = deg * d3::kDegToRad, c = std::cos(a), s = std::sin(a);
    mat4 m = mat4::identity();
    m.c[1] = {0, c, s, 0};
    m.c[2] = {0, -s, c, 0};
    return m;
}

mat4 rotZ(float deg) {
    float a = deg * d3::kDegToRad, c = std::cos(a), s = std::sin(a);
    mat4 m = mat4::identity();
    m.c[0] = {c, s, 0, 0};
    m.c[1] = {-s, c, 0, 0};
    return m;
}

}  // namespace showcase
