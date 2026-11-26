#include "d3/graphics/scene.h"

#include <array>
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

// ---------------------------------------------------------------------------
// Modelling primitives
// ---------------------------------------------------------------------------
#include <algorithm>
#include <thread>

namespace d3::gfx {

namespace {
std::vector<float> roundedCoords(float a, float b, float r, int seg) {
    std::vector<float> c;
    for (int k = 0; k <= seg; ++k) c.push_back(a + r * float(k) / seg);
    for (int k = seg; k >= 0; --k) {
        float x = b - r * float(k) / seg;
        if (x > c.back() + 1e-6f) c.push_back(x);
    }
    return c;
}
}  // namespace

void MeshBuilder::roundedBox(vec3 mn, vec3 mx, float r, int seg) {
    vec3 ext = mx - mn;
    r = std::fmin(r, 0.5f * std::fmin(ext.x, std::fmin(ext.y, ext.z)) * 0.999f);
    if (r <= 1e-5f) { box(mn, mx); return; }
    seg = std::max(1, seg);
    vec3 imn = mn + vec3(r), imx = mx - vec3(r);
    auto project = [&](vec3 q, vec3& p, vec3& n) {
        vec3 c(clampf(q.x, imn.x, imx.x), clampf(q.y, imn.y, imx.y), clampf(q.z, imn.z, imx.z));
        n = normalize(q - c);
        p = c + n * r;
    };
    // face: fixed axis, sign; (ua, va) parameter axes chosen so cross(ua, va) = outward.
    struct Face { int axis; float sign; int ua, va; };
    const Face faces[6] = {{0, 1, 1, 2}, {0, -1, 2, 1}, {1, 1, 2, 0}, {1, -1, 0, 2}, {2, 1, 0, 1}, {2, -1, 1, 0}};
    for (const Face& f : faces) {
        std::vector<float> cu = roundedCoords(mn[f.ua], mx[f.ua], r, seg);
        std::vector<float> cv = roundedCoords(mn[f.va], mx[f.va], r, seg);
        uint32_t base = uint32_t(vertices.size());
        for (size_t j = 0; j < cv.size(); ++j)
            for (size_t i = 0; i < cu.size(); ++i) {
                vec3 q;
                q[f.axis] = f.sign > 0 ? mx[f.axis] : mn[f.axis];
                q[f.ua] = cu[i];
                q[f.va] = cv[j];
                vec3 p, n;
                project(q, p, n);
                vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, p[f.ua] - mn[f.ua], p[f.va] - mn[f.va]});
            }
        uint32_t nu = uint32_t(cu.size());
        for (uint32_t j = 0; j + 1 < cv.size(); ++j)
            for (uint32_t i = 0; i + 1 < nu; ++i) {
                uint32_t a = base + j * nu + i, b = a + 1, c = a + nu, d = c + 1;
                indices.insert(indices.end(), {a, b, d, a, d, c});
            }
    }
}

void MeshBuilder::lathe(vec3 base, const std::vector<vec2>& profile, int seg, bool closeBottom, bool closeTop) {
    size_t np = profile.size();
    if (np < 2) return;
    // Smooth profile normals in the (r, h) plane.
    std::vector<vec2> pn(np);
    for (size_t i = 0; i < np; ++i) {
        vec2 a = profile[i > 0 ? i - 1 : i], b = profile[i + 1 < np ? i + 1 : i];
        float dr = b.x - a.x, dh = b.y - a.y;
        float l = std::sqrt(dr * dr + dh * dh);
        pn[i] = l > 0 ? vec2{dh / l, -dr / l} : vec2{1, 0};
    }
    uint32_t b0 = uint32_t(vertices.size());
    for (size_t i = 0; i < np; ++i)
        for (int k = 0; k <= seg; ++k) {
            float ph = 2 * kPi * float(k) / seg;
            float c = std::cos(ph), s = std::sin(ph);
            vec3 p = base + vec3(profile[i].x * c, profile[i].y, profile[i].x * s);
            vec3 n = normalize(vec3(pn[i].x * c, pn[i].y, pn[i].x * s));
            vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, float(k) / seg * 2 * kPi * std::fmax(profile[i].x, 0.01f), profile[i].y});
        }
    uint32_t ring = uint32_t(seg + 1);
    for (uint32_t i = 0; i + 1 < np; ++i)
        for (uint32_t k = 0; k < uint32_t(seg); ++k) {
            uint32_t a = b0 + i * ring + k, b = a + 1, c = a + ring, d = c + 1;
            indices.insert(indices.end(), {a, c, b, b, c, d});
        }
    auto cap = [&](const vec2& pr, bool top) {
        if (pr.x <= 1e-5f) return;
        vec3 n(0, top ? 1.0f : -1.0f, 0);
        uint32_t c0 = uint32_t(vertices.size());
        vertices.push_back({base.x, base.y + pr.y, base.z, n.x, n.y, n.z, 0, 0});
        for (int k = 0; k <= seg; ++k) {
            float ph = 2 * kPi * float(k) / seg;
            vec3 p = base + vec3(pr.x * std::cos(ph), pr.y, pr.x * std::sin(ph));
            vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, std::cos(ph) * pr.x, std::sin(ph) * pr.x});
        }
        for (uint32_t k = 0; k < uint32_t(seg); ++k) {
            if (top) indices.insert(indices.end(), {c0, c0 + 2 + k, c0 + 1 + k});
            else indices.insert(indices.end(), {c0, c0 + 1 + k, c0 + 2 + k});
        }
    };
    if (closeBottom) cap(profile.front(), false);
    if (closeTop) cap(profile.back(), true);
}

