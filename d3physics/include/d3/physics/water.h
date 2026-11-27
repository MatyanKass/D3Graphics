// D3Physics: water in an open rectangular container (tray, tank, pan).
//
// Model: the shallow-water (Saint-Venant) equations on a staggered grid, solved in the
// container's own frame. The container may be tilted, shaken, swung or thrown: all of
// that enters as one vector, the effective gravity felt inside the container
// (gravity minus the container's own acceleration, i.e. minus what an accelerometer
// fixed to it reads). Mass is conserved exactly (flux form with a positivity limiter),
// dry patches of the bottom are handled, waves reflect off the walls.
//
// On top of the long waves a second, cheap layer carries short ripples (the dispersive
// capillary-gravity waves the shallow-water equations cannot represent); it is excited
// by steep fronts and by jolts, and only changes what is displayed, never the volume.
//
// Units: metres, seconds, m/s^2. Container frame: +X and +Z along the bottom, +Y up
// (out of the open top). Cell (i, j) is at x = (i + 0.5) * dx - sizeX / 2, likewise z.
#pragma once

#include <cstdint>
#include <vector>

#include "d3/core/math.h"

namespace d3::phys {

struct WaterTankDesc {
    float sizeX = 0.36f, sizeZ = 0.17f;  // inner size of the bottom, m
    int nx = 128, nz = 60;               // cells
    float restDepth = 0.045f;            // m of water when level
    float wallHeight = 0.09f;            // m; the displayed surface never climbs above it
};

// A drop of water in flight (container frame).
struct Droplet {
    vec3 p, v;
    float r = 0.002f;   // m
    float life = 0;     // s since it left the surface
};

class WaterTank {
public:
    static constexpr size_t kMaxDroplets = 3000;
    const std::vector<Droplet>& droplets() const { return drops_; }
    void init(const WaterTankDesc& d);
    void reset();

    // Advances by dt (sub-stepped internally to stay stable).
    //   gravity: effective gravity in the container frame; at rest (0, -9.81, 0).
    //   yawRate: angular velocity of the container about its +Y axis, rad/s.
    void step(float dt, vec3 gravity, float yawRate = 0.0f);

    // Pushes water down in a disc (a finger tap, a dropped object); volume is kept.
    void poke(float x, float z, float radius, float depthChange);

    const WaterTankDesc& desc() const { return d_; }
    // Displayed water depth above the bottom per cell, nx * nz, row-major in z
    // (index = j * nx + i). Long waves + ripples, clamped to [0, wallHeight].
    const std::vector<float>& depth() const { return shown_; }
    // Column-wise maximum / mean of the displayed depth along X (side-view profile).
    void profileX(std::vector<float>& maxOut, std::vector<float>& meanOut) const;

    float volume() const;         // m^3: height field + droplets in flight (ripples carry none)
    float kineticEnergy() const;  // J per kg/m^3 of density, for tests and tuning
    float maxSpeed() const { return maxSpeed_; }

private:
    WaterTankDesc d_;
    float dx_ = 0, dz_ = 0;
    std::vector<float> h_, u_, w_;       // depth (cells), x-velocity (nx+1 faces), z-velocity (nz+1 faces)
    std::vector<float> fx_, fz_, un_, wn_;
    std::vector<float> r_, rv_, dh_;     // ripple height, its rate, last dh/dt
    std::vector<float> shown_;
    vec3 prevG_{0, -9.81f, 0};
    float prevYaw_ = 0;
    bool first_ = true;
    float maxSpeed_ = 0;
    Rng rng_{20261127};
    float time_ = 0;

    std::vector<Droplet> drops_;
    void spray(float dt, vec3 gravity);
    void emit(int i, int j, float volume, vec3 vel);
    float takeWater(int i, int j, float want);
    void substep(float dt, float g, float ax, float az, float yawRate, float yawAccel);
    void rippleStep(float dt, float jolt);
    void publish();
    float& H(int i, int j) { return h_[size_t(j) * d_.nx + i]; }
    float& U(int i, int j) { return u_[size_t(j) * (d_.nx + 1) + i]; }
    float& W(int i, int j) { return w_[size_t(j) * d_.nx + i]; }
};

}  // namespace d3::phys
