// D3Graphics showcase: the room scene, a free camera with touch controls and the
// settings panel. Platform code (Android / desktop) feeds input and outputs.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "d3/graphics/renderer.h"
#include "d3/graphics/swapchain.h"
#include "speedtest.h"
#include "water_runner.h"
#ifdef D3_HAVE_FLUX
#include "flux_volume.h"
#endif

struct ImDrawData;

namespace showcase {

void buildVoid(d3::gfx::Scene& sc);
void buildModelStudio(d3::gfx::Scene& sc, const std::string& model);

enum class Lang { En = 0, Ru = 1 };

struct Touch {
    int id = -1;
    float x = 0, y = 0;        // current
    float sx = 0, sy = 0;      // start
    int role = 0;              // 0 none, 1 stick, 2 look, 3 ui
};

class App {
public:
    // fontPath may be null (ImGui default font, Latin only).
    bool init(d3::gfx::Context& ctx, VkFormat outFormat, VkImageLayout outLayout, float uiScale,
              const char* fontPath, uint32_t outputImageCount);
    void shutdown();

    // physW/physH: output image size; transform 0..3 (rotation applied for pre-rotation).
    void setOutputs(const std::vector<VkImageView>& views, uint32_t physW, uint32_t physH, int transform, int hidden = -1);
    void frame(VkCommandBuffer cmd, uint32_t frameSlot, uint32_t outputIndex, float dt);
    // The same with a swapchain: call showOn() after every create(), then drawTo() for each frame. That takes an image, draws
    // and presents, and draws frames that nobody sees when the speed of the device is measured. False: make a new swapchain.
    void showOn(const d3::gfx::Swapchain& sc);
    bool drawTo(d3::gfx::Swapchain& sc, float dt);
    void setWaterThread(bool on) { water_.setThreaded(on); }  // off: every frame steps the water itself, always the same way

    // Input in logical (upright) pixels.
    void touchDown(int id, float x, float y);
    void touchMove(int id, float x, float y);
    void touchUp(int id);
    void mouseLook(float dx, float dy);
    void setKeyMove(float forward, float right, float up) { keyMove_ = {right, up, forward}; }
    void mouseWheel(float d);
    const d3::gfx::FrameStats& stats() const { return renderer_.stats(); }
    void setPreset(int p) { applyPreset(p); }
    void setAdaptive(bool on) { adaptive_ = on; if (!on) applyAdaptLevel(0); }

    // Device motion (phone sensors), in the screen frame: +X right, +Y up on the screen,
    // +Z out of the screen towards the viewer.
    //   gravity: effective gravity felt by the device = minus the accelerometer reading
    //            (lying flat, screen up: (0, 0, -9.81)); m/s^2.
    //   yawRate: angular velocity about +Z, rad/s (gyroscope).
    void setDeviceMotion(d3::vec3 gravity, float yawRate) { devGravity_ = gravity; devYawRate_ = yawRate; haveSensors_ = true; }
    // Top-down "the phone is the tray" mode.
    void setGyroMode(bool on);
    bool gyroMode() const { return gyroMode_; }
    // A sideways shove of the tray (m/s^2, tray frame) that fades in a fraction of a second.
    void kick(d3::vec3 a) { kick_ = a; }
    void splash();
    // Runs the speed test and then puts everything back as it was. framesPerCase 0: by time, about a minute.
    void startSpeedTest(int framesPerCase = 0);
    bool speedTestRunning() const { return test_.running(); }
    VkCommandBuffer outputCmd = VK_NULL_HANDLE;  // see Renderer::setOutputCommands; set before every frame, or never
    PlatformInfo platform;  // refreshHz and thermal come from the platform code, the rest from drawTo()
    std::vector<float> displayRates;  // Hz, what the display can do; empty: unknown, then none is asked for
    float wantedHz() const { return displayRates.empty() ? 0.0f : float(frameRate()); }  // the platform asks the display for it

    d3::gfx::Camera camera;
    d3::gfx::RenderSettings settings;
    bool settingsOpen = false;
    bool hideUi = false;    // clean pictures
    int fluxCells = 0;      // set before init: cells per level of the indirect light, 0 = by device
    Lang lang = Lang::En;
    std::string gpuName;
    std::string modelOnly;  // set before init(): show one model in the studio instead of the room
    void resetHistory() { renderer_.resetHistory(); }
    d3::gfx::Renderer& renderer() { return renderer_; }  // for the measuring tools of the desktop program
    d3::gfx::Scene& scene() { return scene_; }
    bool rtAvailable() const { return renderer_.rtAvailable(); }
    std::string fluxInfo() const;   // one line about the indirect light, empty without Flux
    const char* rtBackendName() const { return renderer_.rtBackendName(); }

private:
    d3::gfx::Context* ctx_ = nullptr;
    d3::gfx::Scene scene_;
    d3::gfx::Renderer renderer_;
#ifdef D3_HAVE_FLUX
    std::unique_ptr<d3::gfx::FluxVolume> flux_;
#endif
    uint32_t logicalW_ = 0, logicalH_ = 0, physW_ = 0, physH_ = 0;
    int transform_ = 0;
    float uiScale_ = 1.0f;
    bool imguiReady_ = false;

