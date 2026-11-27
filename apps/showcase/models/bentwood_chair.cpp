// School chair (owner's room, photo 02): black square-tube steel frame and a moulded
// beech-veneer plywood seat and backrest, both curved ("waterfall" seat front, backrest
// curling back at the top), plywood laminations visible on the rounded edges, screws
// through the shell into the frame. Seat height 0.46 m, overall 0.44 x 0.80 x 0.50 m.
#include "model.h"

#include <algorithm>
#include <functional>

namespace {
using namespace showcase;

// ---- procedural textures ----------------------------------------------------------------
uint32_t hash2(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float h01(int x, int y, uint32_t s) { return float(hash2(x, y, s) & 0xFFFFFFu) / 16777216.0f; }
float tn(float u, float v, int px, int py, uint32_t s) {
    float x = u * px, y = v * py;
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    auto at = [&](int i, int j) { return h01(((i % px) + px) % px, ((j % py) + py) % py, s); };
    float a = at(xi, yi), b = at(xi + 1, yi), c = at(xi, yi + 1), d = at(xi + 1, yi + 1);
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}

// Beech face veneer, aged amber lacquer. u along the grain, v across. Tile = 0.5 m.
// Flat-sawn "cathedral" figure: growth rings arch around a few centres, soft contrast.
struct Ven { vec3 c; float rough; float h; };
Ven veneer(float u, float v) {
    float lowWarp = (tn(u, v, 2, 3, 41) - 0.5f) * 2.4f + (tn(u, v, 4, 6, 42) - 0.5f) * 0.9f;
    float arch = 1.6f * std::exp(-std::pow((u - 0.35f) / 0.22f, 2.0f)) - 1.1f * std::exp(-std::pow((u - 0.82f) / 0.16f, 2.0f));
    float w = (v - 0.5f) * 8.0f + lowWarp + arch + 0.25f * (tn(u, v, 8, 40, 49) - 0.5f);
    float ring = 0.5f + 0.5f * std::sin(w * 6.2832f);
    ring = ring * ring;
    ring *= 0.45f + 0.7f * tn(u, v, 3, 4, 43);   // calm and busy areas
    float streak = tn(u, v, 4, 180, 43);
    float fine = tn(u, v, 12, 420, 44);
    float pore = tn(u, v, 100, 520, 45);
    pore = pore > 0.76f ? (pore - 0.76f) / 0.24f : 0.0f;
    float ray = tn(u, v, 64, 120, 46) > 0.82f ? 1.0f : 0.0f;
    float blotch = tn(u, v, 4, 4, 47);
    float wear = tn(u, v, 7, 7, 48) * 0.65f + tn(u, v, 20, 20, 40) * 0.35f;

    vec3 light = srgb(228, 144, 58), dark = srgb(180, 98, 36);
    float k = clampf(0.10f + 0.32f * ring + 0.24f * (streak - 0.5f) + 0.14f * (fine - 0.5f), 0.0f, 1.0f);
    vec3 c = light * (1 - k) + dark * k;
    c = c * (0.90f + 0.16f * blotch);
    c = c * (1.0f - 0.16f * pore) * (1.0f + 0.06f * ray);
    // hand-polished: paler, rougher where hands and clothes wear the lacquer; a few dark grime marks
    float scuff = clampf((wear - 0.52f) * 3.0f, 0.0f, 1.0f);
    c = c * (1.0f - 0.09f * scuff) + vec3(0.028f, 0.020f, 0.010f) * scuff;
    float dirt = clampf((tn(u, v, 10, 10, 39) - 0.68f) * 4.0f, 0.0f, 1.0f);
    c = c * (1.0f - 0.16f * dirt);
    float rough = 0.30f + 0.10f * pore + 0.20f * scuff + 0.08f * dirt + 0.05f * (fine - 0.5f);
    float h = 0.5f + 0.12f * (ring - 0.5f) - 0.28f * pore + 0.10f * (fine - 0.5f);
    return {c, clampf(rough, 0.22f, 0.7f), clampf(h, 0.0f, 1.0f)};
}
vec4 veneerAlbedo(float u, float v) { Ven a = veneer(u, v); return vec4(a.c.x, a.c.y, a.c.z, a.rough); }
float veneerHeight(float u, float v) { return veneer(u, v).h; }

// Plywood edge: 7 veneer layers across v (one tile = one panel thickness), glue lines.
constexpr int kLayers = 7;
Ven plyEdge(float u, float v) {
    float sv = v * kLayers;
    int li = int(std::floor(sv));
    float t = sv - li;
    int lw = ((li % kLayers) + kLayers) % kLayers;
    float tone = 0.8f + 0.4f * h01(lw, 3, 51);
    float speck = tn(u, v, 24, 56, 52);
    vec3 c = srgb(205, 158, 98) * tone;
    c = c * (0.9f + 0.18f * speck);
    float glue = (t < 0.09f || t > 0.93f) ? 1.0f : 0.0f;
    c = c * (1.0f - 0.35f * glue) + vec3(0.0f);
    float rough = 0.62f + 0.12f * speck + 0.1f * glue;
    float h = 0.6f - 0.45f * glue + 0.15f * speck;
    return {c, rough, clampf(h, 0.0f, 1.0f)};
}
vec4 edgeAlbedo(float u, float v) { Ven a = plyEdge(u, v); return vec4(a.c.x, a.c.y, a.c.z, a.rough); }
float edgeHeight(float u, float v) { return plyEdge(u, v).h; }

// ---- geometry helpers -----------------------------------------------------------------------
void addTri(MeshBuilder& b, uint32_t a, uint32_t c, uint32_t d) {
    auto& A = b.vertices[a]; auto& C = b.vertices[c]; auto& D = b.vertices[d];
    vec3 pa(A.px, A.py, A.pz), pc(C.px, C.py, C.pz), pd(D.px, D.py, D.pz);
    vec3 gn = cross(pc - pa, pd - pa);
    vec3 vn(A.nx + C.nx + D.nx, A.ny + C.ny + D.ny, A.nz + C.nz + D.nz);
    if (dot(gn, vn) < 0) std::swap(c, d);
    b.indices.insert(b.indices.end(), {a, c, d});
}

// Curved moulded panel: plan rectangle (x in +-halfW, z in [z0, z1]) with rounded corners
// radius cornerR, thickness th, mid-surface height f(z) (a cylinder bent about the x axis),
// rounded edges of radius r. face = top and bottom skins, edge = laminated rim.
// Grain direction: along z (grainAlongZ) or along x.
void curvedPanel(MeshBuilder& face, MeshBuilder& edge, float halfW, float z0, float z1, float th, float r,
                 float cornerR, const std::function<float(float)>& f, bool grainAlongZ, float uo, float vo,
                 int nx = 24, int nz = 28) {
    const float h = th * 0.5f;
    float xa = -halfW + r, xb = halfW - r, za = z0 + r, zb = z1 - r;
    float cR = std::fmax(cornerR - r, 0.002f);
    auto fp = [&](float z) { return (f(z + 0.0005f) - f(z - 0.0005f)) / 0.001f; };
    auto plan = [&](float s, float t, float& x, float& z) {
        x = xa + (xb - xa) * s;
        z = za + (zb - za) * t;
        float zm = 0.5f * (za + zb);
        float cx = x >= 0 ? xb - cR : xa + cR;
        float cz = z >= zm ? zb - cR : za + cR;
        float vx = (x - cx) * (x >= 0 ? 1.0f : -1.0f), vz = (z - cz) * (z >= zm ? 1.0f : -1.0f);
        if (vx > 0 && vz > 0) {
            float mx = std::fmax(vx, vz), len = std::sqrt(vx * vx + vz * vz);
            float k = len > 1e-6f ? mx / len : 1.0f;
            x = cx + (x - cx) * k;
            z = cz + (z - cz) * k;
        }
    };
    // arc length along z for UV
    std::vector<float> arcZ(401);
    arcZ[0] = 0;
    for (int i = 1; i <= 400; ++i) {
        float zz = z0 + (z1 - z0) * i / 400.0f, zp = z0 + (z1 - z0) * (i - 1) / 400.0f;
        float dy = f(zz) - f(zp), dz = zz - zp;
        arcZ[i] = arcZ[i - 1] + std::sqrt(dy * dy + dz * dz);
    }
    auto arc = [&](float z) {
        float q = clampf((z - z0) / (z1 - z0), 0.0f, 1.0f) * 400.0f;
        int i = std::min(399, int(q));
        return arcZ[i] + (arcZ[i + 1] - arcZ[i]) * (q - i);
    };
    auto uvOf = [&](float x, float z, float& u, float& v) {
        if (grainAlongZ) { u = arc(z) + uo; v = x + vo; } else { u = x + uo; v = arc(z) + vo; }
    };
    auto normalAt = [&](float z) { return normalize(vec3(0, 1, -fp(z))); };

    std::vector<vec3> P((nx + 1) * (nz + 1));
    std::vector<vec2> Q((nx + 1) * (nz + 1));
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            float x, z;
            plan(float(i) / nx, float(j) / nz, x, z);
            Q[j * (nx + 1) + i] = {x, z};
            P[j * (nx + 1) + i] = vec3(x, f(z), z);
        }
    for (int side = 0; side < 2; ++side) {
        uint32_t base = uint32_t(face.vertices.size());
        float sg = side ? -1.0f : 1.0f;
        for (int k = 0; k < (nx + 1) * (nz + 1); ++k) {
            vec3 n = normalAt(Q[k].y);
            vec3 p = P[k] + n * (sg * h);
            vec3 nn = n * sg;
            float u, v;
            uvOf(Q[k].x, Q[k].y, u, v);
            face.vertices.push_back({p.x, p.y, p.z, nn.x, nn.y, nn.z, u, v});
        }
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                uint32_t a = base + uint32_t(j * (nx + 1) + i), b = a + 1, c = a + uint32_t(nx + 1), d = c + 1;
                addTri(face, a, b, d);
                addTri(face, a, d, c);
            }
    }
    // boundary loop (counter-clockwise in plan, starting at the corner (0,0))
    std::vector<int> loop;
    for (int i = 0; i < nx; ++i) loop.push_back(i);
    for (int j = 0; j < nz; ++j) loop.push_back(j * (nx + 1) + nx);
    for (int i = nx; i > 0; --i) loop.push_back(nz * (nx + 1) + i);
    for (int j = nz; j > 0; --j) loop.push_back(j * (nx + 1));
    size_t n = loop.size();
    vec2 cen{0.5f * (xa + xb), 0.5f * (za + zb)};
    struct Ring { float dOut, dN, no, nn; };
    std::vector<Ring> rings;
    const int seg = 2;
    for (int k = 0; k <= seg; ++k) {
        float a = 0.5f * kPi * k / seg;
        rings.push_back({r * std::sin(a), h - r + r * std::cos(a), std::sin(a), std::cos(a)});
    }
    for (int k = seg; k >= 0; --k) {
        float a = 0.5f * kPi * k / seg;
        rings.push_back({r * std::sin(a), -(h - r + r * std::cos(a)), std::sin(a), -std::cos(a)});
    }
    uint32_t base = uint32_t(edge.vertices.size());
    std::vector<float> cum(n + 1, 0.0f);
    for (size_t i = 1; i <= n; ++i) {
        vec2 a = Q[loop[i - 1]], b = Q[loop[i % n]];
        cum[i] = cum[i - 1] + std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    }
    for (auto& rg : rings)
        for (size_t i = 0; i < n; ++i) {
            vec2 qa = Q[loop[(i + n - 1) % n]], qb = Q[loop[(i + 1) % n]], q = Q[loop[i]];
            vec2 d{qb.x - qa.x, qb.y - qa.y};
            vec2 nrm{d.y, -d.x};
            float l = std::sqrt(nrm.x * nrm.x + nrm.y * nrm.y);
            nrm = {nrm.x / l, nrm.y / l};
            if (nrm.x * (q.x - cen.x) + nrm.y * (q.y - cen.y) < 0) nrm = {-nrm.x, -nrm.y};
            float fpz = fp(q.y);
            vec3 o3 = normalize(vec3(nrm.x, fpz * nrm.y, nrm.y));
            vec3 nS = normalAt(q.y);
            vec3 c(q.x, f(q.y), q.y);
            vec3 p = c + o3 * rg.dOut + nS * rg.dN;
            vec3 nv = o3 * rg.no + nS * rg.nn;
            edge.vertices.push_back({p.x, p.y, p.z, nv.x, nv.y, nv.z, cum[i], rg.dN + h});
        }
    for (size_t j = 0; j + 1 < rings.size(); ++j)
        for (size_t i = 0; i < n; ++i) {
            uint32_t i2 = uint32_t((i + 1) % n);
            uint32_t a = base + uint32_t(j * n + i), c = base + uint32_t(j * n) + i2;
            uint32_t d = base + uint32_t((j + 1) * n + i), e = base + uint32_t((j + 1) * n) + i2;
            addTri(edge, a, c, e);
            addTri(edge, a, e, d);
        }
}

