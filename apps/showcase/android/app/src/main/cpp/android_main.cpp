// Android front-end: NativeActivity + native_app_glue, Vulkan swapchain with
// pre-rotation, multi-touch routed to the showcase controls.
#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/configuration.h>
#include <android/input.h>
#include <android/log.h>
#include <dlfcn.h>
#include <android/looper.h>
#include <android/sensor.h>
#include <jni.h>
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
    unsigned frames = 0;
    bool focused = true;
    std::chrono::steady_clock::time_point last;
    // Motion sensors
    ASensorManager* sensorManager = nullptr;
    const ASensor* accel = nullptr;
    const ASensor* gyro = nullptr;
    ASensorEventQueue* sensorQueue = nullptr;
    float accSum[3] = {0, 0, 0};
    int accCount = 0;
    float lastAcc[3] = {0, 0, 9.81f};
    float gyroZ = 0;
    bool haveAccel = false;
    int rotation = 1;          // Surface.ROTATION_*: 0, 1 (90), 2 (180), 3 (270)
    float rotationTimer = 0;
    float deviceTimer = 0;     // s until the next question about refresh rate and heat
    float askedHz = 0;         // refresh rate last asked for
    JNIEnv* env = nullptr;
};

constexpr int kSensorLooperId = LOOPER_ID_USER;

void enableSensors(Engine& e, bool on) {
    if (!e.sensorQueue) return;
    if (on) {
        if (e.accel) { ASensorEventQueue_enableSensor(e.sensorQueue, e.accel); ASensorEventQueue_setEventRate(e.sensorQueue, e.accel, 5000); }
        if (e.gyro) { ASensorEventQueue_enableSensor(e.sensorQueue, e.gyro); ASensorEventQueue_setEventRate(e.sensorQueue, e.gyro, 5000); }
    } else {
        if (e.accel) ASensorEventQueue_disableSensor(e.sensorQueue, e.accel);
        if (e.gyro) ASensorEventQueue_disableSensor(e.sensorQueue, e.gyro);
    }
}

void drainSensors(Engine& e) {
    if (!e.sensorQueue) return;
    ASensorEvent ev[16];
    ssize_t n;
    while ((n = ASensorEventQueue_getEvents(e.sensorQueue, ev, 16)) > 0)
        for (ssize_t i = 0; i < n; ++i) {
            if (ev[i].type == ASENSOR_TYPE_ACCELEROMETER) {
                for (int k = 0; k < 3; ++k) e.accSum[k] += ev[i].acceleration.v[k];
                ++e.accCount;
                e.haveAccel = true;
            } else if (ev[i].type == ASENSOR_TYPE_GYROSCOPE) {
                e.gyroZ = ev[i].vector.z;
            }
        }
}

// Display rotation from the activity (sensor axes are fixed to the device, the picture is not).
int queryRotation(Engine& e) {
    if (!e.env) return e.rotation;
    jobject act = e.app->activity->clazz;
    jclass cls = e.env->GetObjectClass(act);
    jmethodID mid = cls ? e.env->GetMethodID(cls, "displayRotation", "()I") : nullptr;
    int r = e.rotation;
    if (mid) r = e.env->CallIntMethod(act, mid);
    if (e.env->ExceptionCheck()) { e.env->ExceptionClear(); r = e.rotation; }
    if (cls) e.env->DeleteLocalRef(cls);
    return (r >= 0 && r <= 3) ? r : e.rotation;
}

// Refresh rate and heat for the speed test. Asked rarely: each is a call into Java.
void queryDevice(Engine& e) {
    if (!e.env) return;
    jobject act = e.app->activity->clazz;
    jclass cls = e.env->GetObjectClass(act);
    if (!cls) return;
    jmethodID hz = e.env->GetMethodID(cls, "displayRefreshRate", "()F");
    if (hz) { const float v = e.env->CallFloatMethod(act, hz); if (!e.env->ExceptionCheck()) e.showcase.platform.refreshHz = v; }
    if (e.env->ExceptionCheck()) e.env->ExceptionClear();
    jmethodID th = e.env->GetMethodID(cls, "thermalStatus", "()I");
    if (th) { const int v = e.env->CallIntMethod(act, th); if (!e.env->ExceptionCheck()) e.showcase.platform.thermal = v; }
    if (e.env->ExceptionCheck()) e.env->ExceptionClear();
    e.env->DeleteLocalRef(cls);
}

// Refresh rates that the display has at its present resolution.
void queryRates(Engine& e) {
    if (!e.env) return;
    jobject act = e.app->activity->clazz;
    jclass cls = e.env->GetObjectClass(act);
    if (!cls) return;
    if (jmethodID mid = e.env->GetMethodID(cls, "displayRefreshRates", "()[F")) {
        auto arr = static_cast<jfloatArray>(e.env->CallObjectMethod(act, mid));
        if (!e.env->ExceptionCheck() && arr) {
            e.showcase.displayRates.resize(size_t(e.env->GetArrayLength(arr)));
            e.env->GetFloatArrayRegion(arr, 0, jsize(e.showcase.displayRates.size()), e.showcase.displayRates.data());
            e.env->DeleteLocalRef(arr);
        }
    }
    if (e.env->ExceptionCheck()) e.env->ExceptionClear();
    e.env->DeleteLocalRef(cls);
}