void MeshBuilder::tube(const std::vector<vec3>& path, float r, int seg, bool caps) {
    size_t n = path.size();
    if (n < 2) return;
    std::vector<vec3> tang(n);
    for (size_t i = 0; i < n; ++i) {
        vec3 a = path[i > 0 ? i - 1 : i], b = path[i + 1 < n ? i + 1 : i];
        tang[i] = normalize(b - a);
    }
    // Parallel-transported frame (no twisting).
    vec3 ref = std::fabs(tang[0].y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 nrm = normalize(cross(cross(tang[0], ref), tang[0]));
    uint32_t b0 = uint32_t(vertices.size());
    float len = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i > 0) {
            nrm = normalize(nrm - tang[i] * dot(nrm, tang[i]));
            len += length(path[i] - path[i - 1]);
        }
        vec3 bin = cross(tang[i], nrm);
        for (int k = 0; k <= seg; ++k) {
            float a = 2 * kPi * float(k) / seg;
            vec3 d = nrm * std::cos(a) + bin * std::sin(a);
            vec3 p = path[i] + d * r;
            vertices.push_back({p.x, p.y, p.z, d.x, d.y, d.z, float(k) / seg * 2 * kPi * r, len});
        }
    }
    uint32_t ring = uint32_t(seg + 1);
    for (uint32_t i = 0; i + 1 < n; ++i)
        for (uint32_t k = 0; k < uint32_t(seg); ++k) {
            uint32_t a = b0 + i * ring + k, b = a + 1, c = a + ring, d = c + 1;
            indices.insert(indices.end(), {a, b, c, b, d, c});
        }
    if (caps) {
        for (int end = 0; end < 2; ++end) {
            size_t i = end ? n - 1 : 0;
            vec3 nn = end ? tang[i] : -tang[i];
            uint32_t c0 = uint32_t(vertices.size());
            vertices.push_back({path[i].x, path[i].y, path[i].z, nn.x, nn.y, nn.z, 0, 0});
            uint32_t rs = b0 + uint32_t(i) * ring;
            for (int k = 0; k <= seg; ++k) {
                const Vertex& v = vertices[rs + k];
                vertices.push_back({v.px, v.py, v.pz, nn.x, nn.y, nn.z, 0, 0});
            }
            for (uint32_t k = 0; k < uint32_t(seg); ++k) {
                if (end) indices.insert(indices.end(), {c0, c0 + 1 + k, c0 + 2 + k});
                else indices.insert(indices.end(), {c0, c0 + 2 + k, c0 + 1 + k});
            }
        }
    }
}

