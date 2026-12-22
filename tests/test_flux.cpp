// The volume of indirect light against an independent path tracer (brute force over the triangles, no code shared
// with Flux), in a room with a window, a red wall and a table. Built only with D3_FLUX_DIR.
#include <cmath>
#include <cstdio>
#include <random>

#include "flux_volume.h"

using namespace d3;
using namespace d3::gfx;

static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++failed; } } while (0)

static float decode(uint32_t v, int channel) { return float(v >> (9 * channel) & 511) * std::ldexp(1.0f, int(v >> 27) - 24); }  // RGB9_E5

// What shaders/flux.glsl does, without the blend between levels.
static vec3 sample(const IndirectVolume::Info& in, const std::vector<uint32_t>& tex, vec3 p, vec3 n) {
    const int c = in.cells;
    for (int l = 0; l < in.levels; ++l) {
        const vec3 q0 = (p - in.level[l].corner) * (1 / in.level[l].cell);
        if (std::fmin(q0.x, std::fmin(q0.y, q0.z)) < 1.5f || std::fmax(q0.x, std::fmax(q0.y, q0.z)) > float(c) - 1.5f) continue;
        const vec3 q = q0 + n;
        vec3 sum(0.0f);
        for (int a = 0; a < 3; ++a) {
            const int side = 2 * a + (n[a] >= 0 ? 0 : 1);
            float f[3];
            int i[3];
            for (int k = 0; k < 3; ++k) { const float x = clampf(q[k], 0.5f, float(c) - 0.5f) - 0.5f; i[k] = std::min(int(x), c - 2); f[k] = x - float(i[k]); }
            for (int k = 0; k < 8; ++k) {
                const int x = i[0] + (k & 1), y = i[1] + (k >> 1 & 1), z = i[2] + (k >> 2);
                const float w = ((k & 1) ? f[0] : 1 - f[0]) * ((k >> 1 & 1) ? f[1] : 1 - f[1]) * ((k >> 2) ? f[2] : 1 - f[2]) * n[a] * n[a];
                const uint32_t t = tex[size_t(side / 2 * c + x) + size_t(3 * c) * (size_t((side & 1) * c + y) + size_t(2 * c) * size_t(l * c + z))];
                sum += vec3(decode(t, 0), decode(t, 1), decode(t, 2)) * w;
            }
        }
        return sum * in.luxPerUnit;
    }
    return vec3(0.0f);
}

