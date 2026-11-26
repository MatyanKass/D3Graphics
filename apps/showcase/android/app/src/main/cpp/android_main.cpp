// Android front-end: NativeActivity + native_app_glue, Vulkan swapchain with
// pre-rotation, multi-touch routed to the showcase controls.
#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/configuration.h>
#include <android/input.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <vulkan/vulkan.h>

#include <chrono>
#include <cstdio>

#include "d3/graphics/swapchain.h"
#include "showcase.h"

using namespace d3::gfx;

namespace {

struct Engine {
    android_app* app = nullptr;
    Context ctx;
    bool ctxReady = false;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    Swapchain sc;
    showcase::App showcase;
    bool showcaseReady = false;
    bool windowReady = false;
    bool needRecreate = false;
    bool focused = true;
    std::chrono::steady_clock::time_point last;
};

const char* fontPath() {
    const char* cands[] = {"/system/fonts/Roboto-Regular.ttf", "/system/fonts/RobotoStatic-Regular.ttf",
                           "/system/fonts/NotoSans-Regular.ttf", "/system/fonts/DroidSans.ttf"};
    for (const char* c : cands)
        if (FILE* f = std::fopen(c, "rb")) { std::fclose(f); return c; }
    return nullptr;
}

bool createSurfaceAndSwapchain(Engine& e) {
    VkAndroidSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    ci.window = e.app->window;
    if (vkCreateAndroidSurfaceKHR(e.ctx.instance, &ci, nullptr, &e.surface) != VK_SUCCESS) return false;
    if (!e.ctx.selectQueue(e.surface)) return false;
    int w = ANativeWindow_getWidth(e.app->window), h = ANativeWindow_getHeight(e.app->window);
    if (!e.sc.create(e.ctx, e.surface, uint32_t(w), uint32_t(h))) return false;
    if (!e.showcaseReady) {
        float density = float(AConfiguration_getDensity(e.app->config));
        if (density <= 0) density = 320;
        float uiScale = density / 160.0f * 0.8f;
        if (!e.showcase.init(e.ctx, e.sc.format, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, uiScale, fontPath(),
                             uint32_t(e.sc.images.size())))
            return false;
        e.showcaseReady = true;
    }
    e.showcase.setOutputs(e.sc.views, e.sc.extent.width, e.sc.extent.height, e.sc.transform);
    return true;
}

void destroySurface(Engine& e) {
    if (!e.ctxReady) return;
    vkDeviceWaitIdle(e.ctx.device);
    e.sc.destroy();
    if (e.surface) vkDestroySurfaceKHR(e.ctx.instance, e.surface, nullptr);
    e.surface = VK_NULL_HANDLE;
}

void onCmd(android_app* app, int32_t cmd) {
    Engine& e = *static_cast<Engine*>(app->userData);
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (!app->window) break;
            if (!e.ctxReady) {
                ContextDesc cd;
                cd.instanceExtensions = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
                if (!e.ctx.init(cd)) { logf("Vulkan init failed"); break; }
                e.ctxReady = true;
            }
            e.windowReady = createSurfaceAndSwapchain(e);
            e.last = std::chrono::steady_clock::now();
            break;
        case APP_CMD_TERM_WINDOW:
            e.windowReady = false;
            destroySurface(e);
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
        case APP_CMD_CONTENT_RECT_CHANGED:
            e.needRecreate = true;
            break;
        case APP_CMD_GAINED_FOCUS:
            e.focused = true;
            e.last = std::chrono::steady_clock::now();
            break;
        case APP_CMD_LOST_FOCUS:
            e.focused = false;
            break;
        default:
            break;
    }
}

int32_t onInput(android_app* app, AInputEvent* ev) {
    Engine& e = *static_cast<Engine*>(app->userData);
    if (!e.showcaseReady) return 0;
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getKeyCode(ev) == AKEYCODE_BACK && e.showcase.settingsOpen) {
            if (AKeyEvent_getAction(ev) == AKEY_EVENT_ACTION_UP) e.showcase.settingsOpen = false;
            return 1;
        }
        return 0;
    }
    if (AInputEvent_getType(ev) != AINPUT_EVENT_TYPE_MOTION) return 0;
    int32_t action = AMotionEvent_getAction(ev);
    int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
    size_t index = size_t((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    switch (masked) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            e.showcase.touchDown(AMotionEvent_getPointerId(ev, index), AMotionEvent_getX(ev, index), AMotionEvent_getY(ev, index));
            break;
        case AMOTION_EVENT_ACTION_MOVE:
            for (size_t i = 0; i < AMotionEvent_getPointerCount(ev); ++i)
                e.showcase.touchMove(AMotionEvent_getPointerId(ev, i), AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i));
            break;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
            e.showcase.touchUp(AMotionEvent_getPointerId(ev, index));
            break;
        case AMOTION_EVENT_ACTION_CANCEL:
            for (size_t i = 0; i < AMotionEvent_getPointerCount(ev); ++i) e.showcase.touchUp(AMotionEvent_getPointerId(ev, i));
            break;
        default:
            break;
    }
    return 1;
}

}  // namespace

void android_main(android_app* app) {
    static Engine e;
    e.app = app;
    app->userData = &e;
    app->onAppCmd = onCmd;
    app->onInputEvent = onInput;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);

    while (true) {
        int events;
        android_poll_source* source = nullptr;
        // Block while there is nothing to draw, otherwise drain events and render.
        int timeout = (e.windowReady && e.focused) ? 0 : -1;
        while (ALooper_pollOnce(timeout, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) {
                if (e.showcaseReady) e.showcase.shutdown();
                destroySurface(e);
                if (e.ctxReady) e.ctx.shutdown();
                return;
            }
            timeout = (e.windowReady && e.focused) ? 0 : -1;
        }
        if (!e.windowReady || !e.focused) continue;
        // Rotation can land after the window was created: compare every frame.
        if (!e.needRecreate && e.sc.surfaceChanged()) e.needRecreate = true;
        if (e.needRecreate) {
            vkDeviceWaitIdle(e.ctx.device);
            int w = ANativeWindow_getWidth(app->window), h = ANativeWindow_getHeight(app->window);
            if (e.sc.create(e.ctx, e.surface, uint32_t(w), uint32_t(h)))
                e.showcase.setOutputs(e.sc.views, e.sc.extent.width, e.sc.extent.height, e.sc.transform);
            e.needRecreate = false;
        }
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - e.last).count();
        e.last = now;
        uint32_t img, slot;
        VkCommandBuffer cmd;
        if (!e.sc.acquire(img, cmd, slot)) { e.needRecreate = true; continue; }
        e.showcase.frame(cmd, slot, img, dt);
        if (!e.sc.submitAndPresent()) e.needRecreate = true;
    }
}
