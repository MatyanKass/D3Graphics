// White PVC double-glazed window filling the opening (2.20 x 1.50 m),
// laid out like photo 04: a tilt-and-turn sash on the left (hinges left, handle on its right
// stile) and a wide fixed light on the right. Stepped frame profile, glazing beads, rubber
// gaskets, welded mitre lines, screw caps, silicone seams, dust on the glazing ledges and a
// curved plaster return (the arch of the wall niche) in the upper right corner.
// Origin: bottom centre of the opening, z = 0 is the middle of the frame depth; the front
// (+Z) faces into the room.
#include "model.h"

namespace {
using namespace showcase;

// ---- Textures ---------------------------------------------------------------------
// White PVC: satin, faint orange peel, slightly creamy with grey dirt in the hollows.
vec4 pvcAlbedo(float u, float v) {
    float n = fbm2(u * 6.0f, v * 6.0f, 1001, 3, 6);
    float streak = fbm2(u * 3.0f, v * 12.0f, 1004, 3, 0);  // faint wipe marks from cleaning
    float fine = fbm2(u * 90.0f, v * 90.0f, 1002, 2, 90);
    float smudge = clampf((fbm2(u * 11.0f, v * 11.0f, 1005, 3, 11) - 0.62f) * 4.0f, 0.0f, 1.0f);  // fingerprint haze
    vec3 base = srgb(239, 239, 234), warm = srgb(226, 222, 208), grey = srgb(205, 204, 198);
    float k = clampf((n - 0.45f) * 1.4f, 0.0f, 0.6f);
    float g = clampf((streak - 0.60f) * 1.2f, 0.0f, 0.22f);
    vec3 c = (base * (1.0f - k) + warm * k) * (1.0f - g) + grey * g;
    c = c * (0.985f + 0.03f * fine);
    c = c * (1.0f - 0.015f * smudge);
    return vec4(c.x, c.y, c.z, 0.34f + 0.10f * n + 0.06f * fine + 0.12f * g - 0.08f * smudge);
}
float pvcHeight(float u, float v) {
    // foil orange peel at two scales plus a very soft extrusion waviness
    return 0.5f + 0.25f * (fbm2(u * 90.0f, v * 90.0f, 1003, 2, 90) - 0.5f) + 0.15f * (fbm2(u * 30.0f, v * 30.0f, 1006, 2, 30) - 0.5f);
}

// Matt plaster / paint on the niche return: hand-trowelled, a little yellowed, hairline cracks.
vec4 plasterAlbedo(float u, float v) {
    float n = fbm2(u * 8.0f, v * 8.0f, 1011, 4, 8);
    float fine = fbm2(u * 120.0f, v * 120.0f, 1012, 2, 120);
    float trowel = fbm2(u * 4.0f, v * 14.0f, 1015, 3, 0);
    float crack = std::fabs(fbm2(u * 6.0f, v * 6.0f, 1016, 4, 6) - 0.5f);
    float cr = 1.0f - clampf(crack * 110.0f, 0.0f, 1.0f);
    vec3 c = srgb(237, 235, 227) * (0.95f + 0.07f * n + 0.03f * fine + 0.03f * trowel);
    c = c * (1.0f - 0.07f * cr * cr);
    // roller stipple of the emulsion: tiny sheen variation
    float stip = fbm2(u * 60.0f, v * 60.0f, 1017, 2, 60);
    return vec4(c.x, c.y, c.z, 0.80f + 0.08f * fine - 0.06f * (stip - 0.5f));
}
float plasterHeight(float u, float v) {
    float crack = std::fabs(fbm2(u * 6.0f, v * 6.0f, 1016, 4, 6) - 0.5f);
    float cr = 1.0f - clampf(crack * 110.0f, 0.0f, 1.0f);
    return clampf(0.5f + 0.5f * (0.6f * fbm2(u * 40.0f, v * 40.0f, 1013, 3, 40) + 0.4f * fbm2(u * 120.0f, v * 120.0f, 1014, 2, 120) - 0.5f) -
                      0.15f * cr * cr,
                  0.0f, 1.0f);
}

// ---- Geometry helpers -------------------------------------------------------------
void bar(ModelCtx& m, float x0, float x1, float y0, float y1, float z0, float z1, float r = 0.003f) {
    m.b.roundedBox({x0, y0, z0}, {x1, y1, z1}, r, 2);
}

// Thin weld line along a mitre, lying just above the face at z.
void mitre(ModelCtx& m, float ax, float ay, float bx, float by, float z) {
    float dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy);
    const float w = 0.0007f;
    vec3 u(dx, dy, 0.0f), v(-dy / len * w, dx / len * w, 0.0f);
    m.b.quad(vec3(ax, ay, z) - v * 0.5f, u, v);
}

