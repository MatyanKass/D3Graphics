// The water of the showcase, stepped by the caller or on a thread of its own.
//
// On its own thread the water goes in fixed steps of 1/60 s whatever the frame rate, and the picture never waits for it:
// a frame shows the water between the last two finished steps, one step and one frame behind the input. A step that is
// late holds the picture of the water for a frame, nothing else.
#pragma once

#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include "d3/physics/water.h"

namespace showcase {

class WaterRunner {
public:
    ~WaterRunner() { setThreaded(false); }
    void init(const d3::phys::WaterTankDesc& d);
    // Off (the default): advance() makes the step itself, the same input gives the same water.
    void setThreaded(bool on);
    bool threaded() const { return thread_.joinable(); }

    // Once per frame: gravity (effective, m/s^2) and yaw rate (rad/s) of the tray over the last dt seconds.
    void advance(float dt, d3::vec3 gravity, float yawRate);
    void poke(float x, float z, float radius, float depthChange);
    void reset();

    const d3::phys::WaterTankDesc& desc() const { return desc_; }
    // What to draw, as of the last advance().
    const std::vector<float>& depth() const { return shown_.depth; }
    const std::vector<d3::phys::Droplet>& droplets() const { return shown_.drops; }
    float volume() const { return shown_.volume; }      // m^3
    float maxSpeed() const { return shown_.maxSpeed; }  // m/s
    float stepMs() const { return shown_.ms; }          // CPU time of the last step
    // Column-wise maximum / mean of depth() along X.
    void profileX(std::vector<float>& maxOut, std::vector<float>& meanOut) const;

private:
    struct State {
        std::vector<float> depth;
        std::vector<d3::phys::Droplet> drops;
        double time = 0;
        float volume = 0, maxSpeed = 0, ms = 0;
    };
    struct Order { bool reset; float x, z, radius, depthChange; };
    void obey(const Order& o);
    void order(const Order& o);
    void take(State& s, double time, float ms) const;
    void run();

    d3::phys::WaterTankDesc desc_;
    d3::phys::WaterTank tank_;  // of the thread while there is one
    State shown_;

    std::thread thread_;
    std::mutex lock_;  // guards what follows
    std::condition_variable wake_;
    bool stop_ = false;
    std::vector<Order> orders_;
    State before_, last_;  // the last two finished steps
    d3::vec3 pull_{0, 0, 0};  // sums over the frames since the last step, times their dt
    float turn_ = 0, span_ = 0;
    double now_ = 0;  // time of the picture: the water goes up to it
};

}  // namespace showcase
