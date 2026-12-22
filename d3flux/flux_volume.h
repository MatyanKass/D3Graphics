// Indirect light from D3 Physics' Flux (no ray tracing, runs on the CPU). Built only with -DD3_FLUX_DIR=<D3Physics folder>.
#pragma once

#include <memory>

#include "d3/graphics/indirect_volume.h"
#include "d3/graphics/scene.h"

namespace d3::gfx {

struct FluxOptions {
    int cells = 64;          // per side and level: 32 (phones) or 64
    float cellSize = 0.125f; // m, the finest level; each further level is twice as coarse
    int levels = 3;
    int budget = 700;        // work per frame, about 2 us per unit on one 2 GHz core
    int settleCycles = 16;   // finished at the first frame, so that nothing fades in and walls are even; 0: none
    int threads = 1;
};
struct FluxVolumeStats {
    int meshes = 0, triangles = 0, materials = 0, skipped = 0;  // skipped: too small for a cell
    float settleMs = 0, updateMs = 0;
    size_t bytes = 0;
};
class FluxVolume : public IndirectVolume {
public:
    virtual FluxVolumeStats stats() const = 0;
};
// `scene` must outlive the volume. Draws that are moved, added or removed, and materials that are added, are taken over at the
// next update; a change inside a material that was there before is not.
std::unique_ptr<FluxVolume> makeFluxVolume(const Scene& scene, const FluxOptions& options);

}  // namespace d3::gfx
