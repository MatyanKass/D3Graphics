// Desktop front-end: a GLFW window, or --headless rendering to a PNG (used for
// automated checks with a software Vulkan driver).
//
//   d3_showcase                                   window, WASD + mouse
//   d3_showcase --headless out.png [options]      render N frames, save the last
// Options: --size WxH  --time H.hh  --day N  --lat DEG  --cam x,y,z,yawDeg,pitchDeg
//          --frames N  --preset 0..3  --ui-scale S  --settings  --ru  --transform 0..3
//          --tab NAME  --lamp 0|1|2  --ev EV100
//          --rt 0|1  --rt-backend auto|query|pipeline|none  --rt-shadows 0|1  --rt-dispersion 0|1|2
//          --glass 0..3 (glass without rays: flat, phone, high, ultra)  --no-ui  --fov DEG
//          --flux 0|1  --flux-cells 32|64 (indirect light; needs a build with D3_FLUX_DIR)
//          --rt-bounces N  --validation  --bench N (GPU timings over N frames after warm-up)
//          --speedtest N (the speed test of the app with N frames per case, then its table as the picture)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../models/model.h"
#include "../showcase.h"
#include "d3/graphics/swapchain.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#ifndef D3_HEADLESS_ONLY
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#endif

using namespace d3;
using namespace d3::gfx;

