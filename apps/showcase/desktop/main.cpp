// Desktop front-end: a GLFW window, or --headless rendering to a PNG (used for
// automated checks with a software Vulkan driver).
//
//   d3_showcase                                   window, WASD + mouse
//   d3_showcase --headless out.png [options]      render N frames, save the last
// Options: --size WxH  --time H.hh  --day N  --lat DEG  --cam x,y,z,yawDeg,pitchDeg
//          --frames N  --preset 0..3  --ui-scale S  --settings  --ru  --transform 0..3
//          --tab NAME  --lamp 0|1|2  --ev EV100
//          --rt 0|1  --rt-backend auto|query|pipeline|none  --rt-shadows 0|1  --rt-dispersion 0|1|2
//          --rt-bounces N  --validation  --bench N (GPU timings over N frames after warm-up)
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
    bool settings = false, ru = false;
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
    bool validation = false;
    int bench = 0;          // --bench N
    // SPIKE gi-probes
    int gi = -1;            // --gi off|rsm|probes
    int probeBudget = -1, probeRays = -1;
    float probeSpacing = -1, probeHyst = -1;
    bool dense = false, noUi = false;
    double timeEnd = -1;    // --time-end H: move the sun linearly from --time to this over the run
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
        else if (a == "--validation") o.validation = true;
        else if (a == "--gi") { std::string v = next(); o.gi = v == "off" ? 0 : (v == "rsm" ? 1 : 2); }
        else if (a == "--probe-budget") o.probeBudget = std::atoi(next());
        else if (a == "--probe-rays") o.probeRays = std::atoi(next());
        else if (a == "--probe-spacing") o.probeSpacing = float(std::atof(next()));
        else if (a == "--probe-hyst") o.probeHyst = float(std::atof(next()));
        else if (a == "--scene") o.dense = std::string(next()) == "dense";
        else if (a == "--no-ui") o.noUi = true;
        else if (a == "--time-end") o.timeEnd = std::atof(next());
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
    if (o.rtBounces > 0) app.settings.rtMaxBounces = o.rtBounces;
    if (o.gi >= 0) { app.settings.gi = o.gi == 1; app.settings.giProbes = o.gi == 2; }
    if (o.probeBudget > 0) app.settings.probeRayBudget = o.probeBudget;
    if (o.probeRays > 0) app.settings.probeRaysPerProbe = o.probeRays;
    if (o.probeSpacing > 0) app.settings.probeSpacing = o.probeSpacing;
    if (o.probeHyst >= 0) app.settings.probeHysteresis = o.probeHyst;
    app.hideUi = o.noUi;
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
    app.denseScene = o.dense;
    if (!o.model.empty() && !showcase::findModel(o.model)) {
        std::fprintf(stderr, "model '%s' is not registered. Known models:\n", o.model.c_str());
        for (auto& m : showcase::modelRegistry()) std::fprintf(stderr, "  %s - %s\n", m.name, m.summary);
        return 2;
    }
    if (!app.init(ctx, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, o.uiScale, findFont(), 1)) return 1;
    if (o.preset >= 0) app.setPreset(o.preset);
    applyOptions(app, o);
    if (o.noShadows) app.settings.shadows = false;
    if (o.noGi) app.settings.gi = false;
    if (o.noTaa) app.settings.taa = false;
    if (o.noAo) app.settings.ao = false;
    if (o.noPile) app.settings.pileDetail = false;
    if (o.noSsr) app.settings.ssr = false;
    if (o.noBloom) app.settings.bloom = false;
    app.setOutputs({target.view}, pw, ph, o.transform);
    // SPIKE gi-probes: the first setOutputs applies the preset, which turns the RSM bounce off
    if (o.gi >= 0) { app.settings.gi = o.gi == 1; app.settings.giProbes = o.gi == 2; }

    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = ctx.pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    D3_VK_CHECK(vkAllocateCommandBuffers(ctx.device, &ai, &cmd));
    Buffer readback = ctx.createBuffer(VkDeviceSize(pw) * ph * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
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
    std::vector<float> gpuMs, rtMs, asMs, shMs, trMs, prTr, prBl;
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
    for (int f = 0; f < frames; ++f) {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(cmd, &bi);
        if (f == o.splashAt) app.splash();
        if (o.timeEnd >= 0 && o.time >= 0 && frames > 1)
            app.settings.timeOfDayHours = o.time + (o.timeEnd - o.time) * double(f) / double(frames - 1);
        if (o.tossAt >= 0 && f >= o.tossAt) {  // screen frame: 6 frames flung down, then at rest again
            bool fl = f < o.tossAt + 6;
            app.setDeviceMotion(vec3(fl ? 3.0f : 0.0f, fl ? 2.0f : 0.0f, fl ? 14.0f : -9.81f), 0.0f);
        }
        app.frame(cmd, uint32_t(f % Renderer::kFramesInFlight), 0, 1.0f / 30.0f);
        if (o.bench > 0 && f >= warmup + Renderer::kFramesInFlight) {  // stats lag one slot cycle
            gpuMs.push_back(app.stats().gpuMs);
            rtMs.push_back(app.stats().rtMs);
            asMs.push_back(app.stats().rtAsMs);
            shMs.push_back(app.stats().rtShadowMs);
            trMs.push_back(app.stats().rtTransMs);
            prTr.push_back(app.stats().probeTraceMs);
            prBl.push_back(app.stats().probeBlendMs);
        }
        if (f == frames - 1) {  // last frame of this view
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
    }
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
    if (o.bench > 0)
        logf("BENCH RT parts (median): AS build %.3f ms, shadow pass %.3f ms, glass/water pass %.3f ms", median(asMs), median(shMs),
             median(trMs));
    if (o.bench > 0)
        logf("BENCH GI probes %s: %u probes, %u updated/frame, %d rays/probe; trace median %.3f ms, blend median %.3f ms, total %.3f ms",
             app.stats().probesActive ? "on" : "off", app.stats().probeCount, app.stats().probesUpdated, app.settings.probeRaysPerProbe,
             median(prTr), median(prBl), median(prTr) + median(prBl));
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
    ctx.destroyBuffer(readback);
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
    if (!app.init(ctx, sc.format, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, xs * o.uiScale, findFont(), uint32_t(sc.images.size()))) return 1;
    applyOptions(app, o);
    app.setOutputs(sc.views, sc.extent.width, sc.extent.height, sc.transform);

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
            app.setOutputs(sc.views, sc.extent.width, sc.extent.height, sc.transform);
            needRecreate = false;
        }
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        uint32_t img, slot;
        VkCommandBuffer cmd;
        if (!sc.acquire(img, cmd, slot)) { needRecreate = true; continue; }
        app.frame(cmd, slot, img, dt);
        if (!sc.submitAndPresent()) needRecreate = true;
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
