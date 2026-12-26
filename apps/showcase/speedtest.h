// The speed test of the showcase: the same short camera path with every preset and with one thing off at a time, all in one
// table that fits a screenshot. What a phone really spends can only be measured on the phone.
//
// At full load: nearly all frames are drawn into an image that is not presented, so nothing waits for the display. Under
// its pace a phone lowers the clocks until the frame is only just ready in time, and neither the reserve nor the price of a
// pass can be read from the times. One case at the end is shown as usual.
#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "d3/graphics/renderer.h"

namespace showcase {

// What the platform code knows and the app does not. Times are of the last frame, in ms.
struct PlatformInfo {
    float gpuWaitMs = 0;      // waiting until the card is done with an earlier frame
    float imageWaitMs = 0;    // waiting for a free image of the screen
    float submitMs = 0;       // handing the frame over
    float refreshHz = 0;      // of the display, 0: unknown
    int thermal = -1;         // Android's thermal status 0 (cool) .. 6, -1: unknown
    unsigned rebuilds = 0;    // how often the swapchain was made anew
};

// Everything about one frame, in ms.
struct FrameTimes {
    float frame = 0, gpu = 0, cpu = 0, water = 0, record = 0, ui = 0;  // cpu: of the drawing thread, without its waits
    PlatformInfo platform;
    float pass[d3::gfx::kGpuPasses] = {};
};

struct SpeedCase {
    const char* en;
    const char* ru;
    int preset;
    void (*change)(d3::gfx::RenderSettings&);  // null: the preset as it is
    bool ui = true;
    bool fullLoad = true;
    enum Need { Nothing, Rays, Half } need = Nothing;  // left out where the device cannot do it
};

class SpeedTest {
public:
    // framesPerCase 0: by time, about a minute in all.
    void start(bool rayTracing, bool half, int framesPerCase, unsigned rebuilds);
    void stop() { running_ = false; }
    bool running() const { return running_; }
    const SpeedCase& current() const { return cases_[at_]; }
    bool fullLoad() const { return running_ && cases_[at_].fullLoad; }
    size_t caseIndex() const { return at_; }
    size_t caseCount() const { return cases_.size(); }
    float path() const;               // place on the camera path, 0..1 while measuring, below 0 while warming up
    void restartCase();
    // After every frame. True when the next case begins (or the test has ended: running() is false then).
    bool add(const FrameTimes& t, uint32_t renderW, uint32_t renderH);

    // Table: first the cases, then the passes of the presets. Row 0 of each is the heading.
    using Rows = std::vector<std::vector<std::string>>;
    Rows caseRows(bool ru) const;
    Rows passRows(bool ru) const;
    std::string halfSummary() const;  // what 16 bit arithmetic does to its passes
    std::string summary() const;  // the case that was shown, and how much slower the last one is than the same at the start
    std::vector<std::string> detailLines() const;  // for the log: also the waits apart and the passes of every case
    unsigned rebuilds(unsigned now) const { return now - rebuildsBefore_; }

private:
    struct Result {
        int frames = 0;
        float fps = 0, frame = 0, worst = 0, gpu = 0, gpuMean = 0, cpu = 0, water = 0, record = 0, ui = 0, gpuWait = 0, imageWait = 0, submit = 0, mhz = 0;
        float pass[d3::gfx::kGpuPasses] = {};
        uint32_t w = 0, h = 0;
    };
    std::vector<SpeedCase> cases_;
    std::vector<Result> results_;
    std::vector<FrameTimes> frames_;
    std::vector<float> mhz_;
    size_t at_ = 0;
    int warmed_ = 0, framesPerCase_ = 0;
    unsigned rebuildsBefore_ = 0;
    bool running_ = false;
    std::chrono::steady_clock::time_point caseStart_, measureStart_;
};

}  // namespace showcase