// Asks the display for a refresh rate. It may refuse (battery saver, a list of the maker): refreshHz tells what came of it.
void askRate(Engine& e, float hz) {
    e.askedHz = hz;
    // Two ways, as neither is heard everywhere: the frame rate of the surface (Android 11), looked up as the app also runs
    // on 9, and the mode of the display that the window prefers.
    // https://developer.android.com/media/optimize/performance/frame-rate
    using SetRate = int32_t (*)(ANativeWindow*, float, int8_t);
    static const SetRate setRate = reinterpret_cast<SetRate>(dlsym(RTLD_DEFAULT, "ANativeWindow_setFrameRate"));
    if (setRate && e.app->window) setRate(e.app->window, hz, 0 /* ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT */);
    if (!e.env) return;
    jobject act = e.app->activity->clazz;
    jclass cls = e.env->GetObjectClass(act);
    if (!cls) return;
    if (jmethodID mid = e.env->GetMethodID(cls, "requestRefreshRate", "(F)V")) e.env->CallVoidMethod(act, mid, hz);
    if (e.env->ExceptionCheck()) e.env->ExceptionClear();
    e.env->DeleteLocalRef(cls);
    e.deviceTimer = 0.5f;  // look soon what it is now
    logf("Display asked for %.0f Hz (surface: %s)", double(hz), setRate ? "yes" : "too old");
}

// Feeds the averaged accelerometer reading of this frame to the app, in the screen frame.
void pushMotion(Engine& e, float dt) {
    if (!e.haveAccel) return;
    if (e.accCount > 0) {
        for (int k = 0; k < 3; ++k) { e.lastAcc[k] = e.accSum[k] / float(e.accCount); e.accSum[k] = 0; }
        e.accCount = 0;
    }
    e.rotationTimer -= dt;
    if (e.rotationTimer <= 0) { e.rotation = queryRotation(e); e.rotationTimer = 0.5f; }
    float ax = e.lastAcc[0], ay = e.lastAcc[1], az = e.lastAcc[2], sx, sy;
    switch (e.rotation) {
        case 1: sx = -ay; sy = ax; break;    // ROTATION_90
        case 2: sx = -ax; sy = -ay; break;
        case 3: sx = ay; sy = -ax; break;    // ROTATION_270
        default: sx = ax; sy = ay; break;
    }
    // effective gravity = minus the specific force the accelerometer reports
    e.showcase.setDeviceMotion(d3::vec3(-sx, -sy, -az), e.gyroZ);
}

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
        e.showcase.setWaterThread(true);
        e.showcaseReady = true;
    }
    e.showcase.showOn(e.sc);
    queryRates(e);
    e.askedHz = 0;  // a new window knows nothing of the old wish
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
                // Ask for ray tracing so a GPU with VK_KHR_ray_query (Adreno 740+) gets the
                // compute backend; enabled only if the whole set is there, else raster only.
                // Using it stays an option: RenderSettings::rayTracing defaults to off.
                cd.rayTracing = true;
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
            enableSensors(e, true);
            e.focused = true;
            e.last = std::chrono::steady_clock::now();
            break;
        case APP_CMD_LOST_FOCUS:
            enableSensors(e, false);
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
    app->activity->vm->AttachCurrentThread(&e.env, nullptr);
    e.sensorManager = ASensorManager_getInstance();
    if (e.sensorManager) {
        e.accel = ASensorManager_getDefaultSensor(e.sensorManager, ASENSOR_TYPE_ACCELEROMETER);
        e.gyro = ASensorManager_getDefaultSensor(e.sensorManager, ASENSOR_TYPE_GYROSCOPE);
        e.sensorQueue = ASensorManager_createEventQueue(e.sensorManager, app->looper, kSensorLooperId, nullptr, nullptr);
        enableSensors(e, true);
    }

    while (true) {
        int events;
        android_poll_source* source = nullptr;
        // Block while there is nothing to draw, otherwise drain events and render.
        int timeout = (e.windowReady && e.focused) ? 0 : -1;
        while (ALooper_pollOnce(timeout, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            drainSensors(e);
            if (app->destroyRequested) {
                app->activity->vm->DetachCurrentThread();
                if (e.showcaseReady) e.showcase.shutdown();
                destroySurface(e);
                if (e.ctxReady) e.ctx.shutdown();
                return;
            }
            timeout = (e.windowReady && e.focused) ? 0 : -1;
        }
        if (!e.windowReady || !e.focused) continue;
        // Rotation can land after the window was created and not every driver tells: a question to the window system,
        // so not in every frame.
        if (!e.needRecreate && ++e.frames % 8 == 0 && e.sc.surfaceChanged()) e.needRecreate = true;
        if (e.needRecreate) {
            vkDeviceWaitIdle(e.ctx.device);
            int w = ANativeWindow_getWidth(app->window), h = ANativeWindow_getHeight(app->window);
            if (e.sc.create(e.ctx, e.surface, uint32_t(w), uint32_t(h)))
                e.showcase.showOn(e.sc);
            e.needRecreate = false;
        }
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - e.last).count();
        e.last = now;
        drainSensors(e);
        pushMotion(e, dt);
        e.deviceTimer -= dt;
        if (e.deviceTimer <= 0) { queryDevice(e); e.deviceTimer = 5.0f; }
        if (const float hz = e.showcase.wantedHz(); hz > 0 && hz != e.askedHz) askRate(e, hz);
        if (!e.showcase.drawTo(e.sc, dt)) e.needRecreate = true;
    }
}