void MeshBuilder::sheet(int nu, int nv, const std::function<vec3(float, float)>& f) {
    nu = std::max(1, nu);
    nv = std::max(1, nv);
    uint32_t b0 = uint32_t(vertices.size());
    const float e = 1e-3f;
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            float s = float(i) / nu, t = float(j) / nv;
            vec3 p = f(s, t);
            vec3 ds = f(std::fmin(s + e, 1.0f), t) - f(std::fmax(s - e, 0.0f), t);
            vec3 dt = f(s, std::fmin(t + e, 1.0f)) - f(s, std::fmax(t - e, 0.0f));
            vec3 n = normalize(cross(ds, dt));
            vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, s, t});
        }
    // Metric UVs: accumulate arc length along s and t of the middle lines.
    uint32_t w = uint32_t(nu + 1);
    for (int j = 0; j <= nv; ++j) {
        float acc = 0;
        for (int i = 0; i <= nu; ++i) {
            Vertex& v = vertices[b0 + j * w + i];
            if (i > 0) {
                const Vertex& pv = vertices[b0 + j * w + i - 1];
                acc += length(vec3(v.px - pv.px, v.py - pv.py, v.pz - pv.pz));
            }
            v.u = acc;
        }
    }
    for (int i = 0; i <= nu; ++i) {
        float acc = 0;
        for (int j = 0; j <= nv; ++j) {
            Vertex& v = vertices[b0 + j * w + i];
            if (j > 0) {
                const Vertex& pv = vertices[b0 + (j - 1) * w + i];
                acc += length(vec3(v.px - pv.px, v.py - pv.py, v.pz - pv.pz));
            }
            v.v = acc;
        }
    }
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            uint32_t a = b0 + j * w + i, b = a + 1, c = a + w, d = c + 1;
            indices.insert(indices.end(), {a, b, d, a, d, c});
        }
}

