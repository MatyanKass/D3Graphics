// Single bed: solid light-oak frame (overall 2.09 x 0.97 m) with a slatted headboard
// 0.96 m high, a low end rail at the foot, square legs on felt glides, a sprung slatted
// base on screwed ledgers and a 90 x 200 x 20 cm mattress (quilted knit top panel,
// grey boxed border, piping on both edges, woven carry handles, air vents).
// Frame: length along X with the HEAD at +X, the room side facing +Z, origin = centre
// of the footprint on the floor. Mattress top at y = 0.50.
#include <algorithm>
#include <functional>
#include <vector>

#include "model.h"

namespace {
using namespace showcase;

float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float fractf(float x) { return x - std::floor(x); }

// ---------------------------------------------------------------------------------
// Textures
// Light oak, oiled: grain along U. One tile = 0.8 m along the grain x 0.2 m across, so
// isotropic noise in tile space is already stretched 4:1 along the fibres. Cathedral
// growth rings from domain-warped ring coordinates, open pores as short dark dashes in
// the earlywood, slow tone drift, slightly glossier latewood.
vec4 oakTex(float u, float v) {
    float w1 = fbm2(u * 4.0f, v * 4.0f, 811, 4, 4);
    float w2 = fbm2(u * 16.0f, v * 16.0f, 812, 3, 16);
    float w0 = fbm2(u * 2.0f, v * 2.0f, 815, 2, 2);
    float r = v * 30.0f + 8.0f * (w0 - 0.5f) + 2.6f * (w1 - 0.5f) + 0.45f * (w2 - 0.5f);
    float f = fractf(r);
    float late = sstep(0.50f, 0.72f, f) * (1.0f - sstep(0.86f, 0.99f, f));
    float ringTone = noise2(std::floor(r), 0.5f, 816, 0);  // each ring a bit different
    float pn = noise2(u * 128.0f, v * 256.0f, 813, 128);
    float pores = sstep(0.70f, 0.86f, pn) * (1.0f - 0.7f * late);
    float tone = fbm2(u * 2.0f, v * 2.0f, 814, 3, 2);
    float streak = fbm2(u * 1.0f, v * 8.0f, 817, 3, 1);  // long mineral streaks
    vec3 light = srgb(219, 184, 138), dark = srgb(184, 140, 92), pore = srgb(140, 100, 62);
    float k = clampf(0.55f * late * (0.6f + 0.8f * ringTone), 0.0f, 1.0f);
    vec3 c = light * (1.0f - k) + dark * k;
    c = c * (1.0f - 0.45f * pores) + pore * (0.45f * pores);
    c = c * (0.91f + 0.16f * tone) * (0.96f + 0.06f * streak);
    float rough = 0.46f - 0.06f * late + 0.14f * pores + 0.05f * (tone - 0.5f);
    return vec4(c.x, c.y, c.z, rough);
}
float oakHeight(float u, float v) {
    float pn = noise2(u * 128.0f, v * 256.0f, 813, 128);
    float w1 = fbm2(u * 4.0f, v * 4.0f, 811, 4, 4);
    float w2 = fbm2(u * 16.0f, v * 16.0f, 812, 3, 16);
    float w0 = fbm2(u * 2.0f, v * 2.0f, 815, 2, 2);
    float r = v * 30.0f + 8.0f * (w0 - 0.5f) + 2.6f * (w1 - 0.5f) + 0.45f * (w2 - 0.5f);
    float late = sstep(0.50f, 0.72f, fractf(r));
    return 0.6f + 0.15f * late - 0.45f * sstep(0.70f, 0.86f, pn);
}

// Mattress knit cover, tile 0.30 m: diamond quilting (lines every 7 cm) with sunk
// stitch lines and soft puffs between them, a fine knit relief and a faint jacquard.
float quiltDist(float u, float v) {
    // distance (metres) to the nearest quilting line
    float a = fractf((u + v) * 3.0f), b = fractf((u - v) * 3.0f);
    float da = std::fmin(a, 1.0f - a), db = std::fmin(b, 1.0f - b);
    return std::fmin(da, db) * 0.0707f;
}
float knit(float u, float v) { return fbm2(u * 256.0f, v * 160.0f, 921, 2, 32); }
vec4 mattressTex(float u, float v) {
    float d = quiltDist(u, v);
    float groove = 1.0f - sstep(0.0f, 0.007f, d);
    // stitches: short dashes along the line
    float stitch = (d < 0.0012f) ? sstep(0.3f, 0.5f, fractf((u * 0.30f) / 0.004f)) : 0.0f;
    float jac = fbm2(u * 12.0f, v * 12.0f, 922, 3, 12);
    float jac2 = sstep(0.52f, 0.60f, jac) * 0.5f;
    float k = knit(u, v);
    float c = 0.95f - 0.10f * groove - 0.05f * jac2 + 0.04f * (k - 0.5f) - 0.06f * stitch;
    float rough = 0.88f - 0.08f * stitch + 0.04f * (k - 0.5f);
    return vec4(c, c, c * 0.985f, rough);
}
float mattressHeight(float u, float v) {
    float d = quiltDist(u, v);
    float puff = sstep(0.0f, 0.03f, d);
    return 0.15f + 0.65f * std::sqrt(puff) + 0.05f * knit(u, v);
}

// ---------------------------------------------------------------------------------
// Geometry helpers
// Grid surface over flat (cloth) coordinates; UV = the flat coordinates in metres.
// Normal = cross(df/du, df/dv) (negated with flip), from central differences.
void grid(MeshBuilder& b, const std::vector<float>& us, const std::vector<float>& vs,
          const std::function<vec3(float, float)>& f, bool flip) {
    uint32_t base = uint32_t(b.vertices.size());
    const float e = 5e-4f;
    for (float v : vs)
        for (float u : us) {
            vec3 p = f(u, v);
            vec3 du = f(u + e, v) - f(u - e, v);
            vec3 dv = f(u, v + e) - f(u, v - e);
            vec3 n = normalize(cross(du, dv));
            if (flip) n = -n;
            b.vertices.push_back({p.x, p.y, p.z, n.x, n.y, n.z, u, v});
        }
    uint32_t nu = uint32_t(us.size());
    for (uint32_t j = 0; j + 1 < vs.size(); ++j)
        for (uint32_t i = 0; i + 1 < nu; ++i) {
            uint32_t a = base + j * nu + i, bb = a + 1, c = a + nu, d = c + 1;
            if (!flip) b.indices.insert(b.indices.end(), {a, bb, d, a, d, c});
            else b.indices.insert(b.indices.end(), {a, d, bb, a, c, d});
        }
}

std::vector<float> uniform(float a, float b, float step) {
    int n = std::max(1, int(std::ceil((b - a) / step)));
    std::vector<float> r;
    for (int i = 0; i <= n; ++i) r.push_back(a + (b - a) * float(i) / float(n));
    return r;
}

// Rounded slab (mattress): plan = rectangle hx x hz with corner radius rp, top edge
// rolled with radius re, bottom edge rb, side border bulging by `bulge`.
// d = distance (along the surface profile) from the inner rectangle R0.
struct Slab {
    float hx, hz, rp, re, rb, yTop, yBot, bulge;
    float L1() const { return rp - re; }
    float L2() const { return re * kPi * 0.5f; }
    float L3() const { return (yTop - yBot) - re - rb; }
    float L4() const { return rb * kPi * 0.5f; }
    // (plan distance from R0, y)
    vec2 profile(float d) const {
        if (d <= L1()) return {d, yTop};
        d -= L1();
        if (d <= L2()) {
            float th = d / re;
            return {L1() + re * std::sin(th), yTop - re + re * std::cos(th)};
        }
        d -= L2();
        if (d <= L3()) {
            float s = d / L3();
            return {rp + bulge * std::sin(kPi * s), yTop - re - d};
        }
        d -= L3();
        float th = std::fmin(d / rb, kPi * 0.5f);
        return {rp - rb + rb * std::cos(th), yBot + rb - rb * std::sin(th)};
    }
    // cap mapping: flat (X, Z) -> surface, Chebyshev distance outside R0
    vec3 cap(float X, float Z) const {
        float ix = hx - rp, iz = hz - rp;
        float cx = clampf(X, -ix, ix), cz = clampf(Z, -iz, iz);
        float dx = X - cx, dz = Z - cz;
        float d = std::fmax(std::fabs(dx), std::fabs(dz));
        if (d < 1e-6f) return {X, yTop, Z};
        float l = std::sqrt(dx * dx + dz * dz);
        vec2 pr = profile(d);
        return {cx + dx / l * pr.x, pr.y, cz + dz / l * pr.x};
    }
    // perimeter: p in [0, perimLen) -> corner/edge point c and outward direction
    float cornerRef() const { return rp; }
    float perimLen() const { return 4.0f * (hx - rp) + 4.0f * (hz - rp) + 2.0f * kPi * cornerRef(); }
    void perim(float p, vec3& c, vec3& dir) const {
        float ix = hx - rp, iz = hz - rp, q = kPi * 0.5f * cornerRef();
        p = fractf(p / perimLen()) * perimLen();
        // start at (+ix, -iz) going along +X side? walk: +X edge (x = ix, z from -iz to iz)
        const float segs[8] = {2 * iz, q, 2 * ix, q, 2 * iz, q, 2 * ix, q};
        int k = 0;
        while (k < 7 && p > segs[k]) { p -= segs[k]; ++k; }
        float t = p;
        switch (k) {
            case 0: c = {ix, 0, -iz + t}; dir = {1, 0, 0}; break;
            case 1: { float a = t / cornerRef(); c = {ix, 0, iz}; dir = {std::cos(a), 0, std::sin(a)}; break; }
            case 2: c = {ix - t, 0, iz}; dir = {0, 0, 1}; break;
            case 3: { float a = kPi * 0.5f + t / cornerRef(); c = {-ix, 0, iz}; dir = {std::cos(a), 0, std::sin(a)}; break; }
            case 4: c = {-ix, 0, iz - t}; dir = {-1, 0, 0}; break;
            case 5: { float a = kPi + t / cornerRef(); c = {-ix, 0, -iz}; dir = {std::cos(a), 0, std::sin(a)}; break; }
            case 6: c = {-ix + t, 0, -iz}; dir = {0, 0, -1}; break;
            default: { float a = kPi * 1.5f + t / cornerRef(); c = {ix, 0, -iz}; dir = {std::cos(a), 0, std::sin(a)}; break; }
        }
    }
    std::vector<float> perimSamples(float step, int cornerSegs) const {
        float ix = hx - rp, iz = hz - rp, q = kPi * 0.5f * cornerRef();
        const float segs[8] = {2 * iz, q, 2 * ix, q, 2 * iz, q, 2 * ix, q};
        std::vector<float> r;
        float acc = 0;
        for (int k = 0; k < 8; ++k) {
            int n = (k & 1) ? cornerSegs : std::max(1, int(std::ceil(segs[k] / step)));
            for (int i = 0; i < n; ++i) r.push_back(acc + segs[k] * float(i) / float(n));
            acc += segs[k];
        }
        r.push_back(acc);
        return r;
    }
    vec3 band(float p, float d) const {
        vec3 c, dir;
        perim(p, c, dir);
        vec2 pr = profile(d);
        return {c.x + dir.x * pr.x, pr.y, c.z + dir.z * pr.x};
    }
};

// Wood part: rounded box whose UVs follow the grain (axis g), offset per part so no two
// boards show the same figure.
void woodBox(MeshBuilder& out, vec3 mn, vec3 mx, float r, int g, vec2 off, int seg = 3) {
    MeshBuilder t;
    t.roundedBox(mn, mx, r, seg);
    int a1 = (g + 1) % 3, a2 = (g + 2) % 3;
    for (auto& v : t.vertices) {
        vec3 p(v.px, v.py, v.pz), n(v.nx, v.ny, v.nz);
        float along = p[g], across;
        if (std::fabs(n[g]) > 0.7f) { along = p[a1] * 0.3f; across = p[a2]; }  // end grain
        else across = std::fabs(n[a1]) > std::fabs(n[a2]) ? p[a2] : p[a1];
        v.u = along + off.x;
        v.v = across + off.y;
    }
    out.append(t);
}

// Domed bolt cover cap pointing along `axis` (unit), base on a face at `at`.
void boltCap(MeshBuilder& out, vec3 at, vec3 axis) {
    MeshBuilder t;
    t.lathe({0, 0, 0}, {{0.0085f, 0.0f}, {0.0085f, 0.0006f}, {0.0078f, 0.0016f}, {0.0058f, 0.0026f}, {0.003f, 0.0031f}, {0.0f, 0.0032f}}, 12, false, true);
    mat4 rot = mat4::identity();
    if (axis.x > 0.5f) rot = rotZ(-90.0f);
    else if (axis.x < -0.5f) rot = rotZ(90.0f);
    else if (axis.z > 0.5f) rot = rotX(90.0f);
    else if (axis.z < -0.5f) rot = rotX(-90.0f);
    t.transform(translate(at) * rot);
    out.append(t);
}

}  // namespace

