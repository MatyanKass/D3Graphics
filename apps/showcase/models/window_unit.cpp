// White PVC double-glazed window filling the opening in the owner's room (2.20 x 1.50 m):
// outer frame, two opening sashes with handles and hinge covers, an impost and a fixed
// light on the right, rubber gaskets, welded corners, spacer bars in the glazing and a
// curved plaster return in the upper right corner of the wall niche.
// Origin: bottom centre of the opening, z = 0 is the middle of the frame depth; the front
// (+Z) faces into the room.
#include "model.h"

namespace {
using namespace showcase;

// ---- Textures ---------------------------------------------------------------------
// White PVC: faint orange peel, very light cream/grey variation.
vec4 pvcAlbedo(float u, float v) {
    float n = fbm2(u * 6.0f, v * 6.0f, 1001, 3, 6);
    float fine = fbm2(u * 90.0f, v * 90.0f, 1002, 2, 90);
    vec3 base = srgb(238, 238, 233), warm = srgb(228, 224, 212);
    float k = clampf((n - 0.45f) * 1.4f, 0.0f, 0.6f);
    vec3 c = (base * (1.0f - k) + warm * k) * (0.985f + 0.03f * fine);
    return vec4(c.x, c.y, c.z, 0.36f + 0.1f * n + 0.05f * fine);
}
float pvcHeight(float u, float v) { return 0.5f + 0.35f * (fbm2(u * 90.0f, v * 90.0f, 1003, 2, 90) - 0.5f); }

// Matt plaster / paint on the niche return.
vec4 plasterAlbedo(float u, float v) {
    float n = fbm2(u * 8.0f, v * 8.0f, 1011, 4, 8);
    float fine = fbm2(u * 120.0f, v * 120.0f, 1012, 2, 120);
    vec3 c = srgb(236, 235, 229) * (0.95f + 0.07f * n + 0.03f * fine);
    return vec4(c.x, c.y, c.z, 0.82f + 0.1f * fine);
}
float plasterHeight(float u, float v) {
    return 0.5f + 0.5f * (0.6f * fbm2(u * 40.0f, v * 40.0f, 1013, 3, 40) + 0.4f * fbm2(u * 120.0f, v * 120.0f, 1014, 2, 120) - 0.5f);
}

// ---- Geometry helpers -------------------------------------------------------------
void bar(ModelCtx& m, float x0, float x1, float y0, float y1, float z0, float z1, float r = 0.003f) {
    m.b.roundedBox({x0, y0, z0}, {x1, y1, z1}, r, 2);
}

// Thin weld line along a mitre, lying just above the face at z.
void mitre(ModelCtx& m, float ax, float ay, float bx, float by, float z) {
    float dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy);
    const float w = 0.0009f;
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

struct Rect { float x0, x1, y0, y1; };
}  // namespace