struct Tracer {
    const Scene& s;
    const IndirectLights& l;
    std::mt19937 rng{7};
    float u() { return float(rng() >> 8) * (1.0f / 16777216.0f); }
    struct Hit { float t = 1e30f; vec3 n; uint32_t material = 0; };
    Hit trace(vec3 o, vec3 d) const {
        Hit h;
        for (const DrawItem& dr : s.draws)
            for (uint32_t k = 0; k < dr.indexCount; k += 3) {
                vec3 v[3];
                for (uint32_t j = 0; j < 3; ++j) { const Vertex& p = s.vertices[size_t(int64_t(s.indices[dr.firstIndex + k + j]) + dr.vertexOffset)]; v[j] = transformPoint(dr.model, vec3(p.px, p.py, p.pz)); }
                const vec3 e1 = v[1] - v[0], e2 = v[2] - v[0], q = cross(d, e2);
                const float det = dot(e1, q);
                if (std::fabs(det) < 1e-9f) continue;
                const vec3 r = o - v[0], w = cross(r, e1);
                const float a = dot(r, q) / det, b = dot(d, w) / det, t = dot(e2, w) / det;
                if (a < 0 || b < 0 || a + b > 1 || t < 1e-4f || t >= h.t) continue;
                h.t = t; h.material = dr.material; h.n = normalize(cross(e1, e2));
                if (dot(h.n, d) > 0) h.n = h.n * -1.0f;
            }
        return h;
    }
    float pane(vec3 o, vec3 d, float t) const {  // the window opening lets 0.8 pass
        const vec3 a = s.room.windowMin, b = s.room.windowMax;
        const float k = (a.z - o.z) / d.z;
        if (!(k > 0 && k < t)) return 1;
        const vec3 p = o + d * k;
        return p.x > a.x && p.x < b.x && p.y > a.y && p.y < b.y ? 0.8f : 1.0f;
    }
    vec3 sky(vec3 d) const { return d.y < 0 ? l.skyGround : l.skyHorizon + (l.skyZenith - l.skyHorizon) * d.y; }
    vec3 lobe(vec3 n) {  // cosine-weighted
        const float r = std::sqrt(u()), ph = 2 * kPi * u();
        const vec3 a = normalize(cross(std::fabs(n.x) > 0.5f ? vec3(0, 1, 0) : vec3(1, 0, 0), n)), b = cross(n, a);
        return normalize(a * (r * std::cos(ph)) + b * (r * std::sin(ph)) + n * std::sqrt(std::fmax(0.0f, 1 - r * r)));
    }
    vec3 direct(vec3 p, vec3 n) {
        vec3 e(0.0f);
        const float c = dot(n, l.toSun);
        if (c > 0 && l.sunLux.y > 0 && trace(p, l.toSun).t > 1e29f) e += l.sunLux * (c * pane(p, l.toSun, 1e30f));
        if (l.lampOn) {
            const vec3 d = l.lampPos - p;
            const float r = length(d);
            const vec3 dn = d * (1 / r);
            if (dot(dn, n) > 0 && dn.y > 0 && trace(p, dn).t > r) { const float k = dn.y; e += l.lampCandela * ((3 * k * k - 2 * k * k * k) * dot(dn, n) / (r * r)); }
        }
        return e;
    }
    vec3 indirect(vec3 p, vec3 n, int paths) {
        vec3 sum(0.0f);
        for (int i = 0; i < paths; ++i) {
            vec3 o = p + n * 1e-3f, dir = lobe(n), w(kPi);
            for (int b = 0; b < 12; ++b) {
                const Hit h = trace(o, dir);
                w = w * pane(o, dir, h.t);
                if (h.t > 1e29f) { const vec3 k = sky(dir); sum += vec3(w.x * k.x, w.y * k.y, w.z * k.z); break; }
                const vec3 a = s.materials[h.material].albedo;
                w = vec3(w.x * a.x, w.y * a.y, w.z * a.z);
                o = o + dir * h.t + h.n * 1e-3f;
                const vec3 e = direct(o, h.n) * (1 / kPi);
                sum += vec3(w.x * e.x, w.y * e.y, w.z * e.z);
                dir = lobe(h.n);
            }
        }
        return sum * (1.0f / float(paths));
    }
};

static std::vector<uint32_t> texture(const IndirectVolume& v) {
    const auto in = v.info();
    std::vector<uint32_t> t(size_t(6 * in.cells * in.cells) * size_t(in.cells * in.levels));
    for (int l = 0; l < in.levels; ++l) v.fill(l, t.data());
    return t;
}