void MeshBuilder::extrude(const std::vector<vec2>& poly, float y0, float y1) {
    size_t n = poly.size();
    if (n < 3) return;
    // Orientation: signed area in (x, z); make it counter-clockwise when seen from +Y
    // (with +Z towards the viewer's bottom, that is a negative area in x-z).
    float area = 0;
    for (size_t i = 0; i < n; ++i) {
        const vec2 &a = poly[i], &b = poly[(i + 1) % n];
        area += a.x * b.y - b.x * a.y;
    }
    std::vector<vec2> p = poly;
    if (area > 0) std::reverse(p.begin(), p.end());
    // Sides
    for (size_t i = 0; i < n; ++i) {
        vec2 a = p[i], b = p[(i + 1) % n];
        quad(vec3(a.x, y0, a.y), vec3(b.x - a.x, 0, b.y - a.y), vec3(0, y1 - y0, 0));
    }
    // Caps by ear clipping
    std::vector<int> idx(n);
    for (size_t i = 0; i < n; ++i) idx[i] = int(i);
    std::vector<std::array<int, 3>> tris;
    auto cross2 = [](vec2 o, vec2 a, vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    int guard = 0;
    while (idx.size() > 3 && guard++ < 10000) {
        bool clipped = false;
        for (size_t k = 0; k < idx.size(); ++k) {
            int i0 = idx[(k + idx.size() - 1) % idx.size()], i1 = idx[k], i2 = idx[(k + 1) % idx.size()];
            if (cross2(p[i0], p[i1], p[i2]) >= 0) continue;  // reflex for this winding
            bool inside = false;
            for (int j : idx) {
                if (j == i0 || j == i1 || j == i2) continue;
                if (cross2(p[i0], p[i1], p[j]) < 0 && cross2(p[i1], p[i2], p[j]) < 0 && cross2(p[i2], p[i0], p[j]) < 0) {
                    inside = true;
                    break;
                }
            }
            if (inside) continue;
            tris.push_back({i0, i1, i2});
            idx.erase(idx.begin() + long(k));
            clipped = true;
            break;
        }
        if (!clipped) break;
    }
    if (idx.size() == 3) tris.push_back({idx[0], idx[1], idx[2]});
    for (int cap = 0; cap < 2; ++cap) {
        float y = cap ? y1 : y0;
        vec3 nn(0, cap ? 1.0f : -1.0f, 0);
        uint32_t b0 = uint32_t(vertices.size());
        for (const vec2& q : p) vertices.push_back({q.x, y, q.y, nn.x, nn.y, nn.z, q.x, q.y});
        for (auto& t : tris) {
            // Ensure the triangle faces +Y on top, -Y at the bottom.
            vec3 A(p[t[0]].x, 0, p[t[0]].y), B(p[t[1]].x, 0, p[t[1]].y), C(p[t[2]].x, 0, p[t[2]].y);
            bool up = cross(B - A, C - A).y > 0;
            if (up == bool(cap)) indices.insert(indices.end(), {b0 + t[0], b0 + t[1], b0 + t[2]});
            else indices.insert(indices.end(), {b0 + t[0], b0 + t[2], b0 + t[1]});
        }
    }
}

void MeshBuilder::transform(const mat4& m) {
    mat4 nm = inverse(m);  // normals use the inverse transpose
    for (Vertex& v : vertices) {
        vec3 p = transformPoint(m, vec3(v.px, v.py, v.pz));
        vec3 n(nm.at(0, 0) * v.nx + nm.at(1, 0) * v.ny + nm.at(2, 0) * v.nz,
               nm.at(0, 1) * v.nx + nm.at(1, 1) * v.ny + nm.at(2, 1) * v.nz,
               nm.at(0, 2) * v.nx + nm.at(1, 2) * v.ny + nm.at(2, 2) * v.nz);
        n = normalize(n);
        v.px = p.x; v.py = p.y; v.pz = p.z;
        v.nx = n.x; v.ny = n.y; v.nz = n.z;
    }
    // A mirroring transform flips the winding.
    vec3 c0(m.at(0, 0), m.at(1, 0), m.at(2, 0)), c1(m.at(0, 1), m.at(1, 1), m.at(2, 1)), c2(m.at(0, 2), m.at(1, 2), m.at(2, 2));
    if (dot(cross(c0, c1), c2) < 0)
        for (size_t i = 0; i + 2 < indices.size(); i += 3) std::swap(indices[i + 1], indices[i + 2]);
}

void MeshBuilder::append(const MeshBuilder& o) {
    uint32_t base = uint32_t(vertices.size());
    vertices.insert(vertices.end(), o.vertices.begin(), o.vertices.end());
    for (uint32_t i : o.indices) indices.push_back(base + i);
}

int Scene::addTexture(const std::string& name, const std::function<vec4(float, float)>& fn,
                      const std::function<float(float, float)>& heightFn, float bump,
                      const std::function<float(float, float)>& opacityFn) {
    for (size_t i = 0; i < textures.size(); ++i)
        if (textures[i].name == name) return int(i);
    const uint32_t S = kTextureSize;
    Texture t;
    t.name = name;
    t.albedoRough.resize(size_t(S) * S);
    std::vector<float> h;
    if (heightFn) h.resize(size_t(S) * S);
    auto toSrgb8 = [](float c) {
        c = clampf(c, 0.0f, 1.0f);
        float s = c <= 0.0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
        return uint32_t(s * 255.0f + 0.5f);
    };
    unsigned nt = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    std::vector<std::thread> pool;
    for (unsigned w = 0; w < nt; ++w)
        pool.emplace_back([&, w] {
            for (uint32_t y = w; y < S; y += nt)
                for (uint32_t x = 0; x < S; ++x) {
                    float u = (x + 0.5f) / S, v = (y + 0.5f) / S;
                    vec4 c = fn(u, v);  // albedo is linear here, encoded to sRGB below
                    uint32_t a = uint32_t(clampf(c.w, 0.0f, 1.0f) * 255.0f + 0.5f);
                    t.albedoRough[size_t(y) * S + x] = toSrgb8(c.x) | (toSrgb8(c.y) << 8) | (toSrgb8(c.z) << 16) | (a << 24);
                    if (heightFn) h[size_t(y) * S + x] = heightFn(u, v);
                }
        });
    for (auto& th : pool) th.join();
    std::vector<uint8_t> op;
    if (opacityFn) {
        op.resize(size_t(S) * S);
        for (uint32_t y = 0; y < S; ++y)
            for (uint32_t x = 0; x < S; ++x)
                op[size_t(y) * S + x] = uint8_t(clampf(opacityFn((x + 0.5f) / S, (y + 0.5f) / S), 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    if (heightFn || opacityFn) {
        if (!heightFn) h.assign(size_t(S) * S, 0.5f);
        t.normal.resize(size_t(S) * S);
        for (uint32_t y = 0; y < S; ++y)
            for (uint32_t x = 0; x < S; ++x) {
                float hl = h[size_t(y) * S + (x + S - 1) % S], hr = h[size_t(y) * S + (x + 1) % S];
                float hu = h[size_t((y + S - 1) % S) * S + x], hd = h[size_t((y + 1) % S) * S + x];
                vec3 n = normalize(vec3(-(hr - hl) * bump * 0.5f * float(S) / 64.0f, -(hd - hu) * bump * 0.5f * float(S) / 64.0f, 1.0f));
                uint32_t r = uint32_t((n.x * 0.5f + 0.5f) * 255.0f + 0.5f), g = uint32_t((n.y * 0.5f + 0.5f) * 255.0f + 0.5f);
                uint32_t b = op.empty() ? 255u : op[size_t(y) * S + x];
                t.normal[size_t(y) * S + x] = r | (g << 8) | (b << 16) | (255u << 24);
            }
    }
    textures.push_back(std::move(t));
    return int(textures.size() - 1);
}

}  // namespace d3::gfx
