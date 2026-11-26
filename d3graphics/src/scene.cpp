#include "d3/graphics/scene.h"

#include <cmath>

namespace d3::gfx {

void MeshBuilder::quad(vec3 o, vec3 u, vec3 v) {
    vec3 n = normalize(cross(u, v));
    uint32_t base = uint32_t(vertices.size());
    vec3 p[4] = {o, o + u, o + u + v, o + v};
    float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    float lu = length(u), lv = length(v);
    for (int i = 0; i < 4; ++i)
        vertices.push_back({p[i].x, p[i].y, p[i].z, n.x, n.y, n.z, uv[i][0] * lu, uv[i][1] * lv});
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    for (uint32_t i : idx) indices.push_back(base + i);
}

void MeshBuilder::box(vec3 a, vec3 b) {
    vec3 dx(b.x - a.x, 0, 0), dy(0, b.y - a.y, 0), dz(0, 0, b.z - a.z);
    // Each face: origin + u + v with cross(u, v) pointing outward.
    quad(vec3(b.x, a.y, a.z), dy, dz);            // +X
    quad(vec3(a.x, a.y, a.z), dz, dy);            // -X
    quad(vec3(a.x, b.y, a.z), dz, dx);            // +Y
    quad(vec3(a.x, a.y, a.z), dx, dz);            // -Y
    quad(vec3(a.x, a.y, b.z), dx, dy);            // +Z
    quad(vec3(a.x, a.y, a.z), dy, dx);            // -Z
}

void MeshBuilder::sphere(vec3 c, float r, int seg, int rings) {
    uint32_t base = uint32_t(vertices.size());
    for (int j = 0; j <= rings; ++j) {
        float th = kPi * float(j) / rings;
        for (int i = 0; i <= seg; ++i) {
            float ph = 2 * kPi * float(i) / seg;
            vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            vec3 p = c + n * r;
            vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, float(i) / seg, float(j) / rings});
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            uint32_t a = base + j * (seg + 1) + i, b = a + seg + 1;
            // CCW seen from outside
            indices.insert(indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
}

void MeshBuilder::cylinder(vec3 base, float r, float h, int seg) {
    uint32_t b0 = uint32_t(vertices.size());
    for (int i = 0; i <= seg; ++i) {
        float ph = 2 * kPi * float(i) / seg;
        vec3 n(std::cos(ph), 0, std::sin(ph));
        vec3 p0 = base + n * r, p1 = p0 + vec3(0, h, 0);
        vertices.push_back({p0.x, p0.y, p0.z, n.x, n.y, n.z, float(i) / seg, 0});
        vertices.push_back({p1.x, p1.y, p1.z, n.x, n.y, n.z, float(i) / seg, h});
    }
    for (int i = 0; i < seg; ++i) {
        uint32_t a = b0 + 2 * i;
        indices.insert(indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
    }
    // caps
    for (int cap = 0; cap < 2; ++cap) {
        float y = cap ? h : 0.0f;
        vec3 n(0, cap ? 1.0f : -1.0f, 0);
        uint32_t c = uint32_t(vertices.size());
        vertices.push_back({base.x, base.y + y, base.z, n.x, n.y, n.z, 0.5f, 0.5f});
        for (int i = 0; i <= seg; ++i) {
            float ph = 2 * kPi * float(i) / seg;
            vec3 p = base + vec3(std::cos(ph) * r, y, std::sin(ph) * r);
            vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, 0, 0});
        }
        for (int i = 0; i < seg; ++i) {
            if (cap) indices.insert(indices.end(), {c, c + 2 + uint32_t(i), c + 1 + uint32_t(i)});
            else indices.insert(indices.end(), {c, c + 1 + uint32_t(i), c + 2 + uint32_t(i)});
        }
    }
}

void Scene::add(MeshBuilder& b, uint32_t material, DrawKind kind, bool shadow) {
    DrawItem d;
    d.firstIndex = uint32_t(indices.size());
    d.indexCount = uint32_t(b.indices.size());
    d.vertexOffset = int32_t(vertices.size());
    d.material = material;
    d.kind = kind;
    d.castsShadow = shadow;
    vertices.insert(vertices.end(), b.vertices.begin(), b.vertices.end());
    indices.insert(indices.end(), b.indices.begin(), b.indices.end());
    draws.push_back(d);
    b.vertices.clear();
    b.indices.clear();
}

}  // namespace d3::gfx