// Four mitre lines of a rectangular frame whose bars are `w` wide.
void mitres(ModelCtx& m, float x0, float x1, float y0, float y1, float w, float z) {
    mitre(m, x0, y0, x0 + w, y0 + w, z);
    mitre(m, x1, y0, x1 - w, y0 + w, z);
    mitre(m, x0, y1, x0 + w, y1 - w, z);
    mitre(m, x1, y1, x1 - w, y1 - w, z);
}

// Rubber gasket strip around a rectangle (sits in the gap between sash and frame).
void gasketRect(ModelCtx& m, float x0, float x1, float y0, float y1) {
    const float g = 0.0035f, zb = -0.022f, zt = 0.027f;
    bar(m, x0 - g, x0 + 0.0005f, y0 - g, y1 + g, zb, zt, 0.0012f);
    bar(m, x1 - 0.0005f, x1 + g, y0 - g, y1 + g, zb, zt, 0.0012f);
    bar(m, x0, x1, y0 - g, y0 + 0.0005f, zb, zt, 0.0012f);
    bar(m, x0, x1, y1 - 0.0005f, y1 + g, zb, zt, 0.0012f);
}

// Spacer frame of a double glazing unit (visible as a grey line behind the bead).
void spacerRect(ModelCtx& m, float x0, float x1, float y0, float y1, float inset, float width) {
    float a = x0 + inset, b = x1 - inset, c = y0 + inset, d = y1 - inset;
    bar(m, a, a + width, c, d, -0.0085f, 0.0085f, 0.0008f);
    bar(m, b - width, b, c, d, -0.0085f, 0.0085f, 0.0008f);
    bar(m, a + width, b - width, c, c + width, -0.0085f, 0.0085f, 0.0008f);
    bar(m, a + width, b - width, d - width, d, -0.0085f, 0.0085f, 0.0008f);
}

// Glass pane pair (double glazing: two panes 16 mm apart).
void glassRect(ModelCtx& m, float x0, float x1, float y0, float y1) {
    for (int k = 0; k < 2; ++k) {
        float z = k ? 0.008f : -0.008f;
        m.b.quad({x0, y0, z}, {x1 - x0, 0, 0}, {0, y1 - y0, 0});
    }
}

// Round white cap hiding a frame fixing screw.
void screwCap(ModelCtx& m, float x, float y, float z) {
    MeshBuilder c;
    c.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0062f, 0.0f}, {0.0062f, 0.0009f}, {0.0052f, 0.0020f}, {0.0, 0.0026f}}, 14, false, false);
    c.transform(translate({x, y, z}) * rotX(90.0f));
    m.b.append(c);
}

struct Rect { float x0, x1, y0, y1; };
}  // namespace

