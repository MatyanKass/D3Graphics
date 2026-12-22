// Glass tray with water: inner 0.36 x 0.17 m, 0.09 m high, 5 mm float glass glued with
// clear silicone (the beads in the corners and along the bottom are what you actually
// see of the joints). The water itself is a height field simulated by D3Physics; this
// model only registers the body and its container.
#include "model.h"

namespace {
using namespace showcase;
constexpr float IX = 0.36f, IZ = 0.17f, WH = 0.09f, G = 0.005f;
}

D3_MODEL(water_tank, "Glass tray of water (D3Physics height-field water)", IX + 2 * G, WH + G, IZ + 2 * G) {
    using namespace showcase;
    Material glass;
    glass.name = "water_tank/glass";
    glass.albedo = vec3(1.0f);
    glass.roughness = 0.0f;
    glass.ior = 1.52f;  // thick shell: inner + outer faces form a closed solid per pane
    glass.thinGlass = false;
    uint32_t glassM = m.material(glass);
    Material sil;
    sil.name = "water_tank/silicone";
    sil.albedo = srgb(226, 230, 228);
    sil.roughness = 0.35f;
    uint32_t silM = m.material(sil);
    Material edge;  // cut glass edges: the green of the glass body shows in them
    edge.name = "water_tank/glass-edge";
    edge.albedo = srgb(150, 186, 172);
    edge.roughness = 0.28f;
    uint32_t edgeM = m.material(edge);
    Material pad;
    pad.name = "water_tank/pad";
    pad.albedo = srgb(226, 226, 220);
    pad.roughness = 0.7f;
    uint32_t padM = m.material(pad);

    const float hx = IX / 2, hz = IZ / 2, ox = hx + G, oz = hz + G, top = G + WH;
    // Inner faces and the bottom: ordinary glass, drawn before the water (seen through it)
    m.b.quad({-hx, G, -hz}, {0, 0, IZ}, {IX, 0, 0});                      // bottom, facing up
    m.b.quad({-hx, G, -hz}, {IX, 0, 0}, {0, WH, 0});                      // -Z wall, facing +Z
    m.b.quad({hx, G, hz}, {-IX, 0, 0}, {0, WH, 0});                       // +Z wall, facing -Z
    m.b.quad({-hx, G, hz}, {0, 0, -IZ}, {0, WH, 0});                      // -X wall, facing +X
    m.b.quad({hx, G, -hz}, {0, 0, IZ}, {0, WH, 0});                       // +X wall, facing -X
    m.emit(glassM, true, false, DrawKind::Glass);
    // Outer shell: drawn after the water
    m.b.quad({ox, 0, -oz}, {-2 * ox, 0, 0}, {0, top, 0});                 // -Z outside
    m.b.quad({-ox, 0, oz}, {2 * ox, 0, 0}, {0, top, 0});                  // +Z outside
    m.b.quad({-ox, 0, -oz}, {0, 0, 2 * oz}, {0, top, 0});                 // -X outside
    m.b.quad({ox, 0, oz}, {0, 0, -2 * oz}, {0, top, 0});                  // +X outside
    m.b.quad({-ox, 0, -oz}, {2 * ox, 0, 0}, {0, 0, 2 * oz});              // underside, facing -Y (closes the shell)
    m.emit(glassM, false, false, DrawKind::GlassOuter);
    // Polished top edges of the four panes (thin, greenish)
    const float e = 0.0003f;
    m.b.box({-ox, top - e, -oz}, {ox, top, -hz});
    m.b.box({-ox, top - e, hz}, {ox, top, oz});
    m.b.box({-ox, top - e, -hz}, {-hx, top, hz});
    m.b.box({hx, top - e, -hz}, {ox, top, hz});
    m.emit(edgeM, false, false);
    // Silicone: corner beads inside, a bead along the bottom joint
    const float sb = 0.0022f;
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        m.b.extrude({{sx * hx, sz * hz}, {sx * (hx - sb), sz * hz}, {sx * hx, sz * (hz - sb)}}, G, top - 0.002f);
        m.emit(silM, false, false);
    }
    for (int k = 0; k < 2; ++k) {
        float sz = k ? 1.0f : -1.0f, sx = sz;
        m.b.sheet(1, 1, [&](float s, float t) { return vec3(-hx + s * IX, G + (1 - t) * sb * 0.8f, sz * (hz - t * sb * 0.8f)); });
        m.emit(silM, true, false);
        m.b.sheet(1, 1, [&](float s, float t) { return vec3(sx * (hx - t * sb * 0.8f), G + (1 - t) * sb * 0.8f, -hz + s * IZ); });
        m.emit(silM, true, false);
    }
    // Four small felt pads under the corners
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        m.b.cylinder({sx * (ox - 0.02f), -0.0015f, sz * (oz - 0.02f)}, 0.008f, 0.0015f, 16);
        m.emit(padM, false, true);
    }
    // The water body: bottom of the water = top of the bottom pane
    d3::gfx::WaterBody wb;
    wb.placement = m.placement * d3::translate({0, G, 0});
    wb.sizeX = IX;
    wb.sizeZ = IZ;
    wb.nx = 128;
    wb.nz = 60;
    wb.restDepth = 0.055f;
    wb.absorption = vec3(3.2f, 0.7f, 0.35f);  // a touch stronger than pure water so the body reads
    m.scene.waters.push_back(wb);
}
