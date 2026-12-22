// The wall between the two repositories: plain numbers only. Both have a namespace d3 and headers d3/core/*.h, so no
// file sees both. flux_bridge.cpp and the D3 Physics sources are compiled with `d3` renamed (see CMakeLists.txt).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace fluxbridge {

struct Surface {
    float albedo[3];
    float exitance[3];   // W/m^2 that it shines by itself
    float through;       // > 0: lets this share of light pass straight
    bool solid;          // clear only: a pane 5 mm thick (addPane), not a mesh of one skin
};
struct Lights {
    float eye[3];
    float sunDir[3];     // where the light goes
    float sun[3];        // W/m^2
    float zenith[3], horizon[3], ground[3];  // W/m^2/sr
    bool lampOn, lampDown;
    float lampPos[3], lamp[3];               // W/sr
};
struct Layout { int cells, levels; struct { float corner[3]; float cell; } level[5]; };

class Bridge {
public:
    Bridge(int cells, float cellSize, int levels, int budget, int threads);
    ~Bridge();
    void setSurface(int index, const Surface& s);  // 1..255
    int addMesh(const float* xyz, int vertices, const uint32_t* indices, int triangles, int surface);  // world space; -1: nothing left of it
    void addPane(const float centre[3], const float half[3], int surface);  // a fixed box
    void removeMesh(int id);
    void update(const Lights& l, int settleCycles);
    Layout layout() const;
    uint32_t version(int level) const;
    void fill(int level, uint32_t* out) const;
    void mean(const float p[3], float out[3]) const;
    size_t bytes() const;

private:
    struct Data;
    std::unique_ptr<Data> d_;
};

}  // namespace fluxbridge