// square tube between two points (rounded corners), cross-section s x s
void sqTube(MeshBuilder& dst, vec3 a, vec3 b, float s, float r = 0.003f) {
    vec3 d = b - a;
    float len = length(d);
    vec3 dir = d * (1.0f / len);
    vec3 up = std::fabs(dir.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    vec3 xax = normalize(cross(up, dir));
    vec3 yax = cross(dir, xax);
    MeshBuilder t;
    t.roundedBox({-s * 0.5f, -s * 0.5f, 0}, {s * 0.5f, s * 0.5f, len}, r, 2);
    // basis (xax, yax, dir) -> columns
    mat4 M = mat4::identity();
    M.c[0] = {xax.x, xax.y, xax.z, 0};
    M.c[1] = {yax.x, yax.y, yax.z, 0};
    M.c[2] = {dir.x, dir.y, dir.z, 0};
    M.c[3] = {a.x, a.y, a.z, 1};
    t.transform(M);
    dst.append(t);
}
}  // namespace

D3_MODEL(bentwood_chair, "School chair: black square-tube frame, moulded beech plywood seat and back",
         0.44f, 0.80f, 0.50f) {
    using namespace showcase;

    Material vm;
    vm.name = "bentwood_chair/veneer";
    vm.albedo = vec3(1.0f);
    vm.roughness = 0.32f;
    vm.albedoTexture = m.texture("bentwood_chair/veneer", veneerAlbedo, veneerHeight, 0.14f);
    vm.normalTexture = vm.albedoTexture;
    vm.uvScaleU = vm.uvScaleV = 1.0f / 0.5f;
    uint32_t veneerMat = m.material(vm);

    Material em;
    em.name = "bentwood_chair/ply_edge";
    em.albedo = vec3(1.0f);
    em.roughness = 0.65f;
    em.albedoTexture = m.texture("bentwood_chair/ply_edge", edgeAlbedo, edgeHeight, 0.5f);
    em.normalTexture = em.albedoTexture;
    em.uvScaleU = em.uvScaleV = 1.0f / 0.012f;   // one tile = one panel thickness across v
    uint32_t edgeMat = m.material(em);

    Material fm;
    fm.name = "bentwood_chair/frame";
    fm.albedo = srgb(30, 30, 32);
    fm.roughness = 0.42f;
    uint32_t frameMat = m.material(fm);

    Material sm;
    sm.name = "bentwood_chair/steel";
    sm.albedo = vec3(0.55f);
    sm.roughness = 0.32f;
    sm.metallic = 1.0f;
    uint32_t steelMat = m.material(sm);

    Material rm;
    rm.name = "bentwood_chair/rubber";
    rm.albedo = srgb(22, 22, 22);
    rm.roughness = 0.8f;
    uint32_t rubber = m.material(rm);

    MeshBuilder F, S, R, face, edge;   // frame, screws, rubber feet, plywood face, plywood edge
    const float seatH = 0.46f, sT = 0.012f;

    // ---- seat shell: dished, waterfall front, rear edge slightly lower ---------------------
    auto seatProfile = [&](float z) {
        float zz = z / 0.20f;                                       // -1 rear .. +1 front
        float y = seatH - 0.5f * sT - 0.004f - 0.016f * (1.0f - zz) * 0.5f;     // gentle backward slope
        y -= 0.006f * (1.0f - zz * zz);                             // slight dish
        float roll = (z - 0.12f) / 0.08f;
        if (roll > 0) y -= 0.038f * roll * roll;                    // waterfall front
        return y;
    };
    curvedPanel(face, edge, 0.21f, -0.20f, 0.20f, sT, 0.0025f, 0.05f, seatProfile, true, 0.17f, 0.31f);

    // ---- backrest shell (built flat, then stood up): curled back at the top --------------------
    {
        auto backProfile = [&](float t) {            // t in [-0.10, 0.10] up the backrest, result = backward displacement
            float k = (t + 0.10f) / 0.20f;
            return 0.030f * std::pow(k, 2.2f) - 0.005f * std::sin(kPi * k);
        };
        MeshBuilder bf, be;
        curvedPanel(bf, be, 0.205f, -0.10f, 0.10f, 0.010f, 0.0022f, 0.04f, backProfile, false, 0.23f, 0.09f, 26, 20);
        // cross-curvature: the middle bows back, the edges at the posts stay put (concave towards the sitter)
        for (MeshBuilder* mb : {&bf, &be})
            for (auto& vx : mb->vertices) {
                float xr = vx.px / 0.185f;
                vx.py += 0.010f * (1.0f - xr * xr);
                float slope = -0.010f * 2.0f * vx.px / (0.185f * 0.185f);   // dy/dx
                vx.nx -= slope * vx.ny;
                float l = std::sqrt(vx.nx * vx.nx + vx.ny * vx.ny + vx.nz * vx.nz);
                vx.nx /= l; vx.ny /= l; vx.nz /= l;
            }
        // local (x, displacement y, along z) -> world: along z -> up (y), +displacement -> -z
        mat4 M = translate({0, 0.715f, -0.236f}) * rotX(-90.0f);
        bf.transform(M);
        be.transform(M);
        face.append(bf);
        edge.append(be);
        // screws through the shell into the rear posts
        for (float sx : {-0.185f, 0.185f})
            for (float sy : {0.655f, 0.775f}) {
                float zsurf = -0.236f - backProfile(sy - 0.715f) + 0.005f;
                MeshBuilder sc;
                sc.cylinder({0, 0, 0}, 0.0045f, 0.0018f, 10);
                sc.transform(translate({sx, sy, zsurf - 0.0006f}) * rotX(90.0f));
                S.append(sc);
            }
    }

    // ---- steel frame: two side frames + cross tubes ----------------------------------------------
    const float xs = 0.185f, tb = 0.024f;
    const float rakeBot = -0.17f, rakeTop = -0.265f;        // rear post z at y=0 and y=0.80
    auto postZ = [&](float y) { return rakeBot + (rakeTop - rakeBot) * (y / 0.80f); };
    for (float sx : {-xs, xs}) {
        // front leg (vertical) to the seat rail
        sqTube(F, {sx, 0.012f, 0.172f}, {sx, 0.417f, 0.172f}, tb);
        // seat rail along the side under the seat
        sqTube(F, {sx, 0.405f, 0.172f + 0.0f}, {sx, 0.405f, postZ(0.405f)}, tb);
        // rear post from the floor to just above the backrest
        sqTube(F, {sx, 0.012f, postZ(0.012f)}, {sx, 0.80f, postZ(0.80f)}, tb);
        // diagonal brace between the front leg and the rear post lower down
        sqTube(F, {sx, 0.20f, 0.172f}, {sx, 0.20f, postZ(0.20f)}, 0.018f, 0.002f);
        // rubber feet
        R.roundedBox({sx - 0.014f, 0.0f, 0.172f - 0.014f}, {sx + 0.014f, 0.016f, 0.172f + 0.014f}, 0.004f, 2);
        MeshBuilder foot;
        foot.roundedBox({-0.014f, 0.0f, -0.014f}, {0.014f, 0.016f, 0.014f}, 0.004f, 2);
        foot.transform(translate({sx, 0, postZ(0.008f)}) * rotX(-6.8f));
        R.append(foot);
    }
    // cross tubes: under the front of the seat, at the rear under the seat, and a lower rear stretcher
    sqTube(F, {-xs, 0.405f, 0.172f}, {xs, 0.405f, 0.172f}, tb);
    sqTube(F, {-xs, 0.405f, postZ(0.405f)}, {xs, 0.405f, postZ(0.405f)}, tb);
    sqTube(F, {-xs, 0.20f, postZ(0.20f)}, {xs, 0.20f, postZ(0.20f)}, 0.018f, 0.002f);
    // end caps of the post tops (black plastic plugs)
    for (float sx : {-xs, xs}) {
        MeshBuilder cap;
        cap.roundedBox({-0.0135f, 0.0f, -0.0135f}, {0.0135f, 0.012f, 0.0135f}, 0.004f, 2);
        cap.transform(translate({sx, 0.80f, postZ(0.80f)}) * rotX(-6.8f));
        R.append(cap);
    }
    // seat screws (pan heads) near the corners
    for (float sx : {-0.185f, 0.185f})
        for (float sz : {-0.16f, 0.15f}) {
            float y = seatProfile(sz) + 0.5f * sT;
            S.cylinder({sx, y - 0.0005f, sz}, 0.0045f, 0.0018f, 10);
        }

    // flat mounting plates welded on the side rails, carrying the seat shell at the screw points
    for (float sx : {-0.185f, 0.185f})
        for (float sz : {-0.16f, 0.15f}) {
            float top = seatProfile(sz) - 0.5f * sT - 0.0008f;
            F.roundedBox({sx - 0.016f, 0.4155f, sz - 0.032f}, {sx + 0.016f, top, sz + 0.032f}, 0.0015f, 1);
        }

    m.b = face;  m.emit(veneerMat);
    m.b = edge;  m.emit(edgeMat);
    m.b = F;     m.emit(frameMat);
    m.b = R;     m.emit(rubber);
    m.b = S;     m.emit(steelMat);
}
