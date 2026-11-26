// D3Graphics showcase: the room scene, a free camera with touch controls and the
// settings panel. Platform code (Android / desktop) feeds input and outputs.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "d3/graphics/renderer.h"

struct ImDrawData;

namespace showcase {

void buildRoom(d3::gfx::Scene& sc, uint64_t seed);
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
    void setOutputs(const std::vector<VkImageView>& views, uint32_t physW, uint32_t physH, int transform);
    void frame(VkCommandBuffer cmd, uint32_t frameSlot, uint32_t outputIndex, float dt);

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

    d3::gfx::Camera camera;
    d3::gfx::RenderSettings settings;
    bool settingsOpen = false;
    Lang lang = Lang::En;
    std::string gpuName;
    std::string modelOnly;  // set before init(): show one model in the studio instead of the room
    void resetHistory() { renderer_.resetHistory(); }

private:
    d3::gfx::Context* ctx_ = nullptr;
    d3::gfx::Scene scene_;
    d3::gfx::Renderer renderer_;
    uint32_t logicalW_ = 0, logicalH_ = 0, physW_ = 0, physH_ = 0;
    int transform_ = 0;
    float uiScale_ = 1.0f;
    bool imguiReady_ = false;

    std::vector<Touch> touches_;
    d3::vec3 keyMove_{0, 0, 0};
    // Stick state
    float stickX_ = 0, stickY_ = 0;   // -1..1
    int speedIndex_ = 4;              // into kSpeeds (x1)
    int timeSpeedIndex_ = 0;
    float fpsSmoothed_ = 0, frameMs_ = 0;
    int qualityPreset_ = 2;
    float settingsRect_[4] = {0, 0, 0, 0};

    // Layout (logical px), recomputed each frame
    float stickCx_ = 0, stickCy_ = 0, stickR_ = 0;
    float gearX_ = 0, gearY_ = 0, gearR_ = 0;
    struct Btn { float x, y, w, h; };
    std::vector<Btn> speedBtns_;

    void layout();
    void updateCamera(float dt);
    void drawOverlay();
    void drawSettings();
    void applyPreset(int p);
    // Adaptive quality: keeps the frame rate at the target by lowering the costliest
    // per-pixel knobs (no resolution change, so no hitch), and restores them when there
    // is headroom. Level 0 = the settings as chosen; each level trims more.
    bool adaptive_ = true;
    int targetFps_ = 60;
    int adaptLevel_ = 0;
    float adaptTimer_ = 0.0f;
    float adaptProbe_ = 8.0f;     // seconds at target before trying one level up
    bool adaptJustRaised_ = false;
    d3::gfx::RenderSettings adaptBase_;
    void adaptQuality(float dt);
    void applyAdaptLevel(int level);
    void rotateDrawData(ImDrawData* dd);
    const char* tr(const char* key) const;
};

}  // namespace showcase