namespace {

struct Options {
    std::string headlessOut;
    uint32_t w = 1280, h = 720;
    double time = -1;
    float day = -1, lat = -1000;
    bool hasCam = false;
    float cam[5] = {0, 0, 0, 0, 0};
    int frames = 90;
    int preset = -1;
    float uiScale = 1.0f;
    bool settings = false, ru = false, half = false;
    int transform = 0;
    int lamp = -1;
    float ev = -100;
    bool noShadows = false, noGi = false, noTaa = false, noAo = false, noPile = false, noSsr = false, noBloom = false;
    bool gyro = false;      // --gyro: top-down "the phone is the tray" mode (demo motion)
    int tossAt = -1;        // --toss N: fake a toss of the phone starting at frame N (gyro mode)
    int splashAt = -1;      // --splash N: splash the water at frame N
    std::string model;      // --model ID: studio with one model, 4-view contact sheet
    float facing = -1;      // --facing DEG: compass direction of the window
    int rt = -1;            // --rt 0|1
    int rtBackend = 0;      // --rt-backend auto|query|pipeline|none -> 0..3
    int rtShadows = -1, rtDispersion = -1, rtBounces = -1;
    int glass = -1;         // --glass 0..3
    bool noUi = false;
    int flux = -1, fluxCells = 0;
    float fov = 0;          // --fov DEG (vertical)
    bool validation = false;
    int bench = 0;          // --bench N
    int speedTest = 0;      // --speedtest N
    // Pictures in motion, measured by tools/motion_diff.py. The first `still` frames settle, the rest move.
    std::string seq;        // --seq DIR: write every frame after the first `still` ones
    int still = 32;         // --still N
    float fps = 30;         // --fps N
    float pan[2] = {0, 0};  // --pan YAW,PITCH: degrees per frame
    float track[3] = {0, 0, 0};  // --track X,Y,Z: metres per frame
    std::string turn;       // --turn MATERIAL,YAW[,X,Y,Z]: draws whose material name holds MATERIAL turn (deg) and move (m) per frame
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--headless") o.headlessOut = next();
        else if (a == "--size") std::sscanf(next(), "%ux%u", &o.w, &o.h);
        else if (a == "--time") o.time = std::atof(next());
        else if (a == "--day") o.day = float(std::atof(next()));
        else if (a == "--lat") o.lat = float(std::atof(next()));
        else if (a == "--cam") { o.hasCam = std::sscanf(next(), "%f,%f,%f,%f,%f", &o.cam[0], &o.cam[1], &o.cam[2], &o.cam[3], &o.cam[4]) == 5; }
        else if (a == "--frames") o.frames = std::atoi(next());
        else if (a == "--preset") o.preset = std::atoi(next());
        else if (a == "--ui-scale") o.uiScale = float(std::atof(next()));
        else if (a == "--settings") o.settings = true;
        else if (a == "--ru") o.ru = true;
        else if (a == "--transform") o.transform = std::atoi(next());
        else if (a == "--lamp") o.lamp = std::atoi(next());
        else if (a == "--ev") o.ev = float(std::atof(next()));
        else if (a == "--no-shadows") o.noShadows = true;
        else if (a == "--no-gi") o.noGi = true;
        else if (a == "--model") o.model = next();
        else if (a == "--facing") o.facing = float(std::atof(next()));
        else if (a == "--no-taa") o.noTaa = true;
        else if (a == "--no-ao") o.noAo = true;
        else if (a == "--no-pile") o.noPile = true;
        else if (a == "--no-ssr") o.noSsr = true;
        else if (a == "--half") o.half = true;
        else if (a == "--no-bloom") o.noBloom = true;
        else if (a == "--gyro") o.gyro = true;
        else if (a == "--toss") o.tossAt = std::atoi(next());
        else if (a == "--splash") o.splashAt = std::atoi(next());
        else if (a == "--rt") o.rt = std::atoi(next());
        else if (a == "--rt-backend") {
            std::string b = next();
            o.rtBackend = b == "query" ? 1 : b == "pipeline" ? 2 : b == "none" ? 3 : 0;
        }
        else if (a == "--rt-shadows") o.rtShadows = std::atoi(next());
        else if (a == "--rt-dispersion") o.rtDispersion = std::atoi(next());
        else if (a == "--rt-bounces") o.rtBounces = std::atoi(next());
        else if (a == "--glass") o.glass = std::atoi(next());
        else if (a == "--no-ui") o.noUi = true;
        else if (a == "--speedtest") o.speedTest = std::clamp(std::atoi(next()), 0, 1000);
        else if (a == "--flux") o.flux = std::atoi(next());
        else if (a == "--flux-cells") o.fluxCells = std::atoi(next());
        else if (a == "--fov") o.fov = float(std::atof(next()));
        else if (a == "--seq") o.seq = next();
        else if (a == "--still") o.still = std::atoi(next());
        else if (a == "--fps") o.fps = std::fmax(float(std::atof(next())), 1.0f);
        else if (a == "--pan") std::sscanf(next(), "%f,%f", &o.pan[0], &o.pan[1]);
        else if (a == "--track") std::sscanf(next(), "%f,%f,%f", &o.track[0], &o.track[1], &o.track[2]);
        else if (a == "--turn") o.turn = next();
        else if (a == "--validation") o.validation = true;
        else if (a == "--bench") o.bench = std::clamp(std::atoi(next()), 0, 100000);  // warmup + N must not overflow
    }
    return o;
}

void applyOptions(showcase::App& app, const Options& o) {
    if (o.time >= 0) app.settings.timeOfDayHours = o.time;
    if (o.day > 0) app.settings.dayOfYear = o.day;
    if (o.lat > -999) app.settings.latitude = o.lat;
    if (o.hasCam) {
        app.camera.pos = vec3(o.cam[0], o.cam[1], o.cam[2]);
        app.camera.yaw = o.cam[3] * kDegToRad;
        app.camera.pitch = o.cam[4] * kDegToRad;
    }
    if (o.lamp >= 0) app.settings.lampMode = o.lamp;
    if (o.facing >= 0) app.settings.windowFacingDeg = o.facing;
    if (o.ev > -99) { app.settings.exposureMode = 1; app.settings.manualEV100 = o.ev; }
    app.settingsOpen = o.settings;
    if (o.gyro) app.setGyroMode(true);
    app.setAdaptive(false);  // offline renders: fixed quality whatever the speed
    app.lang = o.ru ? showcase::Lang::Ru : showcase::Lang::En;
    if (o.rt >= 0) app.settings.rayTracing = o.rt != 0;
    app.settings.rtBackend = o.rtBackend;
    if (o.rtShadows >= 0) app.settings.rtShadows = o.rtShadows != 0;
    if (o.rtDispersion >= 0) app.settings.rtDispersion = o.rtDispersion;
    if (o.glass >= 0) app.settings.glassQuality = std::min(o.glass, 3);
    app.hideUi = o.noUi;
    if (o.flux >= 0) app.settings.flux = o.flux != 0;
    if (o.fov > 0) app.camera.fovY = o.fov * kDegToRad;
    if (o.rtBounces > 0) app.settings.rtMaxBounces = o.rtBounces;
}

