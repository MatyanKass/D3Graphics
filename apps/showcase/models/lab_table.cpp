// School / lab table: 1.20 x 0.60 x 0.75 m. White textured ("shagreen") paint on the
// top, worn and scratched by years of use; a separate grey PVC edge band pressed in
// around the perimeter (seam visible all the way round, butt joint at the back);
// powder-coated square steel tube frame with plastic feet.
#include <algorithm>

#include "model.h"

namespace {
using namespace showcase;

constexpr float TW = 1.20f, TD = 0.60f, TH = 0.75f, TT = 0.022f, CR = 0.030f;

struct Seg { float ax, ay, bx, by, w, depth; int kind; };  // kind 0 hairline, 1 gouge, 2 pen (blue), 3 pencil

// Scratches and marks, in metres on the top (x 0..TW, y 0..TD). Deterministic.
// (Textures are generated on several threads: build once, behind a thread-safe static.)
std::vector<Seg> makeMarks() {
    std::vector<Seg> s;
    d3::Rng r(4711);
    auto add = [&](float x, float y, float ang, float len, float w, float d, int kind, float curve) {
        // a curved stroke is a chain of short segments
        int n = std::max(1, int(len / 0.012f));
        float px = x, py = y;
        for (int i = 0; i < n; ++i) {
            float a = ang + curve * float(i) / float(n);
            float nx = px + std::cos(a) * len / float(n), ny = py + std::sin(a) * len / float(n);
            s.push_back({px, py, nx, ny, w, d, kind});
            px = nx; py = ny;
        }
    };
    // hairline scratches: most run roughly along the long side (things get dragged that way)
    for (int i = 0; i < 90; ++i) {
        float ang = r.uniform() < 0.65f ? r.range(-0.35f, 0.35f) : r.range(0.0f, 6.283f);
        add(r.range(0.02f, TW - 0.02f), r.range(0.02f, TD - 0.02f), ang, r.range(0.015f, 0.22f), r.range(0.00025f, 0.0006f),
            r.range(0.25f, 0.8f), 0, r.range(-0.5f, 0.5f));
    }
    // a dense patch of fine scratches where someone works (front middle)
    for (int i = 0; i < 70; ++i)
        add(r.range(0.35f, 0.85f), r.range(0.03f, 0.30f), r.range(0.0f, 6.283f), r.range(0.01f, 0.07f), r.range(0.0002f, 0.0004f),
            r.range(0.15f, 0.5f), 0, r.range(-0.8f, 0.8f));
    // gouges down to the board
    for (int i = 0; i < 9; ++i)
        add(r.range(0.05f, TW - 0.05f), r.range(0.04f, TD - 0.04f), r.range(0.0f, 6.283f), r.range(0.006f, 0.035f),
            r.range(0.0008f, 0.0018f), 1.0f, 1, r.range(-0.3f, 0.3f));
    // ballpoint doodles and pencil lines, half wiped off
    for (int i = 0; i < 7; ++i)
        add(r.range(0.1f, TW - 0.1f), r.range(0.05f, TD - 0.1f), r.range(0.0f, 6.283f), r.range(0.02f, 0.09f), 0.0005f, 0.0f, 2,
            r.range(-3.0f, 3.0f));
    for (int i = 0; i < 6; ++i)
        add(r.range(0.1f, TW - 0.1f), r.range(0.05f, TD - 0.1f), r.range(-0.2f, 0.2f), r.range(0.05f, 0.25f), 0.0007f, 0.0f, 3, 0.0f);
    return s;
}
const std::vector<Seg>& marks() {
    static const std::vector<Seg> s = makeMarks();
    return s;
}

// Coarse grid over the top so each texel only tests nearby marks.
constexpr int GX = 48, GY = 24;
std::vector<std::vector<int>> makeGrid() {
    std::vector<std::vector<int>> g;
    g.resize(size_t(GX) * GY);
    const auto& s = marks();
    for (int k = 0; k < int(s.size()); ++k) {
        const Seg& q = s[size_t(k)];
        float pad = q.w * 2 + 0.002f;
        int x0 = std::clamp(int((std::fmin(q.ax, q.bx) - pad) / TW * GX), 0, GX - 1), x1 = std::clamp(int((std::fmax(q.ax, q.bx) + pad) / TW * GX), 0, GX - 1);
        int y0 = std::clamp(int((std::fmin(q.ay, q.by) - pad) / TD * GY), 0, GY - 1), y1 = std::clamp(int((std::fmax(q.ay, q.by) + pad) / TD * GY), 0, GY - 1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) g[size_t(y) * GX + x].push_back(k);
    }
    return g;
}
const std::vector<std::vector<int>>& grid() {
    static const std::vector<std::vector<int>> g = makeGrid();
    return g;
}

struct Hit { float scratch = 0, gouge = 0, pen = 0, pencil = 0; };
Hit sample(float x, float y) {
    Hit h;
    const auto& s = marks();
    int gx = std::clamp(int(x / TW * GX), 0, GX - 1), gy = std::clamp(int(y / TD * GY), 0, GY - 1);
    for (int k : grid()[size_t(gy) * GX + gx]) {
        const Seg& q = s[size_t(k)];
        float vx = q.bx - q.ax, vy = q.by - q.ay, wx = x - q.ax, wy = y - q.ay;
        float t = clampf((wx * vx + wy * vy) / (vx * vx + vy * vy + 1e-12f), 0.0f, 1.0f);
        float dx = wx - vx * t, dy = wy - vy * t;
        float d = std::sqrt(dx * dx + dy * dy);
        // one texel is ~1 mm: widen thin lines to stay visible, lower their strength instead
        float wEff = std::fmax(q.w, 0.0007f);
        float k2 = clampf(1.0f - d / wEff, 0.0f, 1.0f) * clampf(q.w / 0.0007f, 0.35f, 1.0f);
        if (q.kind == 0) h.scratch = std::fmax(h.scratch, k2 * q.depth);
        else if (q.kind == 1) h.gouge = std::fmax(h.gouge, clampf(1.0f - d / q.w, 0.0f, 1.0f));
        else if (q.kind == 2) h.pen = std::fmax(h.pen, k2);
        else h.pencil = std::fmax(h.pencil, k2);
    }
    return h;
}

// u, v in 0..1 over the whole top.
vec4 topAlbedo(float u, float v) {
    float x = u * TW, y = v * TD;
    Hit h = sample(x, y);
    vec3 paint = srgb(233, 232, 226);
    // grime: hands rest along the front edge, a few larger dull patches, a faint cup ring
    float front = clampf(1.0f - y / 0.16f, 0.0f, 1.0f);
    float soil = fbm2(u * 9.0f, v * 4.5f, 301, 4);
    float patch = clampf((fbm2(u * 3.0f, v * 1.5f, 302, 3) - 0.55f) * 3.0f, 0.0f, 1.0f);
    float rd = std::fabs(std::sqrt((x - 0.93f) * (x - 0.93f) + (y - 0.41f) * (y - 0.41f)) - 0.036f);
    float ring = clampf(1.0f - rd / 0.0022f, 0.0f, 1.0f) * (0.35f + 0.65f * fbm2(u * 60.0f, v * 30.0f, 303, 2));
    vec3 c = paint * (1.0f - 0.05f * soil - 0.07f * front * (0.5f + soil) - 0.05f * patch);
    c = c * (1.0f - 0.10f * ring) + srgb(150, 120, 90) * (0.10f * ring);
    // worn rim: the paint thins towards the edge band
    float edge = std::fmin(std::fmin(x, TW - x), std::fmin(y, TD - y));
    float wear = clampf(1.0f - edge / 0.012f, 0.0f, 1.0f) * clampf(fbm2(u * 40.0f, v * 20.0f, 304, 3) * 1.8f - 0.5f, 0.0f, 1.0f);
    c = c * (1.0f - 0.25f * wear) + srgb(170, 160, 142) * (0.25f * wear);
    // marks
    c = c * (1.0f - 0.10f * h.scratch);                                   // dirt sits in scratches
    c = c * (1.0f - h.gouge) + srgb(150, 132, 108) * h.gouge;              // board under the paint
    c = c * (1.0f - 0.55f * h.pen) + srgb(40, 58, 140) * (0.55f * h.pen);
    c = c * (1.0f - 0.30f * h.pencil) + srgb(90, 90, 94) * (0.30f * h.pencil);
    // roughness: satin textured paint; polished smoother where hands and sleeves rub,
    // rougher in scratches and gouges
    float rough = 0.50f - 0.10f * front * soil - 0.06f * patch + 0.10f * h.scratch + 0.30f * h.gouge + 0.04f * (soil - 0.5f);
    return vec4(c.x, c.y, c.z, clampf(rough, 0.25f, 0.9f));
}
float topHeight(float u, float v) {
    Hit h = sample(u * TW, v * TD);
    return 1.0f - 0.35f * h.scratch - 1.0f * h.gouge;
}

// Rounded rectangle outline (counter-clockwise seen from above), inset from the top's edge.
std::vector<vec2> outline(float inset, int cornerSeg = 14) {
    std::vector<vec2> p;
    float r = std::fmax(CR - inset, 0.001f);
    const float cx[4] = {TW / 2 - CR, -TW / 2 + CR, -TW / 2 + CR, TW / 2 - CR};
    const float cz[4] = {TD / 2 - CR, TD / 2 - CR, -TD / 2 + CR, -TD / 2 + CR};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= cornerSeg; ++i) {
            float a = (float(c) + float(i) / float(cornerSeg)) * 1.5707963f;
            p.push_back({cx[c] + std::cos(a) * r, cz[c] + std::sin(a) * r});
        }
    return p;
}
// Strip between two outlines with the same point count: (a at ya) -> (b at yb).
void strip(MeshBuilder& b, const std::vector<vec2>& a, float ya, const std::vector<vec2>& c, float yc) {
    size_t n = a.size();
    for (size_t i = 0; i < n; ++i) {
        size_t j = (i + 1) % n;
        vec3 p0(a[i].x, ya, a[i].y), p1(a[j].x, ya, a[j].y), q0(c[i].x, yc, c[i].y);
        vec3 q1(c[j].x, yc, c[j].y);
        // two triangles with a shared flat-ish normal; winding chosen so the normal points up/out
        vec3 n0 = normalize(cross(q0 - p0, p1 - p0));
        uint32_t base = uint32_t(b.vertices.size());
        for (vec3 p : {p0, p1, q1, q0}) b.vertices.push_back({p.x, p.y, p.z, n0.x, n0.y, n0.z, 0, 0});
        for (uint32_t k : {0u, 3u, 2u, 0u, 2u, 1u}) b.indices.push_back(base + k);
    }
}
}  // namespace