int main() {
    Scene s;
    auto mat = [&](vec3 a) { Material m; m.albedo = a; return s.addMaterial(m); };
    const uint32_t grey = mat({0.6f, 0.6f, 0.6f}), red = mat({0.65f, 0.12f, 0.08f}), wood = mat({0.4f, 0.27f, 0.15f}), lamp = mat({0.9f, 0.9f, 0.9f});
    s.room.interiorMin = {0, 0, 0}; s.room.interiorMax = {4, 2.7f, 3.5f};
    s.room.windowMin = {1.2f, 0.9f, 3.5f}; s.room.windowMax = {2.8f, 2.3f, 3.5f};
    s.room.lampMaterial = lamp;
    MeshBuilder b;
    const float t = 0.2f;
    b.box({-t, -t, -t}, {4 + t, 0, 3.5f + t}); s.add(b, wood);
    b.box({-t, 2.7f, -t}, {4 + t, 2.7f + t, 3.5f + t}); s.add(b, grey);
    b.box({-t, 0, -t}, {0, 2.7f, 3.5f}); s.add(b, red);
    b.box({4, 0, -t}, {4 + t, 2.7f, 3.5f}); s.add(b, grey);
    b.box({0, 0, -t}, {4, 2.7f, 0}); s.add(b, grey);
    b.box({-t, 0, 3.5f}, {1.2f, 2.7f, 3.5f + t}); s.add(b, grey);
    b.box({2.8f, 0, 3.5f}, {4 + t, 2.7f, 3.5f + t}); s.add(b, grey);
    b.box({1.2f, 0, 3.5f}, {2.8f, 0.9f, 3.5f + t}); s.add(b, grey);
    b.box({1.2f, 2.3f, 3.5f}, {2.8f, 2.7f, 3.5f + t}); s.add(b, grey);
    const size_t table = s.draws.size();
    b.box({1.4f, 0, 1.4f}, {2.6f, 0.75f, 2.2f}); s.add(b, wood);

    struct Point { const char* name; vec3 p, n; };
    const Point pts[] = {{"floor by the window", {2, 0, 3}, {0, 1, 0}}, {"floor at the back", {3.4f, 0, 0.5f}, {0, 1, 0}}, {"floor by the red wall", {0.4f, 0, 1.2f}, {0, 1, 0}},
                         {"table top", {2, 0.75f, 1.8f}, {0, 1, 0}}, {"ceiling", {2, 2.7f, 1.5f}, {0, -1, 0}}, {"ceiling at the back", {0.6f, 2.7f, 0.5f}, {0, -1, 0}},
                         {"back wall", {2, 1.4f, 0}, {0, 0, 1}}, {"right wall", {4, 1.2f, 1.6f}, {-1, 0, 0}}, {"red wall", {0, 1.2f, 1.6f}, {1, 0, 0}}, {"window wall", {0.5f, 1.2f, 3.5f}, {0, 0, -1}}};
    IndirectLights day;
    day.camera = {2, 1.5f, 1.2f};
    day.toSun = normalize(vec3(0.25f, 0.7f, 1.0f));
    day.sunLux = {70000, 66000, 58000};
    day.skyZenith = {2500, 3500, 6000}; day.skyHorizon = {6000, 7000, 8000}; day.skyGround = {3000, 2900, 2600};
    IndirectLights night;
    night.camera = day.camera;
    night.sunLux = night.skyZenith = night.skyHorizon = night.skyGround = vec3(0.0f);
    night.lampOn = true; night.lampPos = {2, 2.6f, 1.75f}; night.lampCandela = {330, 240, 150};

    for (int cells : {64, 32}) {
        FluxOptions o;
        o.cells = cells; o.cellSize = 8.0f / float(cells); o.settleCycles = 16;
        for (const IndirectLights* l : {&day, &night}) {
            auto v = makeFluxVolume(s, o);
            v->update(*l);
            const auto tex = texture(*v);
            const auto in = v->info();
            Tracer tr{s, *l};
            double err = 0, mean = 0, uniform = 0;
            std::vector<float> ref;
            for (const Point& p : pts) {
                const vec3 r = tr.indirect(p.p, p.n, 1500), f = sample(in, tex, p.p, p.n);
                if (cells == 64) std::printf("  %-22s path tracer %7.0f lx, volume %7.0f lx  (red/green %.2f, %.2f)\n", p.name, double(luminance(r)), double(luminance(f)), double(r.x / r.y), double(f.x / f.y));
                ref.push_back(luminance(r));
                mean += luminance(r);
                err += std::pow(double(luminance(f) - luminance(r)), 2);
            }
            const double n = double(ref.size());
            mean /= n;
            for (float r : ref) uniform += std::pow(double(r) - mean, 2);
            const double rms = std::sqrt(err / n) / mean, flat = std::sqrt(uniform / n) / mean;
            std::printf("%d cells, %s: rms error %.1f %% of the mean %.0f lx; the best uniform value: %.1f %%\n", cells, l == &day ? "day" : "lamp", 100 * rms, mean, 100 * flat);
            CHECK(rms < (cells == 64 ? 0.15 : 0.25));
            CHECK(rms < flat);
        }
    }
    // The light follows: the lamp goes out, and a draw that moves is taken over.
    FluxOptions o;
    o.cells = 32; o.cellSize = 0.25f;
    auto v = makeFluxVolume(s, o);
    v->update(night);
    CHECK(luminance(v->meanAt({2, 1.5f, 1.2f})) > 5);
    IndirectLights dark = night;
    dark.lampOn = false;
    int frames = 0;
    const float before = luminance(v->meanAt({2, 1.5f, 1.2f}));
    while (frames < 2000 && luminance(v->meanAt({2, 1.5f, 1.2f})) > 0.05f * before) { v->update(dark); ++frames; }
    std::printf("lamp off: 95 %% gone after %d updates\n", frames);
    CHECK(frames < 600);
    s.draws[table].model = translate({0, 5, 0});
    v->update(dark);
    CHECK(v->stats().meshes == 11);  // ten at first, one replaced
    std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
    return failed ? 1 : 0;
}
