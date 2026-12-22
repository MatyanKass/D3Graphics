// Scene -> what Flux needs: every opaque draw as a mesh in world space, every material as one flat reflectance.
#include "flux_volume.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "flux_bridge.h"

namespace d3::gfx {
namespace {

constexpr float kLm = 683.0f;  // 1 W/m^2 in each colour channel is 683 lx
double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void put(float* o, vec3 v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }

// Mean of an 8-bit texture; colour channels from sRGB to linear.
struct Mean { vec3 albedo{1, 1, 1}; float opacity = 1; };
Mean meanOf(const Texture& t) {
    float lin[256];
    for (int i = 0; i < 256; ++i) { const float c = float(i) / 255; lin[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
    Mean m;
    double s[4] = {};
    size_t n = 0;
    for (size_t i = 0; i < t.albedoRough.size(); i += 61, ++n) { const uint32_t c = t.albedoRough[i]; for (int k = 0; k < 3; ++k) s[k] += lin[c >> (8 * k) & 255]; }
    if (n) m.albedo = vec3(float(s[0] / double(n)), float(s[1] / double(n)), float(s[2] / double(n)));
    n = 0;
    for (size_t i = 0; i < t.normal.size(); i += 61, ++n) s[3] += double(t.normal[i] >> 16 & 255) / 255;
    if (n) m.opacity = float(s[3] / double(n));
    return m;
}

class Volume final : public FluxVolume {
public:
    Volume(const Scene& s, const FluxOptions& o) : scene_(s), opt_(o), bridge_(o.cells, o.cellSize, o.levels, o.budget, o.threads) { materials(); }

    void update(const IndirectLights& l) override {
        sync();
        fluxbridge::Lights b{};
        put(b.eye, l.camera);
        put(b.sunDir, l.toSun * -1.0f);
        put(b.sun, l.sunLux * (1 / kLm));
        put(b.zenith, l.skyZenith * (1 / kLm));
        put(b.horizon, l.skyHorizon * (1 / kLm));
        put(b.ground, l.skyGround * (1 / kLm));
        b.lampOn = l.lampOn; b.lampDown = l.lampDisk;
        put(b.lampPos, l.lampPos);
        put(b.lamp, l.lampCandela * (1 / kLm));
        const double t0 = now();
        bridge_.update(b, first_ ? opt_.settleCycles : 0);
        (first_ ? stats_.settleMs : stats_.updateMs) = float(now() - t0);
        first_ = false;
    }
    Info info() const override {
        const fluxbridge::Layout l = bridge_.layout();
        Info i;
        i.cells = l.cells; i.levels = l.levels; i.luxPerUnit = kLm;
        for (int k = 0; k < l.levels; ++k) i.level[k] = {vec3(l.level[k].corner[0], l.level[k].corner[1], l.level[k].corner[2]), l.level[k].cell};
        return i;
    }
    uint32_t version(int level) const override { return bridge_.version(level); }
    void fill(int level, uint32_t* out) const override { bridge_.fill(level, out); }
    vec3 meanAt(vec3 p) const override {
        float o[3];
        const float q[3] = {p.x, p.y, p.z};
        bridge_.mean(q, o);
        return vec3(o[0], o[1], o[2]) * kLm;
    }
    FluxVolumeStats stats() const override { FluxVolumeStats s = stats_; s.bytes = bridge_.bytes(); return s; }

private:
    struct Entry { DrawItem of; int mesh = -1; };
    const Scene& scene_;
    FluxOptions opt_;
    fluxbridge::Bridge bridge_;
    std::vector<int> row_;        // scene material -> Flux surface
    std::vector<fluxbridge::Surface> rows_;  // what Flux was told
    std::vector<Entry> entries_;  // per draw
    static bool same(const fluxbridge::Surface& a, const fluxbridge::Surface& b) {
        return std::memcmp(a.albedo, b.albedo, sizeof a.albedo) == 0 && std::memcmp(a.exitance, b.exitance, sizeof a.exitance) == 0 && a.through == b.through && a.solid == b.solid;
    }
    bool first_ = true, pane_ = false;
    FluxVolumeStats stats_;

    void materials() {
        row_.clear();
        std::vector<Mean> tex;
        for (const Texture& t : scene_.textures) tex.push_back(meanOf(t));
        std::vector<fluxbridge::Surface> rows(2);  // 0: Flux's default, 1: the window opening
        const uint32_t lamp = scene_.room.lampMaterial;
        for (size_t i = 0; i < scene_.materials.size(); ++i) {
            const Material& m = scene_.materials[i];
            fluxbridge::Surface s{};
            vec3 a = m.albedo;
            // Patterns that mix two colours: about half way. The facade is a quarter dark glazing.
            if (m.pattern == Pattern::Planks || m.pattern == Pattern::Ground) a = (a + m.tint) * 0.5f;
            if (m.pattern == Pattern::WoodGrain || m.pattern == Pattern::Fabric) a = a + (m.tint - a) * (0.5f * m.variation);
            if (m.pattern == Pattern::Facade) a = a * 0.8f;
            float opacity = 1;
            if (m.albedoTexture >= 0 && size_t(m.albedoTexture) < tex.size()) { const vec3 k = tex[size_t(m.albedoTexture)].albedo; a = vec3(a.x * k.x, a.y * k.y, a.z * k.z); }
            if (m.alphaMask && m.normalTexture >= 0 && size_t(m.normalTexture) < tex.size()) opacity = tex[size_t(m.normalTexture)].opacity;
            put(s.albedo, vec3(clampf(a.x, 0, 0.95f), clampf(a.y, 0, 0.95f), clampf(a.z, 0, 0.95f)));
            if (i != lamp) put(s.exitance, m.emission * (kPi / kLm));  // the lamp itself comes as a lamp
            if (opacity < 0.95f || m.transmission > 0) s.through = clampf(1 - opacity + opacity * m.transmission * luminance(a), 0.02f, 0.98f);
            // Flux has 255 rows: beyond that the nearest one serves.
            if (rows.size() < 256) { row_.push_back(int(rows.size())); rows.push_back(s); continue; }
            float best = 1e30f;
            int at = 2;
            for (size_t r = 2; r < rows.size(); ++r) {
                float e = 4 * std::fabs(rows[r].through - s.through);
                for (int k = 0; k < 3; ++k) e += std::fabs(rows[r].albedo[k] - s.albedo[k]) + std::fabs(rows[r].exitance[k] - s.exitance[k]);
                if (e < best) { best = e; at = int(r); }
            }
            row_.push_back(at);
        }
        rows[1] = {};
        rows[1].solid = true;
        rows[1].through = 0.80f;  // Renderer: diffuse transmittance of the window
        // Only what differs: a material that is told again, even the same, makes Flux start its averages anew.
        for (size_t r = 1; r < rows.size(); ++r)
            if (r >= rows_.size() || !same(rows[r], rows_[r])) bridge_.setSurface(int(r), rows[r]);
        rows_ = rows;
        stats_.materials = int(rows.size()) - 1;
    }
    void sync() {
        if (row_.size() != scene_.materials.size()) materials();
        if (!pane_) {  // the renderer takes the opening as glazed, whatever stands in it
            pane_ = true;
            const vec3 a = scene_.room.windowMin, b = scene_.room.windowMax;
            const float c[3] = {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, a.z + 0.05f}, half[3] = {(b.x - a.x) * 0.5f, (b.y - a.y) * 0.5f, 0.0025f};
            if (half[0] > 0 && half[1] > 0) bridge_.addPane(c, half, 1);
        }
        for (size_t i = scene_.draws.size(); i < entries_.size(); ++i) if (entries_[i].mesh >= 0) bridge_.removeMesh(entries_[i].mesh);
        const size_t old = std::min(entries_.size(), scene_.draws.size());
        entries_.resize(scene_.draws.size());
        for (size_t i = 0; i < scene_.draws.size(); ++i) {
            const DrawItem& d = scene_.draws[i];
            Entry& e = entries_[i];
            if (i < old && std::memcmp(&e.of.model, &d.model, sizeof(mat4)) == 0 && e.of.firstIndex == d.firstIndex && e.of.indexCount == d.indexCount &&
                e.of.vertexOffset == d.vertexOffset && e.of.material == d.material && e.of.kind == d.kind) continue;
            if (e.mesh >= 0) bridge_.removeMesh(e.mesh);
            e.mesh = -1;
            e.of = d;
            // Glass and water are left out: they are clear and small. So is what is far smaller than a cell.
            if (d.kind != DrawKind::Opaque || d.indexCount < 3 || d.material >= row_.size() || size_t(d.firstIndex) + d.indexCount > scene_.indices.size()) continue;
            if (d.material == scene_.room.lampMaterial) continue;  // would stand in its own light
            uint32_t lo = UINT32_MAX, hi = 0;
            for (uint32_t k = 0; k < d.indexCount; ++k) { const uint32_t v = scene_.indices[d.firstIndex + k]; lo = std::min(lo, v); hi = std::max(hi, v); }
            std::vector<float> xyz;
            xyz.reserve(size_t(hi - lo + 1) * 3);
            vec3 mn(1e30f), mx(-1e30f);
            for (uint32_t v = lo; v <= hi; ++v) {
                const Vertex& p = scene_.vertices[size_t(int64_t(v) + d.vertexOffset)];
                const vec3 w = transformPoint(d.model, vec3(p.px, p.py, p.pz));
                for (int k = 0; k < 3; ++k) { xyz.push_back(w[k]); mn[k] = std::fmin(mn[k], w[k]); mx[k] = std::fmax(mx[k], w[k]); }
            }
            if (length(mx - mn) < 0.5f * opt_.cellSize) { ++stats_.skipped; continue; }
            std::vector<uint32_t> idx(scene_.indices.begin() + d.firstIndex, scene_.indices.begin() + d.firstIndex + d.indexCount);
            for (uint32_t& v : idx) v -= lo;
            e.mesh = bridge_.addMesh(xyz.data(), int(hi - lo + 1), idx.data(), int(d.indexCount / 3), row_[d.material]);
            if (e.mesh >= 0) { ++stats_.meshes; stats_.triangles += int(d.indexCount / 3); }
        }
    }
};

}  // namespace

std::unique_ptr<FluxVolume> makeFluxVolume(const Scene& scene, const FluxOptions& options) { return std::make_unique<Volume>(scene, options); }

}  // namespace d3::gfx