double median(std::vector<float> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
double mean(const std::vector<float>& v) {
    double s = 0;
    for (float x : v) s += x;
    return v.empty() ? 0.0 : s / double(v.size());
}

const char* findFont() {
    const char* cands[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "C:\\Windows\\Fonts\\segoeui.ttf",
                           "C:\\Windows\\Fonts\\arial.ttf"};
    for (const char* c : cands)
        if (FILE* f = std::fopen(c, "rb")) { std::fclose(f); return c; }
    return nullptr;
}

// The draws that --turn moves: about the middle of their bounds.
struct Turning {
    size_t draw;
    mat4 start;
    vec3 middle;
};
std::vector<Turning> findTurning(const Scene& sc, const std::string& name) {
    std::vector<Turning> out;
    for (size_t i = 0; i < sc.draws.size(); ++i) {
        const DrawItem& d = sc.draws[i];
        if (sc.materials[d.material].name.find(name) == std::string::npos) continue;
        vec3 mn(1e30f), mx(-1e30f);
        for (uint32_t k = 0; k < d.indexCount; ++k) {
            const Vertex& v = sc.vertices[size_t(int64_t(sc.indices[d.firstIndex + k]) + d.vertexOffset)];
            const vec3 p(v.px, v.py, v.pz);
            mn = vec3(std::fmin(mn.x, p.x), std::fmin(mn.y, p.y), std::fmin(mn.z, p.z));
            mx = vec3(std::fmax(mx.x, p.x), std::fmax(mx.y, p.y), std::fmax(mx.z, p.z));
        }
        out.push_back({i, d.model, transformPoint(d.model, (mn + mx) * 0.5f)});
    }
    return out;
}

int runHeadless(const Options& o) {
    Context ctx;
    ContextDesc cd;
    cd.needSwapchain = false;
    cd.validation = o.validation || std::getenv("D3_VALIDATION") != nullptr;
    cd.rayTracing = o.rtBackend != 3;  // "none": do not even create the device with RT
    if (!ctx.init(cd) || !ctx.selectQueue(VK_NULL_HANDLE)) return 1;
    bool swap = o.transform == 1 || o.transform == 3;
    uint32_t pw = swap ? o.h : o.w, ph = swap ? o.w : o.h;
    Image target = ctx.createImage(pw, ph, VK_FORMAT_R8G8B8A8_UNORM,
                                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    showcase::App app;
    app.modelOnly = o.model;
    if (!o.model.empty() && !showcase::findModel(o.model)) {
        std::fprintf(stderr, "model '%s' is not registered. Known models:\n", o.model.c_str());
        for (auto& m : showcase::modelRegistry()) std::fprintf(stderr, "  %s - %s\n", m.name, m.summary);
        return 2;
    }
    app.fluxCells = o.fluxCells;
    app.renderer().setDepthCapture(!o.seq.empty());
    app.renderer().setWaitForPipelines(true);
    if (!app.init(ctx, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, o.uiScale, findFont(), 1)) return 1;
    app.setOutputs({target.view}, pw, ph, o.transform);  // first: it applies the preset, which the options then change
    if (o.preset >= 0) app.setPreset(o.preset);
    applyOptions(app, o);
    if (o.noShadows) app.settings.shadows = false;
    if (o.noGi) app.settings.gi = false;
    if (o.noTaa) app.settings.taa = false;
    if (o.noAo) app.settings.ao = false;
    if (o.noPile) app.settings.pileDetail = false;
    if (o.noSsr) app.settings.ssr = false;
    if (o.half) app.settings.half = true;
    if (o.noBloom) app.settings.bloom = false;

    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = ctx.pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    D3_VK_CHECK(vkAllocateCommandBuffers(ctx.device, &ai, &cmd));
    Buffer readback = ctx.createBuffer(VkDeviceSize(pw) * ph * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    char turnName[64] = "";
    float turnBy[4] = {0, 0, 0, 0};
    std::vector<Turning> turning;
    if (!o.turn.empty() && std::sscanf(o.turn.c_str(), "%63[^,],%f,%f,%f,%f", turnName, &turnBy[0], &turnBy[1], &turnBy[2], &turnBy[3]) >= 2)
        turning = findTurning(app.scene(), turnName);
    if (!o.turn.empty()) logf("--turn: %zu draws", turning.size());
    Buffer depthBack{};
    if (!o.seq.empty()) depthBack = ctx.createBuffer(VkDeviceSize(app.renderer().renderWidth()) * app.renderer().renderHeight() * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    // Model sheet: four views (front, front-left, back-right, top) of the studio model.
    const bool sheet = !o.model.empty() && !o.hasCam;
    const int views = sheet ? 4 : 1;
    std::vector<unsigned char> sheetPx;
    if (sheet) {
        sheetPx.assign(size_t(pw) * ph * 4 * 4, 0);
        app.settings.timeOfDayHours = o.time >= 0 ? o.time : 12.0;
        if (o.facing < 0) app.settings.windowFacingDeg = 180.0f;
    }
    // --bench N: warm up, then N more frames; GPU timestamps from the renderer.
    const int warmup = 30;
    const int frames = o.bench > 0 ? warmup + o.bench : o.frames;
    std::vector<float> gpuMs, rtMs, asMs, shMs, trMs, passMs[kGpuPasses];
    if (o.bench > 0) app.settings.passTimes = true;
    auto t0 = std::chrono::steady_clock::now();
    for (int view = 0; view < views; ++view) {
    if (sheet) {
        const showcase::ModelInfo* mi = showcase::findModel(o.model);
        vec3 sz = mi->size;
        vec3 c(4.0f, sz.y * 0.45f, 4.0f);
        float r = std::fmax(sz.x, std::fmax(sz.y, sz.z));
        float dist = clampf(r * 1.35f + 0.35f, 0.4f, 3.6f);
        const float az[4] = {0.0f, 50.0f, -130.0f, 20.0f}, el[4] = {12.0f, 18.0f, 15.0f, 62.0f};
        float a = az[view] * kDegToRad, e = el[view] * kDegToRad;
        vec3 dir(std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e));
        app.camera.pos = c + dir * dist;
        vec3 f = -dir;
        app.camera.yaw = std::atan2(f.x, f.z);
        app.camera.pitch = std::asin(clampf(f.y, -1.0f, 1.0f));
        app.camera.fovY = 50.0f * kDegToRad;
        app.resetHistory();
    }
    const RenderSettings chosen = app.settings;
    const Camera chosenCam = app.camera;
    if (o.speedTest > 0) app.startSpeedTest(o.speedTest);
    int end = frames;
    for (int f = 0; f < end; ++f) {
        if (app.speedTestRunning()) end = f + 3;  // until its table is drawn
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(cmd, &bi);
        if (f == o.splashAt) app.splash();
        if (o.tossAt >= 0 && f >= o.tossAt) {  // screen frame: 6 frames flung down, then at rest again
            bool fl = f < o.tossAt + 6;
            app.setDeviceMotion(vec3(fl ? 3.0f : 0.0f, fl ? 2.0f : 0.0f, fl ? 14.0f : -9.81f), 0.0f);
        }
        const int moved = f - o.still + 1;
        if (moved > 0) {
            app.camera.yaw += o.pan[0] * kDegToRad;
            app.camera.pitch += o.pan[1] * kDegToRad;
            app.camera.pos = app.camera.pos + vec3(o.track[0], o.track[1], o.track[2]);
            for (const Turning& t : turning)
                app.scene().draws[t.draw].model = translate(t.middle + vec3(turnBy[1], turnBy[2], turnBy[3]) * float(moved)) *
                                                  rotateY(turnBy[0] * kDegToRad * float(moved)) * translate(-t.middle) * t.start;
        }
        app.frame(cmd, uint32_t(f % Renderer::kFramesInFlight), 0, 1.0f / o.fps);
        const bool keep = !o.seq.empty() && f >= o.still;
        if (o.bench > 0 && f >= warmup + Renderer::kFramesInFlight) {  // stats lag one slot cycle
            gpuMs.push_back(app.stats().gpuMs);
            for (int p = 0; p < kGpuPasses; ++p) passMs[p].push_back(app.stats().passMs[p]);
            rtMs.push_back(app.stats().rtMs);
            asMs.push_back(app.stats().rtAsMs);
            shMs.push_back(app.stats().rtShadowMs);
            trMs.push_back(app.stats().rtTransMs);
        }
        if (keep) app.renderer().captureDepth(cmd, depthBack.buffer);
        if (keep || f == end - 1) {  // last frame of this view
            fullBarrier(cmd);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {pw, ph, 1};
            vkCmdCopyImageToBuffer(cmd, target.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buffer, 1, &region);
        }
        vkEndCommandBuffer(cmd);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        D3_VK_CHECK(vkQueueSubmit(ctx.queue, 1, &si, VK_NULL_HANDLE));
        vkQueueWaitIdle(ctx.queue);
        if (keep) {  // colour (rgba8), depth of the scene and of the glass (float), and the camera as text
            const std::string base = o.seq + "/" + std::to_string(f - o.still);
            const uint32_t rw = app.renderer().renderWidth(), rh = app.renderer().renderHeight();
            vmaInvalidateAllocation(ctx.allocator, readback.alloc, 0, VK_WHOLE_SIZE);
            vmaInvalidateAllocation(ctx.allocator, depthBack.alloc, 0, VK_WHOLE_SIZE);
            FILE* fc = std::fopen((base + ".rgba").c_str(), "wb");
            FILE* fd = std::fopen((base + ".depth").c_str(), "wb");
            FILE* ft = std::fopen((base + ".txt").c_str(), "w");
            if (!fc || !fd || !ft) { std::fprintf(stderr, "cannot write %s.*\n", base.c_str()); return 1; }
            std::fwrite(readback.mapped, 4, size_t(pw) * ph, fc);
            std::fwrite(depthBack.mapped, 4, size_t(rw) * rh * 2, fd);
            const mat4 vp = perspectiveRevZ(app.camera.fovY, float(rw) / float(rh), 0.03f) * lookDir(app.camera.pos, app.camera.forward(), app.camera.up);
            std::fprintf(ft, "%u %u %u %u\n", pw, ph, rw, rh);
            for (int r = 0; r < 4; ++r) std::fprintf(ft, "%.9g %.9g %.9g %.9g\n", vp.at(r, 0), vp.at(r, 1), vp.at(r, 2), vp.at(r, 3));
            std::fclose(fc); std::fclose(fd); std::fclose(ft);
        }
    }
    if (o.speedTest > 0)
        logf("SPEED settings and camera given back: %s", std::memcmp(&chosen, &app.settings, sizeof chosen) == 0 &&
             std::memcmp(&chosenCam, &app.camera, sizeof chosenCam) == 0 ? "yes" : "NO");
    if (sheet) {
        vmaInvalidateAllocation(ctx.allocator, readback.alloc, 0, VK_WHOLE_SIZE);
        const unsigned char* src = static_cast<const unsigned char*>(readback.mapped);
        uint32_t ox = (view % 2) * pw, oy = (view / 2) * ph;
        for (uint32_t y = 0; y < ph; ++y)
            std::memcpy(&sheetPx[(size_t(oy + y) * pw * 2 + ox) * 4], src + size_t(y) * pw * 4, size_t(pw) * 4);
    }
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / (frames * views);
    if (o.bench > 0)
        logf("BENCH %s %ux%u, %zu frames: GPU total mean %.3f ms median %.3f ms; RT mean %.3f ms median %.3f ms; backend %s",
             ctx.deviceName.c_str(), pw, ph, gpuMs.size(), mean(gpuMs), median(gpuMs), mean(rtMs), median(rtMs), app.rtBackendName());
    if (o.bench > 0) {
        std::string line;
        for (int p = 0; p < kGpuPasses; ++p) {
            char b[48];
            std::snprintf(b, sizeof b, " %.2f", passMs[p].empty() ? 0.0f : *std::min_element(passMs[p].begin(), passMs[p].end()));
            line += b;
        }
        logf("BENCH passes in the order of GpuPass, least of all frames, ms:%s", line.c_str());
    }
    if (o.bench > 0)
        logf("BENCH glass without rays, last frame: faces %.3f ms, surroundings %.3f ms, layers and copies %.3f ms", app.stats().glassFacesMs,
             app.stats().glassProbeMs, app.stats().glassDrawMs);
    if (o.bench > 0)
        logf("BENCH RT parts (median): AS build %.3f ms, shadow pass %.3f ms, glass/water pass %.3f ms", median(asMs), median(shMs),
             median(trMs));
    vmaInvalidateAllocation(ctx.allocator, readback.alloc, 0, VK_WHOLE_SIZE);
    std::vector<unsigned char> px(size_t(pw) * ph * 4);
    std::memcpy(px.data(), readback.mapped, px.size());
    uint32_t outW = pw, outH = ph;
    if (sheet) { px = sheetPx; outW = pw * 2; outH = ph * 2; }
    for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    int ok = stbi_write_png(o.headlessOut.c_str(), int(outW), int(outH), 4, px.data(), int(outW) * 4);
    logf("Wrote %s (%ux%u), %.1f ms/frame on %s, sun %.1f deg, interior indirect %.0f lx, lamp %s", o.headlessOut.c_str(),
         pw, ph, ms, ctx.deviceName.c_str(), app.stats().sunElevationDeg, app.stats().interiorIndirectLux,
         app.stats().lampOn ? "on" : "off");
    logf("RT: available %s, last frame backend %s", app.rtAvailable() ? "yes" : "no", app.rtBackendName());
    if (!app.fluxInfo().empty()) logf("Flux: %s", app.fluxInfo().c_str());
    ctx.destroyBuffer(readback);
    if (depthBack.buffer) ctx.destroyBuffer(depthBack);
    app.shutdown();
    ctx.destroyImage(target);
    ctx.shutdown();
    if (cd.validation) logf("validation: %u errors, %u warnings", validationErrorCount(), validationWarningCount());
    return ok ? 0 : 1;
}

#ifndef D3_HEADLESS_ONLY
showcase::App* g_app = nullptr;
bool g_mouseDown = false, g_rightDown = false;
double g_mx = 0, g_my = 0;

int runWindow(const Options& o) {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow* win = glfwCreateWindow(int(o.w), int(o.h), "D3Graphics showcase", nullptr, nullptr);
    uint32_t n = 0;
    const char** exts = glfwGetRequiredInstanceExtensions(&n);
    Context ctx;
    ContextDesc cd;
    cd.instanceExtensions.assign(exts, exts + n);
    cd.validation = o.validation || std::getenv("D3_VALIDATION") != nullptr;
    cd.rayTracing = o.rtBackend != 3;
    if (!ctx.init(cd)) return 1;
    VkSurfaceKHR surface;
    D3_VK_CHECK(glfwCreateWindowSurface(ctx.instance, win, nullptr, &surface));
    if (!ctx.selectQueue(surface)) return 1;
    Swapchain sc;
    int fw, fh;
    glfwGetFramebufferSize(win, &fw, &fh);
    sc.create(ctx, surface, uint32_t(fw), uint32_t(fh));
    float xs = 1, ys = 1;
    glfwGetWindowContentScale(win, &xs, &ys);
    showcase::App app;
    g_app = &app;
    app.fluxCells = o.fluxCells;
    if (!app.init(ctx, sc.format, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, xs * o.uiScale, findFont(), uint32_t(sc.images.size()))) return 1;
    app.setWaterThread(true);
    app.showOn(sc);
    applyOptions(app, o);

    glfwSetMouseButtonCallback(win, [](GLFWwindow*, int b, int action, int) {
        if (b == GLFW_MOUSE_BUTTON_LEFT) {
            g_mouseDown = action == GLFW_PRESS;
            if (g_mouseDown) g_app->touchDown(0, float(g_mx), float(g_my));
            else g_app->touchUp(0);
        }
        if (b == GLFW_MOUSE_BUTTON_RIGHT) g_rightDown = action == GLFW_PRESS;
    });
    glfwSetCursorPosCallback(win, [](GLFWwindow*, double x, double y) {
        double dx = x - g_mx, dy = y - g_my;
        g_mx = x;
        g_my = y;
        if (g_mouseDown) g_app->touchMove(0, float(x), float(y));
        if (g_rightDown) g_app->mouseLook(float(dx), float(dy));
    });
    glfwSetScrollCallback(win, [](GLFWwindow*, double, double y) { g_app->mouseWheel(float(y)); });

    auto last = std::chrono::steady_clock::now();
    bool needRecreate = false;
    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        float fwd = float(glfwGetKey(win, GLFW_KEY_W) == GLFW_PRESS) - float(glfwGetKey(win, GLFW_KEY_S) == GLFW_PRESS);
        float rt = float(glfwGetKey(win, GLFW_KEY_D) == GLFW_PRESS) - float(glfwGetKey(win, GLFW_KEY_A) == GLFW_PRESS);
        float up = float(glfwGetKey(win, GLFW_KEY_SPACE) == GLFW_PRESS) - float(glfwGetKey(win, GLFW_KEY_C) == GLFW_PRESS);
        app.setKeyMove(fwd, rt, up);
        glfwGetFramebufferSize(win, &fw, &fh);
        if (fw == 0 || fh == 0) { glfwWaitEvents(); continue; }
        if (needRecreate || uint32_t(fw) != sc.extent.width || uint32_t(fh) != sc.extent.height) {
            vkDeviceWaitIdle(ctx.device);
            sc.create(ctx, surface, uint32_t(fw), uint32_t(fh));
            app.showOn(sc);
            needRecreate = false;
        }
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (!app.drawTo(sc, dt)) needRecreate = true;
    }
    vkDeviceWaitIdle(ctx.device);
    app.shutdown();
    sc.destroy();
    vkDestroySurfaceKHR(ctx.instance, surface, nullptr);
    ctx.shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
#endif

}  // namespace

int main(int argc, char** argv) {
    Options o = parse(argc, argv);
    if (!o.headlessOut.empty()) return runHeadless(o);
#ifndef D3_HEADLESS_ONLY
    return runWindow(o);
#else
    std::fprintf(stderr, "built without a window system; use --headless out.png\n");
    return 1;
#endif
}
