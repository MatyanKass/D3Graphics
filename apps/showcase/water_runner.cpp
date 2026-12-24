#include "water_runner.h"

#include <algorithm>
#include <chrono>

using namespace d3;

namespace showcase {

namespace {
constexpr double kStep = 1.0 / 60.0;  // s
constexpr double kMostBehind = 4;     // steps; further behind the water skips the time instead of running after it
}

void WaterRunner::init(const phys::WaterTankDesc& d) {
    const bool was = threaded();
    setThreaded(false);
    desc_ = d;
    tank_.init(d);
    take(shown_, 0, 0);
    setThreaded(was);
}

void WaterRunner::setThreaded(bool on) {
    if (on == threaded()) return;
    if (on) {
        stop_ = false;
        orders_.clear();
        now_ = 0;
        pull_ = vec3(0, 0, 0);
        turn_ = span_ = 0;
        take(last_, 0, 0);
        before_ = last_;
        thread_ = std::thread([this] { run(); });
    } else {
        {
            std::lock_guard<std::mutex> g(lock_);
            stop_ = true;
        }
        wake_.notify_one();
        thread_.join();
        for (const Order& o : orders_) obey(o);
        orders_.clear();
    }
}

void WaterRunner::take(State& s, double time, float ms) const {
    s.depth = tank_.depth();
    s.drops = tank_.droplets();
    s.time = time;
    s.volume = tank_.volume();
    s.maxSpeed = tank_.maxSpeed();
    s.ms = ms;
}

void WaterRunner::obey(const Order& o) {
    if (o.reset) tank_.reset();
    else tank_.poke(o.x, o.z, o.radius, o.depthChange);
}

void WaterRunner::order(const Order& o) {
    if (!threaded()) { obey(o); return; }
    std::lock_guard<std::mutex> g(lock_);
    orders_.push_back(o);  // done before the next step
}

void WaterRunner::poke(float x, float z, float radius, float depthChange) { order({false, x, z, radius, depthChange}); }
void WaterRunner::reset() { order({true, 0, 0, 0, 0}); }

void WaterRunner::advance(float dt, vec3 gravity, float yawRate) {
    using Clock = std::chrono::steady_clock;
    if (!threaded()) {
        const Clock::time_point t = Clock::now();
        tank_.step(dt, gravity, yawRate);
        take(shown_, 0, std::chrono::duration<float, std::milli>(Clock::now() - t).count());
        return;
    }
    {
        std::lock_guard<std::mutex> g(lock_);
        // The steps up to the time of the last frame are asked for since then. One step before it lies between the last two.
        const double at = std::clamp(now_ - kStep, before_.time, last_.time);
        const float k = last_.time > before_.time ? float((at - before_.time) / (last_.time - before_.time)) : 1.0f;
        const float back = float(last_.time - at);
        const float* a = before_.depth.data();
        const float* b = last_.depth.data();
        float* out = shown_.depth.data();
        for (size_t i = 0, n = shown_.depth.size(); i < n; ++i) out[i] = a[i] + (b[i] - a[i]) * k;
        shown_.drops.clear();
        for (phys::Droplet d : last_.drops) {
            if (d.life < back) continue;  // not yet thrown
            d.p = d.p - d.v * back;
            shown_.drops.push_back(d);
        }
        shown_.volume = last_.volume;
        shown_.maxSpeed = last_.maxSpeed;
        shown_.ms = last_.ms;
        now_ += dt;
        pull_ += gravity * dt;
        turn_ += yawRate * dt;
        span_ += dt;
    }
    wake_.notify_one();
}

void WaterRunner::run() {
    using Clock = std::chrono::steady_clock;
    State next;
    std::vector<Order> todo;
    vec3 gravity(0, -9.81f, 0);
    float yaw = 0;
    double time = 0;
    for (;;) {
        {
            std::unique_lock<std::mutex> g(lock_);
            wake_.wait(g, [&] { return stop_ || time + kStep <= now_; });
            if (stop_) return;
            todo.swap(orders_);
            if (span_ > 0) {
                gravity = pull_ * (1.0f / span_);
                yaw = turn_ / span_;
                pull_ = vec3(0, 0, 0);
                turn_ = span_ = 0;
            }
            time = std::max(time + kStep, now_ - kMostBehind * kStep);
        }
        for (const Order& o : todo) obey(o);
        todo.clear();
        const Clock::time_point t = Clock::now();
        tank_.step(float(kStep), gravity, yaw);
        take(next, time, std::chrono::duration<float, std::milli>(Clock::now() - t).count());
        std::lock_guard<std::mutex> g(lock_);
        std::swap(before_, last_);
        std::swap(last_, next);
    }
}

void WaterRunner::profileX(std::vector<float>& maxOut, std::vector<float>& meanOut) const {
    maxOut.assign(size_t(desc_.nx), 0.0f);
    meanOut.assign(size_t(desc_.nx), 0.0f);
    for (int j = 0; j < desc_.nz; ++j)
        for (int i = 0; i < desc_.nx; ++i) {
            const float v = shown_.depth[size_t(j) * size_t(desc_.nx) + size_t(i)];
            maxOut[size_t(i)] = std::max(maxOut[size_t(i)], v);
            meanOut[size_t(i)] += v / float(desc_.nz);
        }
}

}  // namespace showcase