D3_MODEL(bed_frame, "Single bed: light oak frame, slatted headboard, 90 x 200 mattress", 2.09f, 0.965f, 0.971f) {
    using namespace showcase;
    // ---- materials -------------------------------------------------------------
    int oakT = m.texture("bed_frame/oak", oakTex, oakHeight, 0.12f);
    auto oakMat = [&](const char* name, vec3 tint) {
        Material o;
        o.name = name;
        o.albedo = tint;
        o.albedoTexture = oakT;
        o.normalTexture = oakT;
        o.uvScaleU = 1.0f / 0.8f;
        o.uvScaleV = 1.0f / 0.2f;
        return m.material(o);
    };
    uint32_t oakA = oakMat("bed_frame/oak_a", vec3(1.0f, 1.0f, 1.0f));
    uint32_t oakB = oakMat("bed_frame/oak_b", vec3(0.95f, 0.93f, 0.90f));       // a slightly darker board
    uint32_t birch = oakMat("bed_frame/slat_birch", vec3(1.04f, 1.02f, 0.97f));  // pale laminated slats

    int matT = m.texture("bed_frame/knit", mattressTex, mattressHeight, 0.42f);
    Material top;
    top.name = "bed_frame/mattress_top";
    top.albedo = srgb(230, 227, 219);
    top.albedoTexture = matT;
    top.normalTexture = matT;
    top.uvScaleU = top.uvScaleV = 1.0f / 0.30f;
    uint32_t topM = m.material(top);
    Material border = top;
    border.name = "bed_frame/mattress_border";
    border.albedo = srgb(186, 183, 176);
    border.uvScaleU = border.uvScaleV = 1.0f / 0.42f;
    uint32_t borderM = m.material(border);
    Material piping;
    piping.name = "bed_frame/piping";
    piping.albedo = srgb(132, 129, 124);
    piping.roughness = 0.75f;
    uint32_t pipingM = m.material(piping);
    Material web;
    web.name = "bed_frame/webbing";
    web.albedo = srgb(168, 162, 150);
    web.roughness = 0.7f;
    web.albedoTexture = matT;  // fine knit relief reads as a woven strap at this scale
    web.normalTexture = matT;
    web.uvScaleU = web.uvScaleV = 1.0f / 0.05f;
    uint32_t webM = m.material(web);
    Material felt;
    felt.name = "bed_frame/felt";
    felt.albedo = srgb(70, 68, 64);
    felt.roughness = 1.0f;
    uint32_t feltM = m.material(felt);
    Material brass;
    brass.name = "bed_frame/brass";
    brass.albedo = vec3(0.72f, 0.58f, 0.34f);
    brass.metallic = 1.0f;
    brass.roughness = 0.38f;
    uint32_t brassM = m.material(brass);
    Material vent;
    vent.name = "bed_frame/vent_mesh";
    vent.albedo = srgb(40, 40, 40);
    vent.roughness = 0.6f;
    uint32_t ventM = m.material(vent);

    auto off = [&]() { return vec2(m.rng.range(0.0f, 8.0f), m.rng.range(0.0f, 2.0f)); };

    // ---- frame dimensions ------------------------------------------------------
    const float ix = 1.005f, iz = 0.4575f;       // inner span (mattress + 5-7 mm play)
    const float railT = 0.028f, railY0 = 0.20f, railY1 = 0.36f;
    const float postX = 0.040f, postZ = 0.050f;
    const float oz = iz + railT;                  // outer face of the side rails
    const float glide = 0.004f;
    MeshBuilder wa, wb, ws;                        // oak A, oak B, slats

    // legs / posts (foot 0.42 m, head 0.965 m)
    for (int s = -1; s <= 1; s += 2) {
        float z0 = s > 0 ? oz - postZ : -oz, z1 = s > 0 ? oz : -oz + postZ;
        woodBox(wa, {-ix - postX, glide, z0}, {-ix, 0.42f, z1}, 0.005f, 1, off());
        woodBox(wb, {ix, glide, z0}, {ix + postX, 0.965f, z1}, 0.005f, 1, off());
    }
    // side rails, 1 mm short of the posts (dark reveal)
    for (int s = -1; s <= 1; s += 2) {
        float z0 = s > 0 ? iz : -oz, z1 = s > 0 ? oz : -iz;
        woodBox(s > 0 ? wa : wb, {-ix + 0.001f, railY0, z0}, {ix - 0.001f, railY1, z1}, 0.004f, 0, off());
        // ledger strip screwed to the inside of the rail, carrying the slats
        float l0 = s > 0 ? iz - 0.020f : -iz, l1 = s > 0 ? iz : -iz + 0.020f;
        woodBox(ws, {-ix + 0.015f, 0.262f, l0}, {ix - 0.015f, 0.288f, l1}, 0.002f, 0, off(), 2);
    }
    const float pz = oz - postZ + 0.001f;  // between the posts
    // foot end rail
    woodBox(wa, {-ix - 0.032f, railY0, -pz}, {-ix - 0.008f, railY1, pz}, 0.004f, 2, off());
    // head: end rail, headboard lower rail, slats, top rail
    woodBox(wb, {ix + 0.008f, railY0, -pz}, {ix + 0.032f, railY1, pz}, 0.004f, 2, off());
    woodBox(wb, {ix + 0.006f, 0.42f, -pz}, {ix + 0.034f, 0.495f, pz}, 0.005f, 2, off());
    woodBox(wa, {ix + 0.004f, 0.882f, -pz}, {ix + 0.036f, 0.950f, pz}, 0.009f, 2, off(), 4);
    {
        const int n = 11;
        const float sw = 0.055f, span = 2 * pz;
        float gap = (span - n * sw) / float(n + 1);
        for (int i = 0; i < n; ++i) {
            float z0 = -pz + gap + float(i) * (sw + gap);
            woodBox((i % 3 == 1) ? wb : wa, {ix + 0.012f, 0.493f, z0}, {ix + 0.028f, 0.884f, z0 + sw}, 0.004f, 1, off(), 2);
        }
    }
    // centre beam and its leg
    woodBox(wb, {-ix + 0.002f, 0.236f, -0.022f}, {ix - 0.002f, 0.288f, 0.022f}, 0.003f, 0, off());
    woodBox(wb, {-0.022f, glide, -0.022f}, {0.022f, 0.236f, 0.022f}, 0.004f, 1, off());
    // sprung slats (birch laminate), slightly arched
    {
        const int n = 15;
        const float w = 0.068f;
        for (int i = 0; i < n; ++i) {
            float x0 = -0.985f + float(i) * (1.97f - w) / float(n - 1);
            MeshBuilder t;
            woodBox(t, {x0, 0.288f, -iz + 0.003f}, {x0 + w, 0.300f, iz - 0.003f}, 0.003f, 2, off(), 2);
            for (auto& v : t.vertices) v.py += 0.004f * (1.0f - (v.pz / iz) * (v.pz / iz));
            ws.append(t);
        }
    }
    m.b = wa; m.emit(oakA);
    m.b = wb; m.emit(oakB);
    m.b = ws; m.emit(birch);

    // felt glides under every leg
    {
        float lx[3] = {-ix - postX * 0.5f, ix + postX * 0.5f, 0.0f};
        for (int k = 0; k < 3; ++k)
            for (int s = -1; s <= 1; s += 2) {
                if (k == 2 && s > 0) continue;
                float zc = k == 2 ? 0.0f : s * (oz - postZ * 0.5f);
                m.b.lathe({lx[k], 0, zc}, {{0.0f, 0.0f}, {0.015f, 0.0f}, {0.0165f, 0.0015f}, {0.016f, glide}, {0.0f, glide}}, 16, false, false);
            }
        m.emit(feltM);
    }
    // bolt cover caps where the rails are bolted into the posts
    {
        for (int s = -1; s <= 1; s += 2) {
            float zr = s * (oz - railT * 0.5f);
            for (float y : {0.245f, 0.315f}) {
                boltCap(m.b, {-ix - postX, y, zr}, {-1, 0, 0});          // side rail -> foot post
                boltCap(m.b, {ix + postX, y, zr}, {1, 0, 0});            // side rail -> head post
                boltCap(m.b, {-ix - postX * 0.5f, y + 0.0f, s * oz}, {0, 0, float(s)});  // end rails
                boltCap(m.b, {ix + postX * 0.5f, y, s * oz}, {0, 0, float(s)});
            }
            boltCap(m.b, {ix + postX * 0.5f, 0.457f, s * oz}, {0, 0, float(s)});  // headboard rail
            boltCap(m.b, {ix + postX * 0.5f, 0.916f, s * oz}, {0, 0, float(s)});
        }
        m.emit(brassM);
    }

    // ---- mattress ------------------------------------------------------------
    Slab mt{1.0f, 0.45f, 0.035f, 0.013f, 0.012f, 0.50f, 0.30f, 0.006f};
    const float dPipe = mt.L1() + mt.L2() * 0.5f;
    const float dBot = mt.L1() + mt.L2() + mt.L3() + mt.L4() * 0.5f;
    // top panel (with a 3 mm crown towards the middle)
    {
        auto axis = [&](float half) {
            std::vector<float> r;
            std::vector<float> ds = {dPipe, mt.L1() + mt.L2() * 0.25f, mt.L1(), mt.L1() * 0.5f};
            for (float d : ds) r.push_back(-half - d);
            std::vector<float> in = uniform(-half, half, 0.05f);
            r.insert(r.end(), in.begin(), in.end());
            for (int i = int(ds.size()) - 1; i >= 0; --i) r.push_back(half + ds[size_t(i)]);
            return r;
        };
        std::vector<float> xs = axis(mt.hx - mt.rp), zs = axis(mt.hz - mt.rp);
        grid(m.b, zs, xs, [&](float Z, float X) {
            vec3 p = mt.cap(X, Z);
            float cx = 1.0f - (X / mt.hx) * (X / mt.hx), cz = 1.0f - (Z / mt.hz) * (Z / mt.hz);
            p.y += 0.003f * clampf(cx, 0, 1) * clampf(cz, 0, 1);
            return p;
        }, false);
        m.emit(topM);
    }
    // border (boxed side panel), from the top piping round the bottom edge
    {
        std::vector<float> ps = mt.perimSamples(0.03f, 8);
        std::vector<float> ds;
        for (float d : uniform(dPipe, mt.L1() + mt.L2(), 0.006f)) ds.push_back(d);
        for (float d : uniform(mt.L1() + mt.L2() + 0.01f, mt.L1() + mt.L2() + mt.L3() - 0.01f, 0.03f)) ds.push_back(d);
        for (float d : uniform(mt.L1() + mt.L2() + mt.L3(), dBot + 0.01f, 0.005f)) ds.push_back(d);
        grid(m.b, ds, ps, [&](float d, float p) { return mt.band(p, d); }, true);
        // underside
        m.b.roundedBox({-mt.hx + 0.012f, mt.yBot, -mt.hz + 0.012f}, {mt.hx - 0.012f, mt.yBot + 0.01f, mt.hz - 0.012f}, 0.004f, 1);
        m.emit(borderM);
    }
    // piping along the top and bottom seams
    {
        std::vector<float> ps = mt.perimSamples(0.05f, 6);
        for (float d : {dPipe, dBot}) {
            std::vector<vec3> path;
            for (float p : ps) {
                vec3 c, dir;
                mt.perim(p, c, dir);
                vec2 pr = mt.profile(d);
                path.push_back({c.x + dir.x * (pr.x + 0.0015f), pr.y, c.z + dir.z * (pr.x + 0.0015f)});
            }
            m.b.tube(path, 0.0034f, 6, false);
        }
        m.emit(pipingM);
    }
    // woven carry handles (two per long side) and air vents
    {
        const float oz2 = mt.hz + mt.bulge;
        for (int s = -1; s <= 1; s += 2)
            for (float xc : {-0.42f, 0.42f}) {
                MeshBuilder t;
                t.roundedBox({-0.065f, -0.014f, 0.0f}, {0.065f, 0.014f, 0.0032f}, 0.0012f, 2);
                for (auto& v : t.vertices) {
                    float k = v.px / 0.065f;
                    v.pz += 0.0025f * clampf(1.0f - k * k, 0.0f, 1.0f);
                }
                // stitched end tabs
                t.roundedBox({-0.075f, -0.016f, -0.0005f}, {-0.052f, 0.016f, 0.0025f}, 0.0012f, 1);
                t.roundedBox({0.052f, -0.016f, -0.0005f}, {0.075f, 0.016f, 0.0025f}, 0.0012f, 1);
                t.transform(translate({xc, 0.40f, s * oz2}) * rotateY(s > 0 ? 0.0f : kPi));
                m.b.append(t);
            }
        m.emit(webM);
        for (int s = -1; s <= 1; s += 2)
            for (float xc : {0.78f, -0.78f}) {
                MeshBuilder t;
                t.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0105f, 0.0f}, {0.0115f, 0.0012f}, {0.0135f, 0.0018f}, {0.0145f, 0.0f}}, 20, false, false);
                t.transform(translate({xc, 0.40f, s * (mt.hz + mt.bulge - 0.0004f)}) * rotX(s > 0 ? 90.0f : -90.0f));
                m.b.append(t);
            }
        m.emit(ventM);
    }
}