    struct Btn { float x, y, w, h; };
    std::vector<Touch> touches_;
    d3::vec3 keyMove_{0, 0, 0};
    // Stick state
    float stickX_ = 0, stickY_ = 0;   // -1..1
    int speedIndex_ = 4;              // into kSpeeds (x1)
    int timeSpeedIndex_ = 0;
    float fpsSmoothed_ = 0, frameMs_ = 0;
    int qualityPreset_ = 2;
    bool presetSized_ = false;
    float settingsRect_[4] = {0, 0, 0, 0};

    // Layout (logical px), recomputed each frame
    float stickCx_ = 0, stickCy_ = 0, stickR_ = 0;
    float gearX_ = 0, gearY_ = 0, gearR_ = 0;
    std::vector<Btn> speedBtns_;

    // Water
    WaterRunner water_;
    bool hasWater_ = false;
    bool gyroMode_ = false;
    bool haveSensors_ = false;
    d3::vec3 devGravity_{0, 0, -9.81f};
    float devYawRate_ = 0;
    d3::vec3 kick_{0, 0, 0};
    float simTime_ = 0, idleTimer_ = 2.0f;
    float sensitivity_ = 1.0f;
    float viewTilt_ = 28.0f;   // gyro mode: degrees off the vertical, so the depth of the water reads
    float tint_ = 1.0f;
    d3::vec3 baseAbsorption_{0, 0, 0};
    std::vector<float> dropBuf_;
    float pokeCooldown_ = 0;
    d3::gfx::Camera freeCamera_;
    d3::vec3 tankCenter_{0, 0, 0};   // world, centre of the tray bottom
    float tankViewHalfH_ = 0.1f;     // half of the visible height at the bottom plane in gyro mode
    std::vector<float> profMax_, profMean_;
    Btn gyroBtn_{}, splashBtn_{}, resetBtn_{};
    // Speed test
    struct Kept {  // what the test changes and gives back
        d3::gfx::RenderSettings settings, adaptBase;
        d3::gfx::Camera camera, freeCamera;
        int preset, adaptLevel, timeSpeed;
        bool adaptive, gyro, settingsOpen, hideUi;
    } kept_{};
    SpeedTest test_;
    bool keptWait_ = false;
    bool testShown_ = false;
    bool testNext_ = false;  // the case is measured: go on at the start of the next frame
    int testThermal_ = -1;
    Btn testBtn_{}, testCloseBtn_{};
    std::vector<std::string> testHead_;
    std::chrono::steady_clock::time_point lastFrame_{};
    bool hasDisplay_ = false;  // drawTo() is in use: frames can be hidden
    std::chrono::steady_clock::time_point lastShown_{}, nextStart_{};
    bool hideNext() const;
    void testCase();
    void testEnd(bool finished);
    void drawTest();
    void stepWater(float dt);
    void pokeAtScreen(float x, float y, float depth);
    void drawWaterUi();

    void layout();
    void updateCamera(float dt);
    void drawOverlay();
    void drawSettings();
    void applyPreset(int p);
    // Adaptive quality: lowers the costliest settings when frames are missed and brings them back when the measured reserve
    // allows. Level 0 = the settings as chosen; each level trims more.
    bool adaptive_ = true;
    // Frame rate. Chosen by hand, or the highest one of the display that the device has the reserve for. The reserve is
    // measured: under the pace of the display a graphics card lowers its clock until it is only just ready, and its times then
    // tell nothing. So for less than a second frames nobody sees are drawn in between, as fast as they come.
    int rateMode_ = 0;            // 0: by itself, else frames per second
    int autoRate_ = 60;
    struct Reserve {
        bool running = false, known = false;
        float wait = 2.0f;        // s until it is measured
        int frames = 0;           // since `from`
        std::chrono::steady_clock::time_point start{}, from{};
        float fps = 0;            // what the device can do with these settings
    } reserve_;
    float changed_ = 0, slowFor_ = 0;      // s since rate or level changed, s below the target
    float gpuSmoothed_ = 0;                // ms
    float levelFps_[5] = {}, levelAge_[5] = {};  // reserve per level, 0: not known; s since then
    float retry_ = 8.0f;                   // s until the next look, longer after every one in vain
    bool justRaised_ = false;              // the level is on trial
    bool wasOpen_ = false;
    int frameRate() const { return rateMode_ ? rateMode_ : autoRate_; }
    int baseRate() const;         // the one to fall back to: 60, or what the display has next to it
    float targetFps() const;      // what the display really gives, at most
    void measureReserve(float dt);
    void useReserve();
    void forgetReserve();
    void adapt(float dt);
    int adaptLevel_ = 0;
    int heldLevel_ = 0;  // while the settings are open: they show and change what was chosen, not what is left of it
    d3::gfx::RenderSettings adaptBase_;
    void applyAdaptLevel(int level);
    void rotateDrawData(ImDrawData* dd);
    const char* tr(const char* key) const;
};

}  // namespace showcase