D3_MODEL(lab_table, "School lab table: white textured paint, grey edge band, steel frame", TW, TH, TD) {
    using namespace showcase;
    // ---- materials ----
    Material top;
    top.name = "lab_table/top";
    top.albedo = vec3(1.0f);
    top.roughness = 0.5f;
    top.pattern = Pattern::Paint;   // micro texture of the paint ("shagreen"), procedural: sharp at any distance
    top.patternScale = 330.0f;      // bumps of roughly half a millimetre
    top.variation = 0.03f;
    top.seed = 3.0f;
    top.albedoTexture = m.texture("lab_table/top", topAlbedo, topHeight, 0.10f);
    top.normalTexture = top.albedoTexture;
    top.uvScaleU = 1.0f / TW;
    top.uvScaleV = 1.0f / TD;
    uint32_t topM = m.material(top);
    Material band;
    band.name = "lab_table/edge-band";
    band.albedo = srgb(168, 170, 168);
    band.roughness = 0.42f;
    band.pattern = Pattern::Paint;
    band.patternScale = 60.0f;
    band.variation = 0.06f;
    uint32_t bandM = m.material(band);
    Material seam;
    seam.name = "lab_table/seam";
    seam.albedo = srgb(70, 68, 64);
    seam.roughness = 0.9f;
    uint32_t seamM = m.material(seam);
    Material under;
    under.name = "lab_table/underside";
    under.albedo = srgb(196, 186, 168);
    under.roughness = 0.8f;
    uint32_t underM = m.material(under);
    Material steel;
    steel.name = "lab_table/frame";
    steel.albedo = srgb(96, 100, 106);
    steel.roughness = 0.48f;
    steel.pattern = Pattern::Paint;
    steel.patternScale = 220.0f;
    steel.variation = 0.04f;
    uint32_t steelM = m.material(steel);
    Material cap;
    cap.name = "lab_table/foot";
    cap.albedo = srgb(28, 28, 30);
    cap.roughness = 0.6f;
    uint32_t capM = m.material(cap);
    Material bolt;
    bolt.name = "lab_table/bolt";
    bolt.albedo = vec3(0.56f, 0.57f, 0.58f);
    bolt.roughness = 0.35f;
    bolt.metallic = 1.0f;
    uint32_t boltM = m.material(bolt);

    // ---- top ----
    const float y1 = TH, y0 = TH - TT;
    const float bandW = 0.0022f;  // visible width of the edge band on the top face
    auto oPaint = outline(bandW + 0.0005f), oGroove = outline(bandW + 0.00025f), oBandIn = outline(bandW);
    auto oBandTop = outline(0.0007f), oSide = outline(0.0f), oSideLow = outline(0.0f), oUnder = outline(0.0012f);
    {
        // painted face: fan around the centre, UV = position on the top in 0..1
        uint32_t base = uint32_t(m.b.vertices.size());
        auto put = [&](vec2 p) { m.b.vertices.push_back({p.x, y1, p.y, 0, 1, 0, (p.x + TW / 2) / TW * TW, (p.y + TD / 2) / TD * TD}); };
        put({0, 0});
        for (vec2 p : oPaint) put(p);
        uint32_t n = uint32_t(oPaint.size());
        for (uint32_t i = 0; i < n; ++i)
            for (uint32_t k : {0u, 1 + (i + 1) % n, 1 + i}) m.b.indices.push_back(base + k);
        m.emit(topM);
    }
    // seam between the paint and the band: a hairline groove
    strip(m.b, oPaint, y1, oGroove, y1 - 0.0004f);
    strip(m.b, oGroove, y1 - 0.0004f, oBandIn, y1 + 0.00015f);
    m.emit(seamM);
    // the band: slightly proud top, rounded shoulder, flat side, lower shoulder
    strip(m.b, oBandIn, y1 + 0.00015f, oBandTop, y1 + 0.00015f);
    strip(m.b, oBandTop, y1 + 0.00015f, oSide, y1 - 0.0009f);
    strip(m.b, oSide, y1 - 0.0009f, oSideLow, y0 + 0.0009f);
    strip(m.b, oSideLow, y0 + 0.0009f, oUnder, y0);
    m.emit(bandM);
    // butt joint of the band at the back: a thin dark line across it
    m.b.box({-0.00035f, y0 + 0.0006f, -TD / 2 - 0.00015f}, {0.00035f, y1 + 0.0002f, -TD / 2 + bandW});
    m.emit(seamM, false, false);
    {
        // underside
        uint32_t base = uint32_t(m.b.vertices.size());
        m.b.vertices.push_back({0, y0, 0, 0, -1, 0, 0, 0});
        for (vec2 p : oUnder) m.b.vertices.push_back({p.x, y0, p.y, 0, -1, 0, p.x, p.y});
        uint32_t n = uint32_t(oUnder.size());
        for (uint32_t i = 0; i < n; ++i)
            for (uint32_t k : {0u, 1 + i, 1 + (i + 1) % n}) m.b.indices.push_back(base + k);
        m.emit(underM);
    }

    (void)steelM; (void)capM; (void)boltM;  // the frame is not built: the top floats as a bare platform
}
