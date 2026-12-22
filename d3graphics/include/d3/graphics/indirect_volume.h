// A source of indirect light for the renderer: nested boxes of cells with the light on the six sides of each
// cell. The renderer knows only this interface; flux_volume.h has the implementation on D3 Physics' Flux.
#pragma once

#include <cstdint>

#include "d3/core/math.h"

namespace d3::gfx {

// What shines, in the renderer's units. The renderer keeps the direct light of the sun and the lamp (its shadow maps
// are finer); the volume holds what surfaces and the sky send.
struct IndirectLights {
    vec3 camera;
    vec3 toSun{0, 1, 0};
    vec3 sunLux;                          // on a surface facing the sun, per channel; 0: below the horizon
    vec3 skyZenith, skyHorizon, skyGround;  // cd/m^2
    bool lampOn = false;
    vec3 lampPos;
    vec3 lampCandela;                     // along the axis (down)
    bool lampDisk = true;                 // Lambertian disk facing down; false: a sphere
};

class IndirectVolume {
public:
    // One 3D texture, RGB9_E5, width 3 * cells, height 2 * cells, depth cells * (levels + 1). Side s of a cell
    // (0 +x, 1 -x, 2 +y, 3 -y, 4 +z, 5 -z) is in x block s / 2, y block s & 1, level l in slices from l * cells.
    // A texel is the irradiance on a surface facing that side, W/m^2 per channel; times luxPerUnit gives lux.
    // The last `cells` slices say what stands between neighbouring cells, level l in x block l % 3, y block l / 3. Per axis
    // (r x, g y, b z) 16 times the texel is a + 22 b: a on the way from the cell's centre to the next one on the + side, b
    // on the - side. 21: nothing; 0..20: a surface after that many twentieths of the way.
    struct Info {
        int cells = 0, levels = 0;        // levels: 1..5, each coarser than the one before
        struct Level { vec3 corner; float cell = 1; } level[5];  // world space, m
        float luxPerUnit = 683.0f;
    };
    virtual ~IndirectVolume() = default;
    // Once per frame, bounded work.
    virtual void update(const IndirectLights& l) = 0;
    virtual Info info() const = 0;
    virtual uint32_t version(int level) const = 0;               // changes with new data
    virtual void fill(int level, uint32_t* wholeTexture) const = 0;  // writes the slices of one level and its block of the last ones
    virtual vec3 meanAt(vec3 p) const = 0;                        // lux, mean over the six sides
};

}  // namespace d3::gfx
