// The volume of indirect light against an independent path tracer (brute force over the triangles, no code shared
// with Flux), in a room with a window, a red wall and a table. Built only with D3_FLUX_DIR.
#include <cmath>
#include <cstdio>
#include <iterator>
#include <random>

#include "flux_volume.h"

using namespace d3;
using namespace d3::gfx;

static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++failed; } } while (0)

static float decode(uint32_t v, int channel) { return float(v >> (9 * channel) & 511) * std::ldexp(1.0f, int(v >> 27) - 24); }  // RGB9_E5

// What shaders/flux.glsl does, without the blend between levels.
static vec3 sample(const IndirectVolume::Info& in, const std::vector<uint32_t>& tex, vec3 p, vec3 n, vec3 eye) {
    const int c = in.cells;
    const size_t W = size_t(3 * c), H = size_t(2 * c);
    for (int l = 0; l < in.levels; ++l) {
        const vec3 q0 = (p - in.level[l].corner) * (1 / in.level[l].cell);
        if (std::fmin(q0.x, std::fmin(q0.y, q0.z)) < 1.5f || std::fmax(q0.x, std::fmax(q0.y, q0.z)) > float(c) - 1.5f) continue;
        const auto inside = [&](vec3 v) { for (int k = 0; k < 3; ++k) v[k] = clampf(v[k], 1.01f, float(c) - 1.01f); return v; };
        vec3 q = inside(q0 + n * 0.5f + normalize(eye - p) * 0.1f), f, at;
        int cell[3], way[3][2];  // way: twentieths to a surface, + and - side, 21: none
        const auto look = [&] {
            const uint32_t t = tex[size_t(l % 3 * c + cell[0]) + W * (size_t(l / 3 * c + cell[1]) + H * size_t(in.levels * c + cell[2]))];
            for (int k = 0; k < 3; ++k) { const int v = int(decode(t, k) * 16 + 0.5f); way[k][0] = v % 22; way[k][1] = v / 22; f[k] = q[k] - float(cell[k]) - 0.5f; }
        };
        const auto near = [&] { for (int k = 0; k < 3; ++k) cell[k] = int(q[k]); look(); };
        near();
        bool closed = true, moved = false;
        int to[3] = {cell[0], cell[1], cell[2]};
        bool first[3] = {}, more[3], again = false, back = false;
        for (int k = 0; k < 3; ++k) {
            closed = closed && way[k][0] < 21 && way[k][1] < 21;
            if (std::fabs(n[k]) <= 0.7f && std::fabs(f[k]) >= 0.05f * float(way[k][f[k] < 0])) { to[k] += f[k] < 0 ? -1 : 1; moved = first[k] = true; }
        }
        const auto cut = [&](int k) { return std::fabs(n[k]) <= 0.7f && std::fabs(f[k]) >= 0.05f * float(way[k][f[k] < 0]); };
        if (moved) {
            const int home[3] = {cell[0], cell[1], cell[2]};
            for (int k = 0; k < 3; ++k) cell[k] = to[k];
            look();
            for (int k = 0; k < 3; ++k) { more[k] = !first[k] && cut(k); again = again || more[k]; }
            if (again) {  // round an outer edge: over the other neighbour first
                for (int k = 0; k < 3; ++k) cell[k] = home[k] + (more[k] ? (f[k] < 0 ? -1 : 1) : 0);
                look();
                for (int k = 0; k < 3; ++k) { to[k] = cell[k]; if (first[k] && cut(k)) { to[k] += f[k] < 0 ? -1 : 1; back = true; } }
                if (back) { for (int k = 0; k < 3; ++k) cell[k] = to[k]; look(); }
            }
        }
        else if (closed) { q = inside(q + n * 0.5f); near(); }
        const float top = std::fmax(std::fabs(n.x), std::fmax(std::fabs(n.y), std::fabs(n.z)));
        float s = clampf((top - 0.9f) / 0.09f, 0, 1);
        s = s * s * (3 - 2 * s);
        f = f - n * (dot(f, n) * s);
        const auto open = [&] { for (int k = 0; k < 3; ++k) f[k] = way[k][f[k] < 0] < 21 ? 0.0f : clampf(f[k], -0.5f, 0.5f); };
        open();
        // Round an outer edge: the cell across, seen from the neighbour that counts most.
        const float ax = std::fabs(f.x), ay = std::fabs(f.y), az = std::fabs(f.z), big = std::fmax(ax, std::fmax(ay, az));
        if (ax + ay + az - big >= 0.001f) {
            const vec3 keep = f;
            const int m = ax == big ? 0 : ay == big ? 1 : 2, home[3] = {cell[0], cell[1], cell[2]};
            const auto sgn = [&](int k) { return keep[k] < 0 ? -1 : 1; };
            const auto crosses = [&](int k) { return keep[k] != 0 && std::fabs(keep[k]) >= 0.05f * float(way[k][keep[k] < 0]); };
            cell[m] += sgn(m);
            look();
            bool over[3] = {}, any = false, shut[3];
            for (int k = 0; k < 3; ++k) {
                shut[k] = k != m && way[k][keep[k] < 0] < 21;
                over[k] = k != m && std::fabs(n[k]) <= 0.7f && crosses(k);
                any = any || over[k];
            }
            bool behind = false;
            if (any) {
                for (int k = 0; k < 3; ++k) cell[k] = home[k] + (over[k] ? sgn(k) : 0);
                look();
                behind = crosses(m);
            }
            for (int k = 0; k < 3; ++k) cell[k] = home[k] + (behind && (k == m || over[k]) ? sgn(k) : 0);
            if (behind) { look(); f = f - n * (dot(f, n) * s); open(); }
            else for (int k = 0; k < 3; ++k) f[k] = shut[k] ? 0.0f : keep[k];
        }
        for (int k = 0; k < 3; ++k) at[k] = float(cell[k]) + 0.5f + f[k];
        vec3 sum(0.0f);
        for (int a = 0; a < 3; ++a) {
            if (n[a] * n[a] < 0.004f) continue;
            const int side = 2 * a + (n[a] >= 0 ? 0 : 1);
            float g[3];
            int i[3];
            for (int k = 0; k < 3; ++k) { const float x = at[k] - 0.5f; i[k] = std::min(int(x), c - 2); g[k] = x - float(i[k]); }
            for (int k = 0; k < 8; ++k) {
                const int x = i[0] + (k & 1), y = i[1] + (k >> 1 & 1), z = i[2] + (k >> 2);
                const float w = ((k & 1) ? g[0] : 1 - g[0]) * ((k >> 1 & 1) ? g[1] : 1 - g[1]) * ((k >> 2) ? g[2] : 1 - g[2]) * n[a] * n[a];
                const uint32_t t = tex[size_t(side / 2 * c + x) + W * (size_t((side & 1) * c + y) + H * size_t(l * c + z))];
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
    std::vector<uint32_t> t(size_t(6 * in.cells * in.cells) * size_t(in.cells * (in.levels + 1)));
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
    // Three centimetres from the next wall: nothing from the other side of it may come in.
    const Point corners[] = {{"floor, corner", {0.03f, 0, 0.03f}, {0, 1, 0}}, {"right wall at the floor", {4, 0.03f, 1.6f}, {-1, 0, 0}}, {"ceiling, window wall", {2, 2.7f, 3.47f}, {0, -1, 0}},
                             {"back wall, corner", {3.97f, 1.2f, 0}, {0, 0, 1}}, {"window wall, corner", {0.03f, 1.2f, 3.5f}, {0, 0, -1}}, {"red wall, corner", {0, 1.2f, 0.03f}, {1, 0, 0}}};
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
                const vec3 r = tr.indirect(p.p, p.n, 1500), f = sample(in, tex, p.p, p.n, l->camera);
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
            double near = 0, nearMean = 0;
            for (const Point& p : corners) {
                const vec3 r = tr.indirect(p.p, p.n, 1500), f = sample(in, tex, p.p, p.n, l->camera);
                if (cells == 64) std::printf("  %-24s path tracer %7.0f lx, volume %7.0f lx\n", p.name, double(luminance(r)), double(luminance(f)));
                near += std::pow(double(luminance(f) - luminance(r)), 2);
                nearMean += luminance(r);
            }
            const double count = double(std::size(corners));
            nearMean /= count;
            std::printf("%d cells, %s, in corners: rms error %.1f %% of the mean %.0f lx\n", cells, l == &day ? "day" : "lamp", 100 * std::sqrt(near / count) / nearMean, nearMean);
            CHECK(std::sqrt(near / count) / nearMean < 0.35);
        }
    }
    // A closed room without light behind a wall of 2 cm, thinner than any cell: it stays dark up to its edges.
    {
        Scene two;
        const uint32_t white = two.addMaterial([] { Material m; m.albedo = vec3(0.7f); return m; }());
        two.room = s.room;
        two.room.windowMin = two.room.windowMax = {0, 0, 0};
        two.room.interiorMax = {6, 2.5f, 3};
        MeshBuilder k;
        k.box({-t, -t, -t}, {6 + t, 0, 3 + t}); two.add(k, white);
        k.box({-t, 2.5f, -t}, {6 + t, 2.5f + t, 3 + t}); two.add(k, white);
        k.box({-t, 0, -t}, {0, 2.5f, 3 + t}); two.add(k, white);
        k.box({6, 0, -t}, {6 + t, 2.5f, 3 + t}); two.add(k, white);
        k.box({0, 0, -t}, {6, 2.5f, 0}); two.add(k, white);
        k.box({0, 0, 3}, {6, 2.5f, 3 + t}); two.add(k, white);
        k.box({3.0f, 0, 0}, {3.02f, 2.5f, 3}); two.add(k, white);
        IndirectLights lampOnly = night;
        lampOnly.lampPos = {1.5f, 2.2f, 1.5f};
        for (int cells : {64, 32}) {
            FluxOptions o;
            o.cells = cells; o.cellSize = 8.0f / float(cells);
            auto v = makeFluxVolume(two, o);
            const vec3 bright(1.5f, 1.4f, 1.5f), dark(4.5f, 1.4f, 1.5f);
            lampOnly.camera = {3, 1.4f, 1.5f};
            v->update(lampOnly);
            const auto tex = texture(*v);
            const auto in = v->info();
            const Point lit[] = {{"floor", {2.97f, 0, 1.5f}, {0, 1, 0}}, {"back wall", {2.97f, 1.2f, 0}, {0, 0, 1}}, {"between", {3.0f, 1.2f, 1.5f}, {-1, 0, 0}}};
            const Point unlit[] = {{"floor", {3.05f, 0, 1.5f}, {0, 1, 0}}, {"back wall", {3.05f, 1.2f, 0}, {0, 0, 1}}, {"ceiling", {3.05f, 2.5f, 1.5f}, {0, -1, 0}}, {"between", {3.02f, 1.2f, 1.5f}, {1, 0, 0}},
                                   {"between, low", {3.02f, 0.03f, 0.03f}, {1, 0, 0}}};
            double least = 1e30, most = 0;
            for (const Point& p : lit) least = std::fmin(least, double(luminance(sample(in, tex, p.p, p.n, bright))));
            for (const Point& p : unlit) most = std::fmax(most, double(luminance(sample(in, tex, p.p, p.n, dark))));
            std::printf("%d cells, dark room next door: at most %.3f lx, on the lit side at least %.1f lx\n", cells, most, least);
            CHECK(least > 1);
            // The lookup may only pass on what the cells beside the point on its own side of the wall hold.
            for (const Point& p : unlit) {
                const auto& lv = in.level[0];
                const int side = p.n.x > 0.5f ? 0 : p.n.y > 0.5f ? 2 : p.n.y < -0.5f ? 3 : 4;
                const size_t c = size_t(cells), W = 3 * c, H = 2 * c;
                double own = 0;
                for (size_t z = 0; z < c; ++z) for (size_t y = 0; y < c; ++y) for (size_t x = 0; x < c; ++x) {
                    const vec3 at = lv.corner + vec3(float(x) + 0.5f, float(y) + 0.5f, float(z) + 0.5f) * lv.cell, d = at - p.p;
                    if (at.x < 3.02f || std::fabs(d.x) > 1.5f * lv.cell || std::fabs(d.y) > 1.5f * lv.cell || std::fabs(d.z) > 1.5f * lv.cell) continue;
                    const uint32_t t = tex[size_t(side >> 1) * c + x + W * (size_t(side & 1) * c + y + H * z)];
                    own = std::fmax(own, double(luminance(vec3(decode(t, 0), decode(t, 1), decode(t, 2)))) * double(in.luxPerUnit));
                }
                CHECK(double(luminance(sample(in, tex, p.p, p.n, dark))) <= 1.01 * own + 1e-3);
            }
            CHECK(most < 0.01 * least);  // the whole way from the lamp to the pixel
        }
    }
    // A closed box of 2 cm walls with the lamp in it, at several places between the cells: the floor round its outer edges stays dark.
    for (int cells : {64, 32}) {
        double most = 0, least = 1e30;
        for (int turn = 0; turn < 4; ++turn) {
            Scene two;
            const uint32_t white = two.addMaterial([] { Material m; m.albedo = vec3(0.7f); return m; }());
            two.room = s.room;
            two.room.windowMin = two.room.windowMax = {0, 0, 0};
            const float x = 1.5f + 0.037f * float(turn), z = 1.2f + 0.053f * float(turn), w = 0.02f, top = 1.5f;
            MeshBuilder k;
            k.box({-t, -t, -t}, {4 + t, 0, 3.5f + t}); two.add(k, white);
            k.box({-t, 2.7f, -t}, {4 + t, 2.7f + t, 3.5f + t}); two.add(k, white);
            k.box({-t, 0, -t}, {0, 2.7f, 3.5f + t}); two.add(k, white);
            k.box({4, 0, -t}, {4 + t, 2.7f, 3.5f + t}); two.add(k, white);
            k.box({0, 0, -t}, {4, 2.7f, 0}); two.add(k, white);
            k.box({0, 0, 3.5f}, {4, 2.7f, 3.5f + t}); two.add(k, white);
            k.box({x, 0, z}, {x + 1, top, z + w}); two.add(k, white);
            k.box({x, 0, z + 1 - w}, {x + 1, top, z + 1}); two.add(k, white);
            k.box({x, 0, z + w}, {x + w, top, z + 1 - w}); two.add(k, white);
            k.box({x + 1 - w, 0, z + w}, {x + 1, top, z + 1 - w}); two.add(k, white);
            k.box({x, top, z}, {x + 1, top + w, z + 1}); two.add(k, white);
            IndirectLights in_ = night;
            in_.lampPos = {x + 0.5f, 1.3f, z + 0.5f};
            FluxOptions o;
            o.cells = cells; o.cellSize = 8.0f / float(cells);
            auto v = makeFluxVolume(two, o);
            v->update(in_);
            const auto tex = texture(*v);
            const auto in = v->info();
            for (int corner = 0; corner < 4; ++corner) {
                const float sx = corner & 1 ? 1.0f : -1.0f, sz = corner & 2 ? 1.0f : -1.0f;
                const vec3 edge(x + 0.5f + 0.5f * sx, 0, z + 0.5f + 0.5f * sz);
                const vec3 outside = edge + vec3(sx, 1.4f, sz), inside(x + 0.5f, 1.0f, z + 0.5f);
                for (int i = -12; i <= 12; ++i) for (int j = -12; j <= 12; ++j) {
                    const vec3 p = edge + vec3(float(i) * sx, 0, float(j) * sz) * 0.01f;
                    if (i >= -2 && j >= -2 && i <= 0 && j <= 0) continue;  // in the walls
                    if (i > 0 || j > 0) most = std::fmax(most, double(luminance(sample(in, tex, p, {0, 1, 0}, outside))));
                    else if (i < -2 && j < -2) least = std::fmin(least, double(luminance(sample(in, tex, p, {0, 1, 0}, inside))));
                }
            }
        }
        std::printf("%d cells, floor round a box with the lamp in it: at most %.3f lx, inside at least %.1f lx\n", cells, most, least);
        CHECK(least > 1);
        CHECK(most < 0.01 * least);
    }
    // A cloth over a room without a roof, sun from above: half of the light passes, so all light inside is halved.
    {
        double inside[2];
        for (int cloth = 0; cloth < 2; ++cloth) {
            Scene two;
            const uint32_t white = two.addMaterial([] { Material m; m.albedo = vec3(0.7f); return m; }());
            const uint32_t sheet = two.addMaterial([] { Material m; m.albedo = vec3(1.0f); m.transmission = 0.5f; return m; }());
            two.room = s.room;
            two.room.windowMin = two.room.windowMax = {0, 0, 0};
            MeshBuilder k;
            k.box({-t, -t, -t}, {4 + t, 0, 3.5f + t}); two.add(k, white);
            k.box({-t, 0, -t}, {0, 2.7f, 3.5f + t}); two.add(k, white);
            k.box({4, 0, -t}, {4 + t, 2.7f, 3.5f + t}); two.add(k, white);
            k.box({0, 0, -t}, {4, 2.7f, 0}); two.add(k, white);
            k.box({0, 0, 3.5f}, {4, 2.7f, 3.5f + t}); two.add(k, white);
            if (cloth) { k.quad({-t, 2.71f, -t}, {0, 0, 3.5f + 2 * t}, {4 + 2 * t, 0, 0}); two.add(k, sheet); }
            IndirectLights noon = day;
            noon.toSun = {0, 1, 0};
            noon.skyZenith = noon.skyHorizon = noon.skyGround = vec3(0.0f);
            FluxOptions o;
            o.cells = 32; o.cellSize = 0.25f;
            auto v = makeFluxVolume(two, o);
            v->update(noon);
            inside[cloth] = double(luminance(v->meanAt({2, 1.2f, 1.75f})));
        }
        std::printf("under a cloth that lets half through: %.3f of the light without it\n", inside[1] / inside[0]);
        CHECK(std::fabs(inside[1] / inside[0] - 0.5) < 0.05);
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
