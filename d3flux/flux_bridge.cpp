#include "flux_bridge.h"

#include <cmath>
#include <cstring>

#include "d3/core/jobs.h"
#include "d3/physics/d3/flux.h"
#include "d3/physics/d3/world.h"
#include "d3physics/src/d3/flux_impl.h"  // only for Bridge::fill(): where walls stand between cells is not in the public header yet

namespace fluxbridge {
using namespace d3;
using namespace d3::phys::dim3;

static Radiant rad(const float c[3]) { return {c[0], c[1], c[2], 0}; }
static Vec3 v3(const float c[3]) { return {c[0], c[1], c[2]}; }

struct Bridge::Data {
    World world;
    Flux flux;
    Jobs jobs;
    int lamp = -1;
    Lights last{};
    bool first = true;
    explicit Data(int threads) : jobs(threads) {}
};

Bridge::Bridge(int cells, float cellSize, int levels, int budget, int threads) : d_(new Data(threads)) {
    FluxParams& p = d_->flux.params;
    p.cells = cells; p.cellSize = cellSize; p.levels = levels; p.ratio = 2; p.budget = budget;
    // Few directions per cycle draw stripes and blotches on even walls; the mean of many does not.
    p.movingAverage = 16;
    p.settleCycles = 48;
    if (threads > 1) d_->flux.setJobs(&d_->jobs);
}
Bridge::~Bridge() = default;

void Bridge::setSurface(int index, const Surface& s) {
    FluxMaterial m;
    m.albedo = rad(s.albedo);
    m.emission = rad(s.exitance);
    if (s.through > 0) {
        // Reflection is in `through` already: index of refraction 1, the rest is absorption.
        m.clear = true; m.ior = 1; m.wallThickness = 0.005f;
        // Flux takes a mesh for one of the two skins of a sheet and charges the sun half the thickness for it. (The light of
        // the sky passes such a mesh unweakened: its sweeps know only the thickness of solids.)
        const float a = -std::log(std::fmin(s.through, 0.999f)) / (s.solid ? m.wallThickness : 0.5f * m.wallThickness);
        m.absorption = {a, a, a, a};
    }
    d_->flux.setMaterial(uint8_t(index), m);
}
int Bridge::addMesh(const float* xyz, int vertices, const uint32_t* indices, int triangles, int surface) {
    static_assert(sizeof(Vec3) == 3 * sizeof(float));
    auto mesh = buildMesh(reinterpret_cast<const Vec3*>(xyz), vertices, indices, triangles);
    if (!mesh || mesh->triangleCount() == 0) return -1;
    BodyDef b;
    b.type = BodyType::Static;
    b.material = uint8_t(surface);
    return d_->world.addMesh(b, mesh);
}
void Bridge::addPane(const float c[3], const float half[3], int surface) {
    BodyDef b;
    b.type = BodyType::Static;
    b.material = uint8_t(surface);
    b.position = {double(c[0]), double(c[1]), double(c[2])};
    d_->world.addBox(b, v3(half));
}
void Bridge::removeMesh(int id) { d_->world.destroyBody(id); }

// Is any of the n numbers off by more than half a percent of the largest?
static bool differs(const float* a, const float* b, int n) {
    float most = 0, off = 0;
    for (int i = 0; i < n; ++i) { most = std::fmax(most, std::fmax(std::fabs(a[i]), std::fabs(b[i]))); off = std::fmax(off, std::fabs(a[i] - b[i])); }
    return off > 0.005f * most;
}

void Bridge::update(const Lights& l, int settleCycles) {
    Data& d = *d_;
    // Told only when they change enough to be seen (the sun by a tenth of a degree). The sun creeps in every frame: told each
    // time, Flux takes the scene for one in motion, averages few cycles and never comes to rest. A still scene falls asleep
    // and costs nothing.
    const float turn = l.sunDir[0] * d.last.sunDir[0] + l.sunDir[1] * d.last.sunDir[1] + l.sunDir[2] * d.last.sunDir[2];
    if (d.first || turn < 1 - 1.5e-6f || differs(l.sun, d.last.sun, 3)) {
        d.flux.setSun({v3(l.sunDir), rad(l.sun)});
        std::memcpy(d.last.sunDir, l.sunDir, sizeof l.sunDir + sizeof l.sun);
    }
    if (d.first || differs(l.zenith, d.last.zenith, 9)) {
        d.flux.setSky({rad(l.zenith), rad(l.horizon), rad(l.ground)});
        std::memcpy(d.last.zenith, l.zenith, 3 * sizeof l.zenith);
    }
    if (l.lampOn != d.last.lampOn || std::memcmp(l.lampPos, d.last.lampPos, sizeof l.lampPos + sizeof l.lamp)) {
        LampDef def;
        // A lobe 3c^2 - 2c^3 over the half space: the total light of a Lambertian disk (c), nearly its shape.
        def.type = l.lampDown ? LampType::Spot : LampType::Point;
        def.innerAngle = 0; def.outerAngle = 1.5707963f;
        def.position = {double(l.lampPos[0]), double(l.lampPos[1]), double(l.lampPos[2])};
        def.intensity = rad(l.lamp);
        def.on = l.lampOn;
        if (d.lamp < 0) d.lamp = d.flux.addLamp(def); else d.flux.setLamp(d.lamp, def);
        std::memcpy(d.last.lampPos, l.lampPos, sizeof l.lampPos + sizeof l.lamp);
        d.last.lampOn = l.lampOn;
    }
    const DVec3 eye{double(l.eye[0]), double(l.eye[1]), double(l.eye[2])};
    if (d.first && settleCycles > 0) d.flux.settle(d.world, eye, settleCycles);
    else d.flux.update(d.world, eye);
    d.first = false;
}
Layout Bridge::layout() const {
    const FluxTextureInfo t = d_->flux.textureInfo();
    const DVec3 o = d_->flux.origin();
    Layout r{};
    r.cells = t.cells; r.levels = t.levels;
    for (int i = 0; i < t.levels; ++i) {
        r.level[i].corner[0] = float(o.x + double(t.level[i].corner[0]));
        r.level[i].corner[1] = float(o.y + double(t.level[i].corner[1]));
        r.level[i].corner[2] = float(o.z + double(t.level[i].corner[2]));
        r.level[i].cell = t.level[i].cell;
    }
    return r;
}
uint32_t Bridge::version(int level) const { return d_->flux.textureVersion(level); }
void Bridge::fill(int level, uint32_t* out) const {
    d_->flux.fillTexture(level, out);
    const auto& levels = d_->flux.data().levels;
    if (level < 0 || size_t(level) >= levels.size()) return;
    const flux::Field& f = levels[size_t(level)]->light.field;
    const FluxTextureInfo t = d_->flux.textureInfo();
    const int n = t.cells;
    const uint32_t exponent = 20u << 27;  // RGB9_E5: a step of the mantissa is 1/16
    const size_t W = size_t(t.width), H = size_t(t.height), N = size_t(n);
    uint32_t* block = out + size_t(level % 3 * n) + W * (size_t(level / 3 * n) + H * size_t(n * t.levels));
    // How far a surface is from the centre of cell c on the way to its neighbour o, in twentieths; side: 0 +x, 1 -x, 2 +y ..
    auto wall = [&](size_t c, size_t o, size_t lower, int side) -> uint32_t {
        if (f.open[lower] >> (side >> 1) & 1) return 21;
        const int32_t mine = f.probe[c], other = f.probe[o];
        if (mine >= 0 && f.cut[size_t(mine) * 6 + size_t(side)] < 255) return uint32_t(f.cut[size_t(mine) * 6 + size_t(side)] * 20 + 127) / 255;
        // Seen only from over there: this centre is inside of something.
        if (other >= 0 && f.cut[size_t(other) * 6 + size_t(side ^ 1)] < 255) return 20 - uint32_t(f.cut[size_t(other) * 6 + size_t(side ^ 1)] * 20 + 127) / 255;
        return 20;
    };
    const size_t step[3] = {1, N, N * N};
    for (int z = 0; z < n; ++z) for (int y = 0; y < n; ++y) {
        uint32_t* row = block + W * (size_t(y) + H * size_t(z));
        for (int x = 0; x < n; ++x) {
            const size_t c = size_t(f.cellOf(x, y, z));
            const int at[3] = {x, y, z};
            uint32_t v = exponent;
            for (int a = 0; a < 3; ++a) {
                const uint32_t plus = at[a] + 1 < n && f.valid ? wall(c, c + step[a], c, 2 * a) : 21;
                const uint32_t minus = at[a] > 0 && f.valid ? wall(c, c - step[a], c - step[a], 2 * a + 1) : 21;
                v |= (plus + 22 * minus) << (9 * a);
            }
            row[x] = v;
        }
    }
}
void Bridge::mean(const float p[3], float out[3]) const {
    static const Vec3 kSides[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    Radiant sum;
    for (const Vec3& n : kSides) sum = sum + d_->flux.indirect({double(p[0]), double(p[1]), double(p[2])}, n);
    out[0] = sum.r / 6; out[1] = sum.g / 6; out[2] = sum.b / 6;
}
size_t Bridge::bytes() const { return d_->flux.memoryBytes(); }

}  // namespace fluxbridge
