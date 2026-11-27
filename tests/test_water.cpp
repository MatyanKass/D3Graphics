// D3Physics water tank: conservation, rest, hydrostatic tilt, robustness.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>

#include "d3/physics/water.h"

using namespace d3;
using namespace d3::phys;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main() {
    WaterTankDesc d;
    // 1. Rest stays at rest.
    {
        WaterTank t; t.init(d);
        float v0 = t.volume();
        for (int i = 0; i < 300; ++i) t.step(1 / 60.0f, vec3(0, -9.81f, 0));
        CHECK(std::fabs(t.volume() - v0) < 1e-7f, "volume drift at rest");
        CHECK(t.kineticEnergy() < 1e-12f, "motion at rest: %g", t.kineticEnergy());
    }
    // 2. Constant tilt settles to the hydrostatic slope dh/dx = ax / g.
    {
        WaterTank t; t.init(d);
        float v0 = t.volume();
        vec3 g(1.0f, -9.76f, 0.0f);
        for (int i = 0; i < 60 * 40; ++i) t.step(1 / 60.0f, g);
        const auto& h = t.depth();
        int j = d.nz / 2;
        float slope = (h[size_t(j) * d.nx + d.nx - 10] - h[size_t(j) * d.nx + 10]) / ((d.nx - 20) * d.sizeX / d.nx);
        CHECK(std::fabs(slope - 1.0f / 9.76f) < 0.01f, "hydrostatic slope %g, expected %g", slope, 1.0f / 9.76f);
        CHECK(std::fabs(t.volume() - v0) / v0 < 1e-4f, "volume changed by %g", (t.volume() - v0) / v0);
    }
    // 3. Violent shaking, free fall, slamming: finite, non-negative, volume kept.
    {
        WaterTank t; t.init(d);
        float v0 = t.volume();
        Rng r(7);
        bool ok = true;
        for (int i = 0; i < 60 * 30; ++i) {
            vec3 g(r.range(-30, 30), r.range(-45, 5), r.range(-30, 30));
            if (i % 200 < 30) g = vec3(0, 0, 0);
            t.step(1 / 60.0f, g, r.range(-10, 10));
            if (i % 97 == 0) t.poke(r.range(-0.1f, 0.1f), r.range(-0.05f, 0.05f), 0.03f, 0.02f);
        }
        for (float h : t.depth()) if (!(h >= 0.0f && h <= d.wallHeight + 1e-6f)) ok = false;
        CHECK(ok, "depth out of range after shaking");
        CHECK(std::isfinite(t.kineticEnergy()), "energy not finite");
        CHECK(std::fabs(t.volume() - v0) / v0 < 1e-3f, "volume changed by %g under shaking", (t.volume() - v0) / v0);
        // and it calms down again
        for (int i = 0; i < 60 * 30; ++i) t.step(1 / 60.0f, vec3(0, -9.81f, 0));
        CHECK(t.kineticEnergy() < 1e-7f, "does not settle: %g", t.kineticEnergy());
    }
    // 4. Sloshing period of the first mode: T = 2L / sqrt(g h) for shallow water.
    {
        WaterTank t; t.init(d);
        for (int i = 0; i < 30; ++i) t.step(1 / 240.0f, vec3(0.8f, -9.81f, 0));
        float prev = 0; int crossings = 0; float tFirst = 0, tLast = 0;
        for (int i = 0; i < 240 * 6; ++i) {
            t.step(1 / 240.0f, vec3(0, -9.81f, 0));
            float e = t.depth()[size_t(d.nz / 2) * d.nx + 2] - d.restDepth;
            if (i > 0 && prev < 0 && e >= 0) { if (!crossings) tFirst = i / 240.0f; tLast = i / 240.0f; ++crossings; }
            prev = e;
        }
        float T = crossings > 1 ? (tLast - tFirst) / float(crossings - 1) : 0;
        float expect = 2 * d.sizeX / std::sqrt(9.81f * d.restDepth);
        CHECK(std::fabs(T - expect) / expect < 0.12f, "slosh period %g s, expected about %g s", T, expect);
    }
    // 5. A hard tilt dries half the bottom; back on the level the water must spread evenly again.
    {
        WaterTank t; t.init(d);
        for (int i = 0; i < 60 * 4; ++i) t.step(1 / 60.0f, vec3(7.0f, -7.0f, 0));
        for (int i = 0; i < 60 * 40; ++i) t.step(1 / 60.0f, vec3(0, -9.81f, 0));
        float lo = 1, hi = 0;
        for (float h : t.depth()) { lo = std::fmin(lo, h); hi = std::fmax(hi, h); }
        CHECK(hi - lo < 0.002f, "water stays uneven on the level: %g..%g m", lo, hi);
    }
    // 6. Toss: gravity reversed for a moment throws the water up as droplets, all of it comes back.
    {
        WaterTank t; t.init(d);
        float v0 = t.volume();
        size_t most = 0;
        for (int i = 0; i < 20; ++i) { t.step(1 / 60.0f, vec3(0, 12.0f, 0)); most = std::max(most, t.droplets().size()); }
        CHECK(most > 200, "only %zu droplets on a toss", most);
        CHECK(std::fabs(t.volume() - v0) / v0 < 1e-3f, "volume changed by %g with droplets in flight", (t.volume() - v0) / v0);
        for (int i = 0; i < 60 * 20; ++i) t.step(1 / 60.0f, vec3(0, -9.81f, 0));
        CHECK(t.droplets().empty(), "%zu droplets never landed", t.droplets().size());
        CHECK(std::fabs(t.volume() - v0) / v0 < 1e-3f, "volume changed by %g after landing", (t.volume() - v0) / v0);
    }
    std::printf(fails ? "water: %d FAILED\n" : "water: all passed\n", fails);
    return fails ? 1 : 0;
}