D3_MODEL(window_unit, "White PVC window: tilt-turn sash and a fixed light, 2.20 x 1.50 m", 2.20f, 1.50f, 0.07f) {
    using namespace showcase;
    Material pvc;
    pvc.name = "window_unit/pvc";
    pvc.albedo = vec3(1.0f);
    pvc.albedoTexture = m.texture("window_unit/pvc", pvcAlbedo, pvcHeight, 0.05f);
    pvc.normalTexture = pvc.albedoTexture;
    pvc.uvScaleU = pvc.uvScaleV = 1.0f / 0.5f;
    uint32_t pvcM = m.material(pvc);

    Material plaster;
    plaster.name = "window_unit/plaster";
    plaster.albedo = vec3(1.0f);
    plaster.albedoTexture = m.texture("window_unit/plaster", plasterAlbedo, plasterHeight, 0.25f);
    plaster.normalTexture = plaster.albedoTexture;
    plaster.uvScaleU = plaster.uvScaleV = 1.0f / 1.0f;
    uint32_t plasterM = m.material(plaster);

    Material gasket;
    gasket.name = "window_unit/gasket";
    gasket.albedo = srgb(30, 30, 30);
    gasket.roughness = 0.7f;
    uint32_t gasketM = m.material(gasket);

    Material seam;
    seam.name = "window_unit/seam";
    seam.albedo = srgb(198, 197, 190);
    seam.roughness = 0.55f;
    uint32_t seamM = m.material(seam);

    Material spacer;
    spacer.name = "window_unit/spacer";
    spacer.albedo = vec3(0.40f, 0.41f, 0.42f);
    spacer.metallic = 1.0f;
    spacer.roughness = 0.38f;
    uint32_t spacerM = m.material(spacer);

    Material handle;   // glossier white plastic: handles, hinge covers, silicone beads
    handle.name = "window_unit/handle";
    handle.albedo = srgb(234, 234, 229);
    handle.roughness = 0.28f;
    uint32_t handleM = m.material(handle);

    Material dust;
    dust.name = "window_unit/dust";
    dust.albedo = srgb(172, 166, 154);
    dust.roughness = 0.95f;
    uint32_t dustM = m.material(dust);

    Material hw;       // grey metal parts visible at the sash edge (keeper plate, hinge pin)
    hw.name = "window_unit/steel";
    hw.albedo = vec3(0.50f, 0.51f, 0.52f);
    hw.metallic = 1.0f;
    hw.roughness = 0.42f;
    uint32_t hwM = m.material(hw);

    Material glass;
    glass.name = "window_unit/glass";
    glass.albedo = vec3(1.0f);
    glass.roughness = 0.0f;
    uint32_t glassM = m.material(glass);

    // Separate builders keep the emit count down: parts with the same material merge.
    MeshBuilder pvcB, gasketB, seamB, spacerB, handleB, glassB, dustB, hwB;
    auto swap = [&](MeshBuilder& dst) {  // move m.b content into dst
        dst.append(m.b);
        m.b = MeshBuilder();
    };

    const float FX = 1.10f, FH = 1.50f, fz0 = -0.035f, fz1 = 0.035f;
    const float fw = 0.065f, face = 0.050f, step = 0.022f;

    // ---- Outer frame -------------------------------------------------------------
    // The bottom bar reaches 12 mm below the origin so it sits on the sill.
    bar(m, -FX, -FX + fw, -0.012f, FH, fz0, step, 0.003f);
    bar(m, FX - fw, FX, -0.012f, FH, fz0, step, 0.003f);
    bar(m, -FX + fw, FX - fw, -0.012f, 0.065f, fz0, step, 0.003f);
    bar(m, -FX + fw, FX - fw, FH - fw, FH, fz0, step, 0.003f);
    bar(m, -FX, -FX + face, -0.012f, FH, fz0, fz1, 0.003f);
    bar(m, FX - face, FX, -0.012f, FH, fz0, fz1, 0.003f);
    bar(m, -FX + face, FX - face, -0.012f, 0.050f, fz0, fz1, 0.003f);
    bar(m, -FX + face, FX - face, FH - face, FH, fz0, fz1, 0.003f);
    // Drainage covers on the bottom bar (little oval caps) and a slightly raised sash
    // seat strip: real frames have both.
    for (float x : {-0.78f, -0.18f, 0.55f})
        bar(m, x - 0.018f, x + 0.018f, 0.030f, 0.036f, fz1 - 0.001f, fz1 + 0.0012f, 0.0025f);
    swap(pvcB);
    mitres(m, -FX, FX, 0.0f, FH, face, fz1 + 0.0004f);
    swap(seamB);

    // ---- Impost between the sash and the fixed light -------------------------------
    Rect A{-1.047f, -0.170f, 0.053f, 1.447f};
    const float ix0 = A.x1 + 0.004f, ix1 = ix0 + 0.082f;   // impost (rebate to rebate)
    bar(m, ix0, ix1, 0.065f, FH - 0.065f, fz0, step, 0.003f);
    bar(m, ix0 + 0.015f, ix1 - 0.015f, 0.065f, FH - 0.065f, fz0, fz1, 0.003f);
    swap(pvcB);

    // ---- Opening sash A (tilt and turn, hinges left) ------------------------------
    {
        const float w = 0.050f, zb = -0.030f, zf = 0.038f, bead = 0.018f, zBead = 0.030f;
        const Rect r = A;
        bar(m, r.x0, r.x0 + w, r.y0, r.y1, zb, zf, 0.004f);
        bar(m, r.x1 - w, r.x1, r.y0, r.y1, zb, zf, 0.004f);
        bar(m, r.x0 + w, r.x1 - w, r.y0, r.y0 + w, zb, zf, 0.004f);
        bar(m, r.x0 + w, r.x1 - w, r.y1 - w, r.y1, zb, zf, 0.004f);
        bar(m, r.x0 + w - 0.002f, r.x0 + w + bead, r.y0 + w - 0.002f, r.y1 - w + 0.002f, 0.0f, zBead, 0.0025f);
        bar(m, r.x1 - w - bead, r.x1 - w + 0.002f, r.y0 + w - 0.002f, r.y1 - w + 0.002f, 0.0f, zBead, 0.0025f);
        bar(m, r.x0 + w + bead - 0.002f, r.x1 - w - bead + 0.002f, r.y0 + w - 0.002f, r.y0 + w + bead, 0.0f, zBead, 0.0025f);
        bar(m, r.x0 + w + bead - 0.002f, r.x1 - w - bead + 0.002f, r.y1 - w - bead, r.y1 - w + 0.002f, 0.0f, zBead, 0.0025f);
        swap(pvcB);
        mitres(m, r.x0, r.x1, r.y0, r.y1, w, zf + 0.0004f);
        // glazing bead mitres (45 degree seams in the bead corners)
        {
            float a = r.x0 + w, b = r.x1 - w, c = r.y0 + w, d = r.y1 - w;
            mitre(m, a - 0.002f, c - 0.002f, a + bead, c + bead, zBead + 0.0004f);
            mitre(m, b + 0.002f, c - 0.002f, b - bead, c + bead, zBead + 0.0004f);
            mitre(m, a - 0.002f, d + 0.002f, a + bead, d - bead, zBead + 0.0004f);
            mitre(m, b + 0.002f, d + 0.002f, b - bead, d - bead, zBead + 0.0004f);
        }
        swap(seamB);
        gasketRect(m, r.x0, r.x1, r.y0, r.y1);
        swap(gasketB);
        glassRect(m, r.x0 + 0.060f, r.x1 - 0.060f, r.y0 + 0.060f, r.y1 - 0.060f);
        swap(glassB);
        spacerRect(m, r.x0, r.x1, r.y0, r.y1, 0.066f, 0.012f);
        swap(spacerB);
    }

    // ---- Fixed light C -------------------------------------------------------------
    const float cx0 = ix1, cx1 = FX - fw, cy0 = 0.065f, cy1 = FH - fw;
    {
        const float bead = 0.022f, zBead = 0.030f;
        bar(m, cx0, cx0 + bead, cy0, cy1, 0.0f, zBead, 0.003f);
        bar(m, cx1 - bead, cx1, cy0, cy1, 0.0f, zBead, 0.003f);
        bar(m, cx0 + bead - 0.002f, cx1 - bead + 0.002f, cy0, cy0 + bead, 0.0f, zBead, 0.003f);
        bar(m, cx0 + bead - 0.002f, cx1 - bead + 0.002f, cy1 - bead, cy1, 0.0f, zBead, 0.003f);
        swap(pvcB);
        // bead mitres
        mitre(m, cx0, cy0, cx0 + bead, cy0 + bead, zBead + 0.0004f);
        mitre(m, cx1, cy0, cx1 - bead, cy0 + bead, zBead + 0.0004f);
        mitre(m, cx0, cy1, cx0 + bead, cy1 - bead, zBead + 0.0004f);
        mitre(m, cx1, cy1, cx1 - bead, cy1 - bead, zBead + 0.0004f);
        // small butt joint in the long top and bottom beads (where the bead was cut)
        for (float x : {0.31f, 0.62f}) {
            m.b.quad({x, cy0, zBead + 0.0004f}, {0.0007f, 0, 0}, {0, bead, 0});
            m.b.quad({x + 0.05f, cy1 - bead, zBead + 0.0004f}, {0.0007f, 0, 0}, {0, bead, 0});
        }
        swap(seamB);
        glassRect(m, cx0 + 0.014f, cx1 - 0.014f, cy0 + 0.014f, cy1 - 0.014f);
        swap(glassB);
        spacerRect(m, cx0, cx1, cy0, cy1, 0.018f, 0.012f);
        swap(spacerB);
    }

    // ---- Hardware ------------------------------------------------------------------
    // Handle on the sash's right stile (lever pointing down = locked), keeper plates on the
    // impost, hinge covers on the hinge side.
    {
        const float cx = A.x1 - 0.025f, cy = 0.74f;
        bar(m, cx - 0.0125f, cx + 0.0125f, cy - 0.075f, cy + 0.075f, 0.0375f, 0.0425f, 0.0035f);  // rosette plate
        // round cover disc on the plate, boss and neck
        MeshBuilder boss;
        boss.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0115f, 0.0f}, {0.0115f, 0.003f}, {0.0098f, 0.0062f}, {0.0f, 0.0072f}}, 24, false, false);
        boss.transform(translate({cx, cy, 0.0425f}) * rotX(90.0f));
        m.b.append(boss);
        bar(m, cx - 0.0075f, cx + 0.0075f, cy - 0.0075f, cy + 0.0075f, 0.0480f, 0.0560f, 0.003f);
        // lever: slightly flared towards the tip
        std::vector<vec3> lev;
        for (int i = 0; i <= 8; ++i) {
            float t = float(i) / 8.0f;
            lev.push_back({cx, cy - 0.003f - 0.118f * t, 0.0585f + 0.003f * t});
        }
        m.b.tube(lev, 0.0068f, 10, true);
        m.b.sphere({cx, cy - 0.122f, 0.0613f}, 0.0086f, 12, 8);
        // two screw-hole dots on the plate
        for (float dy : {-0.058f, 0.058f}) m.b.sphere({cx, cy + dy, 0.0426f}, 0.0030f, 8, 4);
    }
    for (float y : {0.20f, 1.20f}) {
        bar(m, A.x0 - 0.008f, A.x0 + 0.026f, y - 0.040f, y + 0.040f, 0.030f, 0.0435f, 0.004f);   // hinge covers
    }
    // top corner hinge arm / tilt stay on the sash top rail
    bar(m, A.x0 + 0.060f, A.x0 + 0.180f, A.y1 - 0.040f, A.y1 - 0.034f, 0.0385f, 0.0405f, 0.0015f);
    swap(handleB);

    // Steel keeper plates on the impost (where the locking bolts engage) and the sash edge.
    for (float y : {0.30f, 0.74f, 1.18f}) {
        bar(m, ix0 + 0.004f, ix0 + 0.020f, y - 0.018f, y + 0.018f, step + 0.0003f, step + 0.0020f, 0.0008f);
    }
    bar(m, A.x1 - 0.0045f, A.x1 + 0.0005f, 0.74f - 0.085f, 0.74f + 0.085f, 0.0345f, 0.0372f, 0.0008f);  // handle-side gap plate
    swap(hwB);

    // Screw caps on the frame jambs and rails (hide the fixing screws).
    for (float y : {0.24f, 0.75f, 1.26f}) {
        screwCap(m, -FX + 0.0185f, y, fz1 + 0.0003f);
        screwCap(m, FX - 0.0185f, y, fz1 + 0.0003f);
    }
    for (float x : {-0.70f, 0.10f, 0.80f}) screwCap(m, x, FH - 0.0185f, fz1 + 0.0003f);
    swap(handleB);

    // Silicone seam where the frame meets the plaster: a creamy bead running along the
    // frame's outer edge on the jambs and the head, slightly uneven.
    {
        auto bead = [&](vec3 a, vec3 b) {
            std::vector<vec3> p;
            const int n = 36;
            for (int i = 0; i <= n; ++i) {
                float t = float(i) / n;
                vec3 q = a + (b - a) * t;
                float w = 0.0007f * std::sin(t * 41.0f + a.x * 7.0f) + 0.0006f * (noise2(t * 9.0f, a.x + a.y, 55, 9) - 0.5f);
                q.z += w;
                p.push_back(q);
            }
            m.b.tube(p, 0.0020f, 6, true);
        };
        bead({-FX - 0.0010f, 0.04f, fz1 + 0.0004f}, {-FX - 0.0010f, FH, fz1 + 0.0004f});
        bead({FX + 0.0010f, 0.04f, fz1 + 0.0004f}, {FX + 0.0010f, FH, fz1 + 0.0004f});
        bead({-FX, FH + 0.0010f, fz1 + 0.0004f}, {FX, FH + 0.0010f, fz1 + 0.0004f});
    }
    swap(handleB);

    // ---- Dust on the horizontal ledges (bead tops and frame step), broken lengths --------
    {
        auto dustRun = [&](float xa, float xb, float y, float za, float zb) {
            float x = xa;
            while (x < xb) {
                float len = m.rng.range(0.025f, 0.12f), gap = m.rng.range(0.01f, 0.07f);
                float xe = std::fmin(x + len, xb);
                float zin = m.rng.range(0.0f, 0.004f);
                bar(m, x, xe, y, y + m.rng.range(0.0008f, 0.0022f), za + zin, zb - m.rng.range(0.0f, 0.004f), 0.0006f);
                x = xe + gap;
            }
        };
        const float w = 0.050f, bead = 0.018f;
        dustRun(A.x0 + w + bead, A.x1 - w - bead, A.y0 + w + bead, 0.004f, 0.027f);           // sash ledge
        dustRun(cx0 + 0.022f, cx1 - 0.022f, cy0 + 0.022f, 0.004f, 0.027f);                    // fixed light ledge
        dustRun(-FX + fw, A.x0 + 0.02f, 0.065f, -0.030f, 0.020f);                            // frame step (sash stile)
        dustRun(ix1, FX - fw, 0.065f, -0.030f, 0.0f);                                         // frame step bottom, behind the bead
        // dust gathered in the bottom corners of the openings
        for (float sx : {-1.0f, 1.0f}) {
            m.b.roundedBox({sx > 0 ? A.x1 - w - bead - 0.040f : A.x0 + w + bead, A.y0 + w + bead, 0.008f},
                           {sx > 0 ? A.x1 - w - bead : A.x0 + w + bead + 0.040f, A.y0 + w + bead + 0.0035f, 0.026f}, 0.001f, 1);
        }
    }
    swap(dustB);

    // ---- Small details ----------------------------------------------------------------
    {
        // hinge pin caps (steel) at the ends of the hinge covers, rivets of the tilt stay,
        // locking cams on the sash edge, keeper plate screws
        for (float y : {0.20f, 1.20f})
            for (float dy : {-0.0415f, 0.0415f}) {
                MeshBuilder pc;
                pc.lathe({0, 0, 0}, {{0.0f, 0.0f}, {0.0045f, 0.0f}, {0.0045f, 0.0018f}, {0.0034f, 0.0030f}, {0.0f, 0.0034f}}, 12, false, false);
                pc.transform(translate({A.x0 + 0.009f, y + dy, 0.0368f}) * rotX(dy > 0 ? 0.0f : 180.0f));
                m.b.append(pc);
            }
        for (float x : {A.x0 + 0.068f, A.x0 + 0.172f}) m.b.sphere({x, A.y1 - 0.037f, 0.0405f}, 0.0022f, 8, 4);
        for (float y : {0.30f, 1.18f}) m.b.tube({{A.x1 - 0.001f, y, 0.031f}, {A.x1 + 0.0035f, y, 0.031f}}, 0.0045f, 10, true);
        for (float y : {0.30f, 0.74f, 1.18f})
            for (float dy : {-0.012f, 0.012f}) m.b.sphere({ix0 + 0.012f, y + dy, step + 0.0020f}, 0.0018f, 8, 4);
        swap(hwB);

        // rotating cover ring of the handle rosette (a fine seam around the boss), and the
        // trickle vent on the frame head: slotted cover, dark slot
        const float hcx = A.x1 - 0.025f, hcy = 0.74f;
        std::vector<vec3> ring;
        for (int i = 0; i <= 28; ++i) {
            float a = float(i) / 28.0f * 2.0f * kPi;
            ring.push_back({hcx + 0.0116f * std::cos(a), hcy + 0.0116f * std::sin(a), 0.0440f});
        }
        m.b.tube(ring, 0.0004f, 4, false);
        swap(seamB);
        bar(m, -0.80f, -0.42f, FH - face + 0.010f, FH - face + 0.036f, fz1 - 0.001f, fz1 + 0.0055f, 0.0025f);
        // energy label sticker forgotten on the glass of the fixed light (no text), one
        // corner lifted
        bar(m, cx1 - 0.105f, cx1 - 0.030f, cy0 + 0.030f, cy0 + 0.085f, 0.0082f, 0.0086f, 0.0003f);
        {
            MeshBuilder cn;
            cn.quad({0, 0, 0}, {0.014f, 0, 0}, {0, 0.014f, 0});
            cn.transform(translate({cx1 - 0.044f, cy0 + 0.071f, 0.0088f}) * rotX(-25.0f));
            m.b.append(cn);
        }
        swap(handleB);
        for (float x : {-0.76f, -0.71f, -0.66f, -0.61f, -0.56f, -0.51f, -0.46f})
            bar(m, x - 0.016f, x + 0.016f, FH - face + 0.020f, FH - face + 0.026f, fz1 + 0.0050f, fz1 + 0.0058f, 0.0008f);
        // a dead fly in the bottom right corner of the sash opening
        {
            const float w = 0.050f, bead = 0.018f;
            vec3 f(A.x1 - w - bead - 0.022f, A.y0 + w + bead + 0.0035f, 0.018f);
            MeshBuilder fl;
            fl.sphere({0, 0, 0}, 1.0f, 8, 5);
            fl.transform(translate(f) * rotateY(0.6f) * scale(vec3(0.0034f, 0.0016f, 0.0017f)));
            m.b.append(fl);
            m.b.sphere(f + vec3(-0.0035f, 0.0004f, 0.0018f), 0.0012f, 6, 4);
            for (int k = 0; k < 3; ++k)
                for (float sd : {-1.0f, 1.0f})
                    m.b.tube({f + vec3(-0.0015f + 0.0015f * k, 0.0f, 0.0f), f + vec3(-0.002f + 0.002f * k, 0.0020f, sd * 0.0035f)}, 0.00025f, 3, false);
        }
        swap(gasketB);
        // a few spider threads in the top right corner of the fixed light
        {
            vec3 c(cx1 - 0.022f, cy1 - 0.022f, 0.020f);
            for (int k = 0; k < 4; ++k) {
                float a = 3.3f + 0.42f * k;
                vec3 e = c + vec3(0.06f * std::cos(a), 0.06f * std::sin(a) * 0.9f + 0.03f, 0.0f);
                e.x = std::fmin(e.x, cx1 - 0.022f);
                e.y = std::fmin(std::fmax(e.y, cy1 - 0.11f), cy1 - 0.022f);
                vec3 mid = (c + e) * 0.5f + vec3(0.0f, -0.004f, 0.0f);
                m.b.tube({c, mid, e}, 0.00015f, 3, false);
            }
        }
        swap(dustB);
    }

    // ---- Plaster return: concave arch in the upper right corner of the niche ------
    // Slightly hand-made: the radius wobbles by a few millimetres, the arris is rounded.
    MeshBuilder plasterB;
    {
        const float R = 0.55f, cx = FX - R, cy = FH - R, zBack = 0.035f, zFront = 0.25f;
        auto rad = [&](float a) { return R + 0.004f * (noise2(a * 3.0f, 0.3f, 66, 5) - 0.5f); };
        // curved soffit (quarter cylinder along z)
        m.b.sheet(40, 6, [&](float s, float t) {
            float a = s * 1.5707963f, r = rad(a);
            return vec3(cx + r * std::cos(a), cy + r * std::sin(a), lerpf(zBack, zFront, t));
        });
        // flat face just proud of the wall plane, from the arc out past the square corner
        m.b.sheet(40, 3, [&](float s, float t) {
            float a = s * 1.5707963f;
            float k = (R + 0.006f) / std::fmax(std::cos(a), std::sin(a));  // ends 6 mm over the wall edge
            vec3 p0(cx + rad(a) * std::cos(a), cy + rad(a) * std::sin(a), zFront + 0.0008f);
            vec3 p1(cx + k * std::cos(a), cy + k * std::sin(a), zFront + 0.0008f);
            return p0 + (p1 - p0) * t;
        });
        swap(plasterB);
        // rounded arris along the arch edge (a roll of plaster / corner bead)
        std::vector<vec3> arr;
        for (int i = 0; i <= 40; ++i) {
            float a = float(i) / 40.0f * 1.5707963f, r = rad(a);
            arr.push_back({cx + r * std::cos(a), cy + r * std::sin(a), zFront + 0.0008f});
        }
        m.b.tube(arr, 0.0065f, 7, true);
        swap(plasterB);
    }

    // One draw per material.
    m.b = pvcB;      m.emit(pvcM);
    m.b = seamB;     m.emit(seamM);
    m.b = gasketB;   m.emit(gasketM);
    m.b = spacerB;   m.emit(spacerM);
    m.b = handleB;   m.emit(handleM);
    m.b = hwB;       m.emit(hwM);
    m.b = dustB;     m.emit(dustM);
    m.b = plasterB;  m.emit(plasterM, true);
    m.b = glassB;    m.emit(glassM, false, false, DrawKind::Glass);
}