D3_MODEL(window_unit, "White PVC window: two sashes and a fixed light, 2.20 x 1.50 m", 2.20f, 1.50f, 0.07f) {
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
    seam.albedo = srgb(176, 176, 170);
    seam.roughness = 0.6f;
    uint32_t seamM = m.material(seam);

    Material spacer;
    spacer.name = "window_unit/spacer";
    spacer.albedo = vec3(0.40f, 0.41f, 0.42f);
    spacer.metallic = 1.0f;
    spacer.roughness = 0.38f;
    uint32_t spacerM = m.material(spacer);

    Material handle;
    handle.name = "window_unit/handle";
    handle.albedo = srgb(234, 234, 229);
    handle.roughness = 0.3f;
    uint32_t handleM = m.material(handle);

    Material glass;
    glass.name = "window_unit/glass";
    glass.albedo = vec3(1.0f);
    glass.roughness = 0.0f;
    uint32_t glassM = m.material(glass);

    // Separate builders keep the emit count down: parts with the same material merge.
    MeshBuilder pvcB, gasketB, seamB, spacerB, handleB, glassB;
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
    swap(pvcB);
    mitres(m, -FX, FX, 0.0f, FH, face, fz1 + 0.0003f);
    swap(seamB);

    // ---- Impost between the sash B and the fixed light C -------------------------
    const float ix0 = 0.364f, ix1 = 0.446f;     // impost (rebate to rebate)
    bar(m, ix0, ix1, 0.065f, FH - 0.065f, fz0, step, 0.003f);
    bar(m, ix0 + 0.015f, ix1 - 0.015f, 0.065f, FH - 0.065f, fz0, fz1, 0.003f);
    swap(pvcB);

    // ---- Sashes A and B ----------------------------------------------------------
    Rect A{-1.047f, -0.337f, 0.053f, 1.447f}, B{-0.333f, 0.361f, 0.053f, 1.447f};
    {
        ModelCtx& mm = m;  // pvc and seam parts both go through m.b and are swapped out
        const float w = 0.050f, zb = -0.030f, zf = 0.038f, bead = 0.018f, zBead = 0.030f;
        for (Rect r : {A, B}) {
            bar(mm, r.x0, r.x0 + w, r.y0, r.y1, zb, zf, 0.004f);
            bar(mm, r.x1 - w, r.x1, r.y0, r.y1, zb, zf, 0.004f);
            bar(mm, r.x0 + w, r.x1 - w, r.y0, r.y0 + w, zb, zf, 0.004f);
            bar(mm, r.x0 + w, r.x1 - w, r.y1 - w, r.y1, zb, zf, 0.004f);
            bar(mm, r.x0 + w - 0.002f, r.x0 + w + bead, r.y0 + w - 0.002f, r.y1 - w + 0.002f, 0.0f, zBead, 0.0025f);
            bar(mm, r.x1 - w - bead, r.x1 - w + 0.002f, r.y0 + w - 0.002f, r.y1 - w + 0.002f, 0.0f, zBead, 0.0025f);
            bar(mm, r.x0 + w + bead - 0.002f, r.x1 - w - bead + 0.002f, r.y0 + w - 0.002f, r.y0 + w + bead, 0.0f, zBead, 0.0025f);
            bar(mm, r.x0 + w + bead - 0.002f, r.x1 - w - bead + 0.002f, r.y1 - w - bead, r.y1 - w + 0.002f, 0.0f, zBead, 0.0025f);
        }
        swap(pvcB);
        for (Rect r : {A, B}) mitres(mm, r.x0, r.x1, r.y0, r.y1, w, zf + 0.0003f);
        swap(seamB);
        // rubber gaskets in the gaps around the sashes
        gasketRect(mm, A.x0, A.x1, A.y0, A.y1);
        gasketRect(mm, B.x0, B.x1, B.y0, B.y1);
        swap(gasketB);
        // glass and spacer: pane edge 60 mm inside the sash edge, spacer 66..78 mm
        for (Rect r : {A, B}) {
            glassRect(mm, r.x0 + 0.060f, r.x1 - 0.060f, r.y0 + 0.060f, r.y1 - 0.060f);
            swap(glassB);
            spacerRect(mm, r.x0, r.x1, r.y0, r.y1, 0.066f, 0.012f);
            swap(spacerB);
        }
    }

    // ---- Fixed light C ------------------------------------------------------------
    {
        const float x0 = ix1, x1 = FX - fw, y0 = 0.065f, y1 = FH - fw;
        const float bead = 0.022f, zBead = 0.030f;
        bar(m, x0, x0 + bead, y0, y1, 0.0f, zBead, 0.003f);
        bar(m, x1 - bead, x1, y0, y1, 0.0f, zBead, 0.003f);
        bar(m, x0 + bead - 0.002f, x1 - bead + 0.002f, y0, y0 + bead, 0.0f, zBead, 0.003f);
        bar(m, x0 + bead - 0.002f, x1 - bead + 0.002f, y1 - bead, y1, 0.0f, zBead, 0.003f);
        swap(pvcB);
        glassRect(m, x0 + 0.014f, x1 - 0.014f, y0 + 0.014f, y1 - 0.014f);
        swap(glassB);
        spacerRect(m, x0, x1, y0, y1, 0.018f, 0.012f);
        swap(spacerB);
    }

    // ---- Hardware ------------------------------------------------------------------
    // Handles (lever pointing down) on the stiles at the centre seam; hinge covers.
    for (int k = 0; k < 2; ++k) {
        float cx = k ? -0.3085f : -0.3615f, cy = 0.76f;
        bar(m, cx - 0.0125f, cx + 0.0125f, cy - 0.075f, cy + 0.075f, 0.0375f, 0.0425f, 0.0035f);  // rosette plate
        // boss and neck
        MeshBuilder boss;
        boss.cylinder({0, 0, 0}, 0.0105f, 0.014f, 20);
        boss.transform(translate({cx, cy, 0.040f}) * rotX(90.0f));
        m.b.append(boss);
        bar(m, cx - 0.0075f, cx + 0.0075f, cy - 0.0075f, cy + 0.0075f, 0.045f, 0.056f, 0.003f);
        bar(m, cx - 0.0078f, cx + 0.0078f, cy - 0.125f, cy + 0.0075f, 0.050f, 0.062f, 0.0055f);  // lever
        m.b.sphere({cx, cy - 0.12f, 0.056f}, 0.0095f, 12, 8);
    }
    for (float y : {0.20f, 1.20f}) {
        bar(m, A.x0 - 0.008f, A.x0 + 0.026f, y - 0.040f, y + 0.040f, 0.030f, 0.0435f, 0.004f);
        bar(m, B.x1 - 0.026f, B.x1 + 0.008f, y - 0.040f, y + 0.040f, 0.030f, 0.0435f, 0.004f);
    }
    swap(handleB);

    // ---- Plaster return: concave arch in the upper right corner of the niche ------
    MeshBuilder plasterB;
    {
        const float R = 0.55f, cx = FX - R, cy = FH - R, zBack = 0.035f, zFront = 0.25f;
        // curved soffit (quarter cylinder along z)
        m.b.sheet(28, 6, [&](float s, float t) {
            float a = s * 1.5707963f;
            return vec3(cx + R * std::cos(a), cy + R * std::sin(a), lerpf(zBack, zFront, t));
        });
        // flat face in the wall plane between the arc and the square corner
        m.b.sheet(28, 3, [&](float s, float t) {
            float a = s * 1.5707963f;
            float k = R / std::fmax(std::cos(a), std::sin(a));
            vec3 p0(cx + R * std::cos(a), cy + R * std::sin(a), zFront);
            vec3 p1(cx + k * std::cos(a), cy + k * std::sin(a), zFront);
            return p0 + (p1 - p0) * t;
        });
        swap(plasterB);
    }

    // One draw per material.
    m.b = pvcB;      m.emit(pvcM);
    m.b = seamB;     m.emit(seamM);
    m.b = gasketB;   m.emit(gasketM);
    m.b = spacerB;   m.emit(spacerM);
    m.b = handleB;   m.emit(handleM);
    m.b = plasterB;  m.emit(plasterM, true);
    m.b = glassB;    m.emit(glassM, false, false, DrawKind::Glass);
}
