#include "showcase.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "backends/imgui_impl_vulkan.h"
#include "imgui.h"

using namespace d3;
using namespace d3::gfx;

namespace showcase {

namespace {

const float kSpeeds[] = {0.05f, 0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 4.0f};
const int kSpeedCount = 7;
const float kTimeSpeeds[] = {0.0f, 60.0f, 600.0f, 3600.0f};
const float kWalk = 1.2f;  // m/s at x1
const float kRetry = 8.0f;  // s from a lowered quality to the first look whether it can come back

struct TrEntry { const char* key; const char* en; const char* ru; };
const TrEntry kTr[] = {
    {"settings", "Settings", "Настройки"},
    {"graphics", "Graphics", "Графика"},
    {"optimizer", "Optimizer", "Оптимизатор"},
    {"time", "Time", "Время"},
    {"camera", "Camera", "Камера"},
    {"color", "Color", "Цвет"},
    {"air", "Air", "Воздух"},
    {"info", "Info", "Инфо"},
    {"language", "Language", "Язык"},
    {"preset", "Quality preset", "Уровень качества"},
    {"low", "Low", "Низкий"},
    {"medium", "Medium", "Средний"},
    {"high", "High", "Высокий"},
    {"ultra", "Ultra", "Ультра"},
    {"renderScale", "Render scale", "Масштаб рендера"},
    {"shadows", "Sun shadows", "Тени от Солнца"},
    {"shadowRes", "Shadow map size", "Размер карты теней"},
    {"shadowSamples", "Shadow filter samples", "Выборок фильтра теней"},
    {"skySteps", "Sky integration steps", "Шагов расчёта неба"},
    {"ao", "Ambient occlusion (corners, contacts)", "Затенение в углах и контактах (AO)"},
    {"aoRadius", "AO radius", "Радиус AO"},
    {"aoPower", "AO strength", "Сила AO"},
    {"aoSamples", "AO samples", "Выборок AO"},
    {"taa", "Temporal anti-aliasing (TAA)", "Временное сглаживание (TAA)"},
    {"half", "16 bit arithmetic (test)", "16-битные вычисления (проба)"},
    {"compact", "Compact colour format (faster)", "Сжатый формат цвета (быстрее)"},
    {"aoFull", "AO at full resolution", "AO в полном разрешении"},
    {"lampShadows", "Ceiling lamp shadows", "Тени от люстры"},
    {"ssr", "Screen-space reflections", "Отражения (SSR)"},
    {"planar", "Room reflected in the window", "Отражение комнаты в окне"},
    {"ssrSteps", "Reflection ray steps", "Шагов луча отражений"},
    {"bloom", "Glow around bright lights (bloom)", "Свечение ярких источников (bloom)"},
    {"bloomStrength", "Glow strength", "Сила свечения"},
    {"pile", "Close-up detail: rug fibres", "Детализация вблизи: ворс ковра"},
    {"pileRadius", "Detail radius", "Радиус детализации"},
    {"pileDensity", "Fibre density", "Густота ворса"},
    {"gi", "Bounce light from sun patches", "Отражённый свет от солнечных пятен"},
    {"giStrength", "Bounce light strength", "Сила отражённого света"},
    {"giSamples", "Bounce light samples", "Выборок отражённого света"},
    {"output", "Output (image, rotation)", "Вывод (кадр, поворот)"},
    {"optNote", "When frames are missed, adaptive quality shortens reflection rays, light samples and glass, at last also the "
                "resolution. Now and then the possible FPS is measured for less than a second; with enough of it the quality comes back.",
     "Если кадры не успевают, адаптивное качество сокращает лучи отражений, выборки света и стекло, в конце и разрешение. "
     "Иногда меньше секунды измеряется возможный FPS; если запаса хватает, качество возвращается."},
    {"adaptive", "Adaptive quality", "Адаптивное качество"},
    {"targetFps", "Frame rate", "Частота кадров"},
    {"display", "Display", "Экран"},
    {"reserve", "Possible FPS, measured", "Возможный FPS, измерено"},
    {"adaptLevel", "Current reduction level", "Текущий уровень снижения"},
    {"timeOfDay", "Time of day", "Время суток"},
    {"timeFlow", "Time flow", "Ход времени"},
    {"stopped", "Stopped", "Стоит"},
    {"dayOfYear", "Day of year", "День года"},
    {"latitude", "Latitude", "Широта"},
    {"lamp", "Ceiling lamp", "Люстра"},
    {"auto", "Auto", "Авто"},
    {"on", "On", "Вкл"},
    {"off", "Off", "Выкл"},
    {"exposure", "Exposure", "Экспозиция"},
    {"manual", "Manual", "Ручная"},
    {"ev", "EV100 (manual)", "EV100 (ручная)"},
    {"evComp", "Exposure compensation, EV", "Поправка экспозиции, EV"},
    {"awb", "Auto white balance", "Автобаланс белого"},
    {"awbStrength", "White balance strength", "Сила баланса белого"},
    {"fov", "Field of view", "Угол обзора"},
    {"saturation", "Saturation", "Насыщенность"},
    {"contrast", "Contrast", "Контраст"},
    {"dither", "Dithering", "Дизеринг"},
    {"aerosol", "Air haze (aerosols)", "Дымка (аэрозоли)"},
    {"aerosolNote", "1 = pristine mountain air, 10 = ordinary clear day, 40+ = hazy city.",
     "1 = чистый горный воздух, 10 = обычный ясный день, 40+ = городская дымка."},
    {"adaptLow", "Quality lowered for speed", "Качество снижено ради скорости"},
    {"test", "Speed test", "Тест скорости"},
    {"testStop", "Stop", "Стоп"},
    {"testNote1", "SSR and sky are drawn inside other passes: compare the rows.", "SSR и небо рисуются внутри других проходов: сравнивайте строки."},
    {"testNote2", "Full load: frames are not held back by the display, FPS is what is possible. * on its own thread / not in the total.",
     "Полная нагрузка: экран кадры не держит, FPS - сколько возможно. * в своём потоке / не входит в сумму."},
    {"fps", "FPS", "Кадров/с"},
    {"frame", "Frame time", "Время кадра"},
    {"gpu", "GPU", "Видеокарта"},
    {"resolution", "Render resolution", "Разрешение рендера"},
    {"sunElev", "Sun elevation", "Высота Солнца"},
    {"indirect", "Room interreflection", "Отражённый свет в комнате"},
    {"hud", "Show info overlay", "Показывать инфо на экране"},
    {"close", "Close", "Закрыть"},
    {"water", "Water", "Вода"},
    {"viewTilt", "Camera tilt in gyro mode", "Наклон камеры в режиме гироскопа"},
    {"tint", "Water colour strength", "Насыщенность цвета воды"},
    {"drops", "Drops in flight", "Капель в полёте"},
    {"gyro", "Gyro", "Гироскоп"},
    {"fly", "Fly", "Полёт"},
    {"splash", "Splash", "Всплеск"},
    {"reset", "Calm", "Успокоить"},
    {"sensitivity", "Motion sensitivity", "Чувствительность к движению"},
    {"waterNote", "Gyro mode: the phone is the tray. Hold it flat, screen up, then tilt, shake, swing or toss it - "
                  "the water follows. Touch the water to poke it.",
     "Режим гироскопа: телефон и есть ёмкость. Держите его горизонтально экраном вверх, наклоняйте, трясите, "
     "водите по кругу или подбрасывайте - вода повторяет движение. Касание толкает воду."},
    {"noSensors", "No motion sensors here: a demo motion is played.", "Датчиков движения нет: проигрывается демо-движение."},
    {"depthMm", "depth, mm", "глубина, мм"},
    {"waterVolume", "Water volume", "Объём воды"},
    {"waveSpeed", "Fastest flow", "Макс. скорость потока"},
    {"flux", "Indirect light from Flux (follows sun and lamp)", "Непрямой свет Flux (следует за солнцем и лампой)"},
    {"glass", "Glass bends the picture", "Стекло преломляет картинку"},
    {"glassFlat", "No (flat)", "Нет (плоское)"},
    {"glassPhone", "Phone", "Телефон"},
    {"glassProbe", "Surroundings for glass, size", "Окружение для стекла, размер"},
    {"rt", "Ray tracing", "Трассировка лучей"},
    {"rtNo", "not supported here", "здесь не поддерживается"},
    {"rtShadows", "Ray traced sun shadows", "Тени от Солнца лучами"},
    {"rtDispersion", "Dispersion (colour fringes)", "Дисперсия (цветные каймы)"},
    {"rtDispOff", "Off", "Выкл"},
    {"rtDisp1", "Fast (differential)", "Быстрая (дифференциальная)"},
    {"rtDisp3", "3 paths (reference)", "3 пути (эталон)"},
    {"rtBounces", "Glass/water interfaces per ray", "Границ стекла/воды на луч"},
    {"rtBackend", "Ray tracing method", "Способ трассировки"},
};

}  // namespace

const char* App::tr(const char* key) const {
    for (const TrEntry& e : kTr)
        if (std::strcmp(e.key, key) == 0) return lang == Lang::Ru ? e.ru : e.en;
    return key;
}

static bool g_showHud = true;

bool App::init(Context& ctx, VkFormat outFormat, VkImageLayout outLayout, float uiScale, const char* fontPath,
               uint32_t outputImageCount) {
    ctx_ = &ctx;
    uiScale_ = uiScale;
    gpuName = ctx.deviceName;
    if (modelOnly.empty()) buildVoid(scene_);
    else buildModelStudio(scene_, modelOnly);
    if (!renderer_.init(ctx, scene_, outFormat, outLayout)) return false;
    // Default preset by GPU class: flagship Adreno (7xx/8xx) and desktop GPUs start on
    // High, other mobile GPUs on Medium. The scene is small; the cost is per pixel, so the
    // presets mostly trade resolution and sample counts.
    bool mobileGpu = ctx.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    bool flagshipAdreno = false;
    if (const char* a = std::strstr(ctx.props.deviceName, "Adreno")) {
        int model = 0;
        for (const char* c = a; *c; ++c)
            if (*c >= '0' && *c <= '9') { model = std::atoi(c); break; }
        flagshipAdreno = model >= 730;
    }
    applyPreset((flagshipAdreno || !mobileGpu) ? 2 : 1);
#ifdef D3_HAVE_FLUX
    {
        FluxOptions fo;
        if (fluxCells ? fluxCells < 64 : (mobileGpu && !flagshipAdreno)) { fo.cells = 32; fo.cellSize = 0.25f; fo.budget = 350; }
        flux_ = makeFluxVolume(scene_, fo);
        renderer_.setIndirectVolume(flux_.get());
    }
#endif
    camera.pos = vec3(6.62f, 1.06f, 7.05f);
    camera.yaw = 0.70f;
    camera.pitch = -0.52f;
    hasWater_ = !scene_.waters.empty() && modelOnly.empty();
    if (hasWater_) {
        const WaterBody& wb = scene_.waters[0];
        phys::WaterTankDesc td;
        td.sizeX = wb.sizeX; td.sizeZ = wb.sizeZ; td.nx = int(wb.nx); td.nz = int(wb.nz);
        td.restDepth = wb.restDepth;
        td.wallHeight = 0.088f;
        water_.init(td);
        tankCenter_ = transformPoint(wb.placement, vec3(0, 0, 0));
        baseAbsorption_ = wb.absorption;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 14.0f;
    st.FrameRounding = 8.0f;
    st.GrabRounding = 8.0f;
    st.ScrollbarSize = 18.0f;
    st.GrabMinSize = 22.0f;
    st.FramePadding = ImVec2(10, 8);
    st.ItemSpacing = ImVec2(10, 10);
    st.Colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.07f, 0.09f, 0.88f);
    st.ScaleAllSizes(uiScale);
    if (fontPath) io.Fonts->AddFontFromFileTTF(fontPath, 18.0f * uiScale);
    else {
        ImFontConfig cfg;
        cfg.SizePixels = 13.0f * uiScale;
        io.Fonts->AddFontDefault(&cfg);
    }

    ImGui_ImplVulkan_InitInfo ii{};
    ii.ApiVersion = VK_API_VERSION_1_1;
    ii.Instance = ctx.instance;
    ii.PhysicalDevice = ctx.physical;
    ii.Device = ctx.device;
    ii.QueueFamily = ctx.queueFamily;
    ii.Queue = ctx.queue;
    ii.DescriptorPoolSize = 16;
    ii.RenderPass = renderer_.finalRenderPass();
    ii.MinImageCount = 2;
    ii.ImageCount = std::max(2u, outputImageCount);
    ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    if (!ImGui_ImplVulkan_Init(&ii)) return false;
    imguiReady_ = true;
    return true;
}

std::string App::fluxInfo() const {
#ifdef D3_HAVE_FLUX
    if (flux_) {
        const FluxVolumeStats f = flux_->stats();
        char b[256];
        std::snprintf(b, sizeof b, "%s, %d meshes, %d triangles, %d materials, %d skipped, settle %.0f ms, update %.2f ms, update + upload %.2f ms, %.1f MB",
                      renderer_.stats().fluxActive ? "on" : "off", f.meshes, f.triangles, f.materials, f.skipped, double(f.settleMs), double(f.updateMs),
                      double(renderer_.stats().fluxCpuMs), double(f.bytes) / 1048576);
        return b;
    }
#endif
    return {};
}

void App::shutdown() {
    water_.setThreaded(false);
    if (!ctx_) return;
    vkDeviceWaitIdle(ctx_->device);
    if (imguiReady_) {
        ImGui_ImplVulkan_Shutdown();
        ImGui::DestroyContext();
        imguiReady_ = false;
    }
    renderer_.shutdown();
    ctx_ = nullptr;
}

void App::applyPreset(int p) {
    qualityPreset_ = p;
    RenderSettings& r = settings;
    // This scene has no rugs, no ceiling lamp and no window pane, and the one-bounce sun
    // gather adds almost nothing in an empty grey box: those passes stay off everywhere.
    r.gi = false; r.lampShadows = false; r.pileDetail = false; r.planarReflection = false; r.lampMode = 2; r.taa = true;
    r.compactFrame = p < 3;
    switch (p) {
        case 0:  // Low: weak phones
            r.renderScale = 0.5f; r.shadowResolution = 1024; r.shadowSamples = 6; r.skySteps = 10;
            r.glassQuality = 1; r.glassProbeSize = 64; r.glassProbeInterval = 2;
            r.ao = false; r.aoFullRes = false; r.ssr = false; r.bloom = false;
            break;
        case 1:  // Medium: mid-range phones
            r.renderScale = 0.65f; r.shadowResolution = 1024; r.shadowSamples = 8; r.skySteps = 12;
            r.glassQuality = 1; r.glassProbeSize = 64; r.glassProbeInterval = 2;
            r.ao = true; r.aoFullRes = false; r.aoSamples = 6; r.ssr = false; r.bloom = true;
            break;
        case 2:  // High: flagship phones
            r.renderScale = 0.8f; r.shadowResolution = 2048; r.shadowSamples = 10; r.skySteps = 16;
            r.glassQuality = 2; r.glassProbeSize = 128; r.glassProbeInterval = 1;
            r.ao = true; r.aoFullRes = false; r.aoSamples = 8; r.ssr = true; r.ssrSteps = 16; r.bloom = true;
            break;
        default:  // Ultra: desktop GPUs, screenshots
            r.renderScale = 1.0f; r.shadowResolution = 4096; r.shadowSamples = 16; r.skySteps = 24;
            r.glassQuality = 3; r.glassProbeSize = 256; r.glassProbeInterval = 1;
            r.ao = true; r.aoFullRes = false; r.aoSamples = 16; r.ssr = true; r.ssrSteps = 40; r.bloom = true;
            break;
    }
    // Never shade more than ~1080 lines: beyond that a phone screen shows no difference.
    if (p < 3 && logicalH_ > 0) r.renderScale = std::min(r.renderScale, 1080.0f / float(std::min(logicalW_, logicalH_)) );
    if (logicalW_) renderer_.resize(logicalW_, logicalH_, settings.renderScale, settings.aoFullRes);
    adaptLevel_ = heldLevel_ = 0;
    forgetReserve();
}

void App::applyAdaptLevel(int level) {
    if (adaptLevel_ == 0 && level > 0) adaptBase_ = settings;  // remember what the user chose
    RenderSettings& r = settings;
    if (adaptLevel_ > 0 || level > 0) {
        const RenderSettings& b = adaptBase_;
        float k = 1.0f - 0.2f * float(level);  // 1, 0.8, 0.6, 0.4, 0.2
        r.pileRadius = b.pileRadius * std::max(0.35f, k);
        r.pileDensity = b.pileDensity * std::max(0.5f, 1.0f - 0.12f * float(level));
        r.ssrSteps = std::max(12, int(float(b.ssrSteps) * std::max(0.4f, k)));
        r.giSamples = std::max(16, int(float(b.giSamples) * std::max(0.35f, k)));
        r.aoSamples = std::max(6, int(float(b.aoSamples) * std::max(0.5f, k)));
        r.shadowSamples = std::max(8, int(float(b.shadowSamples) * std::max(0.5f, k)));
        r.ssr = b.ssr && level < 2;
        r.bloom = b.bloom && level < 4;
        r.glassQuality = level >= 3 ? std::min(b.glassQuality, 1) : (level >= 1 ? std::min(b.glassQuality, 2) : b.glassQuality);
        r.glassProbeInterval = b.glassProbeInterval * (level >= 2 ? 2 : 1);
        // last resort: resolution (a one-frame hitch when it changes)
        float rs = b.renderScale * (level >= 4 ? 0.7f : (level >= 3 ? 0.85f : 1.0f));
        if (rs != r.renderScale) {
            r.renderScale = rs;
            if (logicalW_) renderer_.resize(logicalW_, logicalH_, r.renderScale, r.aoFullRes);
        }
    }
    adaptLevel_ = level;
}

void App::setOutputs(const std::vector<VkImageView>& views, uint32_t physW, uint32_t physH, int transform, int hidden) {
    const uint32_t oldW = logicalW_, oldH = logicalH_;
    physW_ = physW;
    physH_ = physH;
    transform_ = transform;
    bool swap = transform == 1 || transform == 3;
    logicalW_ = swap ? physH : physW;
    logicalH_ = swap ? physW : physH;
    const bool resized = logicalW_ != oldW || logicalH_ != oldH;
    if (!presetSized_) { presetSized_ = true; applyPreset(qualityPreset_); }
    renderer_.resize(logicalW_, logicalH_, settings.renderScale, settings.aoFullRes);
    renderer_.setOutputs(views, physW, physH, transform, hidden);
    if (test_.running() && resized) testCase();  // the phone was turned: measure this case anew
    if (imguiReady_) ImGui_ImplVulkan_SetMinImageCount(2);
}

// ---- Frames on a display, reserve, frame rate ----

void App::showOn(const Swapchain& sc) {
    setOutputs(sc.views, sc.extent.width, sc.extent.height, sc.transform, sc.hidden() ? int(sc.images.size()) : -1);
}

bool App::hideNext() const {
    const float since = std::chrono::duration<float>(std::chrono::steady_clock::now() - lastShown_).count();
    if (test_.running()) return test_.fullLoad() && since < 0.1f;
    return reserve_.running && since < 0.025f;
}

bool App::drawTo(Swapchain& sc, float dt) {
    using Clock = std::chrono::steady_clock;
    hasDisplay_ = true;
    const bool measuring = test_.running() || reserve_.running;
    if (measuring != sc.hidden()) {
        sc.setHidden(measuring);
        showOn(sc);
    }
    // A display faster than the wanted rate: FIFO alone would run at the rate of the display.
    if (!measuring && (platform.refreshHz > 0 ? platform.refreshHz > float(frameRate()) * 1.15f : rateMode_ > 0)) {
        const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / frameRate()));
        const Clock::time_point now = Clock::now();
        if (nextStart_ > now + period || nextStart_ + period < now) nextStart_ = now;
        std::this_thread::sleep_until(nextStart_);
        nextStart_ += period;
    }
    const bool hide = measuring && hideNext();
    uint32_t image = 0, slot = 0;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (!sc.acquire(image, cmd, slot, hide)) return false;
    if (!hide) lastShown_ = Clock::now();
    platform.gpuWaitMs = sc.gpuWaitMs;
    platform.imageWaitMs = sc.imageWaitMs;
    platform.submitMs = sc.submitMs;
    platform.rebuilds = sc.builds;
    outputCmd = sc.outputCmd;
    frame(cmd, slot, image, dt);
    return sc.submitAndPresent();
}

int App::baseRate() const {
    int best = 0, least = 0;
    for (float r : displayRates) {
        const int hz = int(std::lround(r));
        if (hz <= 61) best = std::max(best, hz);
        least = least ? std::min(least, hz) : hz;
    }
    return best >= 50 ? best : least ? least : 60;
}

float App::targetFps() const {
    const float want = float(frameRate());
    return platform.refreshHz > 0 ? std::min(want, platform.refreshHz) : want;
}

void App::measureReserve(float dt) {
    using Clock = std::chrono::steady_clock;
    if (settingsOpen != wasOpen_ && !test_.running()) {
        wasOpen_ = settingsOpen;
        if (settingsOpen) {
            heldLevel_ = adaptLevel_;
            applyAdaptLevel(0);
        } else {
            applyAdaptLevel(adaptive_ ? heldLevel_ : 0);
            forgetReserve();  // maybe other settings now
            changed_ = 0;
        }
    }
    if (!hasDisplay_ || test_.running() || testShown_ || settingsOpen) { reserve_.running = false; return; }
    const Clock::time_point now = Clock::now();
    auto since = [&](Clock::time_point t) { return std::chrono::duration<float>(now - t).count(); };
    if (!reserve_.running) {
        for (float& a : levelAge_) a += dt;
        reserve_.wait -= dt;
        const float most = displayRates.empty() ? 0.0f : *std::max_element(displayRates.begin(), displayRates.end());
        const bool forRate = rateMode_ == 0 && most > float(baseRate()) * 1.15f;
        if (reserve_.wait > 0 || !(forRate || adaptLevel_ > 0)) return;
        reserve_.running = true;
        reserve_.frames = -1;  // not begun to count
        reserve_.start = now;
        return;
    }
    if (reserve_.frames < 0) {
        if (since(reserve_.start) < 0.4f) return;  // until the clocks are up
        reserve_.from = now;
        reserve_.frames = 0;
        return;
    }
    ++reserve_.frames;
    if (since(reserve_.from) < 0.4f) return;
    reserve_.fps = float(reserve_.frames) / since(reserve_.from);
    reserve_.running = false;
    reserve_.known = true;
    const int level = adaptLevel_;
    useReserve();
    logf("Reserve: %.0f frames per second possible at level %d; now level %d, %d Hz", double(reserve_.fps), level, adaptLevel_, frameRate());
}

void App::forgetReserve() {
    reserve_.known = false;
    reserve_.wait = 1.0f;
    retry_ = kRetry;
    justRaised_ = false;
    for (float& f : levelFps_) f = 0;
}

// What follows from the measured reserve: first the quality comes back, then the rate goes up.
void App::useReserve() {
    const float enough = targetFps() * 1.1f;
    levelFps_[adaptLevel_] = reserve_.fps;
    levelAge_[adaptLevel_] = 0;
    changed_ = 0;
    if (justRaised_ && reserve_.fps < enough) {  // not as good as hoped: back, and not again so soon
        justRaised_ = false;
        applyAdaptLevel(adaptLevel_ + 1);
        reserve_.wait = retry_;
        retry_ = std::min(retry_ * 2.0f, 120.0f);
        return;
    }
    justRaised_ = false;
    if (adaptLevel_ > 0) {
        // The better level counts as a quarter dearer, unless it was measured itself in the last two minutes.
        const int up = adaptLevel_ - 1;
        const float there = levelFps_[up] > 0 && levelAge_[up] < 120.0f ? levelFps_[up] : reserve_.fps / 1.25f;
        if (there >= enough) {
            applyAdaptLevel(up);
            justRaised_ = true;
            reserve_.wait = 0.5f;
        } else {
            reserve_.wait = retry_;
            retry_ = std::min(retry_ * 2.0f, 120.0f);
        }
        return;
    }
    retry_ = kRetry;
    reserve_.wait = 300.0f;  // for a higher rate, should the phone be cooler then
    if (rateMode_ != 0) return;
    // A quarter more than needed: a phone does not hold its highest clocks for long, and other work wants its share.
    autoRate_ = baseRate();
    for (float r : displayRates)
        if (reserve_.fps >= r * 1.25f) autoRate_ = std::max(autoRate_, int(std::lround(r)));
}

// Down when frames are missed for a second. Up only by a measured reserve: under the pace of the display neither the frame
// rate (never above it) nor the time of the graphics card (its clock is just as low as it can be) tells of any.
void App::adapt(float dt) {
    if (dt <= 0) return;
    const float target = targetFps(), gpu = renderer_.stats().gpuMs;
    gpuSmoothed_ += (gpu - gpuSmoothed_) * 0.05f;
    changed_ += dt;
    slowFor_ = fpsSmoothed_ < target * 0.93f ? slowFor_ + dt : 0.0f;  // one hitch is over sooner than a second
    if (changed_ < 1.5f || slowFor_ < 1.0f) return;
    slowFor_ = 0;
    if (rateMode_ == 0 && autoRate_ > baseRate()) {  // the rate goes before the quality
        int next = baseRate();
        for (float r : displayRates)
            if (const int hz = int(std::lround(r)); hz < autoRate_) next = std::max(next, hz);
        autoRate_ = next;
        reserve_.wait = 120.0f;
    } else if (adaptive_ && adaptLevel_ < 4 && (!ctx_->timestamps || gpuSmoothed_ > 750.0f / target)) {
        // When frames are missed the clock is up and the time can be trusted: below three quarters of a frame it is not the
        // graphics card that is late, and fewer samples would help nobody.
        applyAdaptLevel(adaptLevel_ + 1);
        justRaised_ = false;
        reserve_.wait = retry_;
    } else {
        return;
    }
    changed_ = 0;
}

void App::layout() {
    float s = uiScale_;
    float m = 24.0f * s;
    stickR_ = std::min(logicalW_, logicalH_) * 0.15f + 10.0f * s;
    stickCx_ = m + stickR_ + 10 * s;
    stickCy_ = logicalH_ - m - stickR_;
    gearR_ = 26.0f * s;
    gearX_ = logicalW_ - m - gearR_;
    gearY_ = m + gearR_;
    speedBtns_.clear();
    float bw = 52.0f * s, bh = 36.0f * s, gap = 6.0f * s;
    float total = kSpeedCount * bw + (kSpeedCount - 1) * gap;
    float x0 = std::max(m, stickCx_ - total * 0.5f);
    float y = stickCy_ - stickR_ - 16.0f * s - bh;
    for (int i = 0; i < kSpeedCount; ++i) speedBtns_.push_back({x0 + i * (bw + gap), y, bw, bh});
    testBtn_ = {16.0f * s, 64.0f * s, 150.0f * s, 44.0f * s};  // below the two lines of the info overlay
    // Water controls: bottom right
    float ww = 132.0f * s, wh = 52.0f * s, wg = 10.0f * s;
    gyroBtn_ = {logicalW_ - m - ww, logicalH_ - m - wh, ww, wh};
    splashBtn_ = {gyroBtn_.x - wg - ww, gyroBtn_.y, ww, wh};
    resetBtn_ = {splashBtn_.x - wg - ww, gyroBtn_.y, ww, wh};
}

void App::touchDown(int id, float x, float y) {
    Touch t;
    t.id = id;
    t.x = t.sx = x;
    t.y = t.sy = y;
    ImGuiIO& io = ImGui::GetIO();
    auto inside = [&](const Btn& b) { return b.w > 0 && x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h; };
    if (test_.running() || testShown_) {  // only its own button: the gesture for a screenshot must not close the table
        if (test_.running() && inside(testBtn_)) testEnd(false);
        else if (testShown_ && inside(testCloseBtn_)) testShown_ = false;
        return;
    }
    const float* r = settingsRect_;
    if (settingsOpen && x >= r[0] && y >= r[1] && x <= r[0] + r[2] && y <= r[1] + r[3]) {
        t.role = 3;
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, true);
    } else if (std::hypot(x - gearX_, y - gearY_) < gearR_ * 1.6f) {
        settingsOpen = !settingsOpen;
        t.role = 0;
    } else {
        t.role = 0;
        const auto& in = inside;
        if (in(testBtn_)) { startSpeedTest(); return; }
        if (hasWater_ && in(gyroBtn_)) { setGyroMode(!gyroMode_); t.role = -1; }
        else if (hasWater_ && in(splashBtn_)) { splash(); t.role = -1; }
        else if (hasWater_ && in(resetBtn_)) { water_.reset(); t.role = -1; }
        else if (gyroMode_) {
            t.role = 4;  // finger in the water
            pokeAtScreen(x, y, 0.012f);
        } else {
            for (int i = 0; i < int(speedBtns_.size()); ++i)
                if (in(speedBtns_[i])) { speedIndex_ = i; t.role = -1; }
            if (t.role == 0) t.role = (x < logicalW_ * 0.45f && y > logicalH_ * 0.35f) ? 1 : 2;
        }
    }
    touches_.push_back(t);
}

void App::touchMove(int id, float x, float y) {
    for (Touch& t : touches_) {
        if (t.id != id) continue;
        float dx = x - t.x, dy = y - t.y;
        t.x = x;
        t.y = y;
        if (t.role == 2) mouseLook(dx, dy);
        if (t.role == 4 && pokeCooldown_ <= 0 && std::hypot(dx, dy) > 0.5f) pokeAtScreen(x, y, 0.006f);
        if (t.role == 3) {
            ImGuiIO& io = ImGui::GetIO();
            io.AddMousePosEvent(x, y);
            // Drag-to-scroll inside the panel when not dragging a widget.
            if (!ImGui::IsAnyItemActive()) io.AddMouseWheelEvent(0.0f, dy / (28.0f * uiScale_));
        }
    }
}

void App::touchUp(int id) {
    for (size_t i = 0; i < touches_.size(); ++i) {
        if (touches_[i].id != id) continue;
        if (touches_[i].role == 3) ImGui::GetIO().AddMouseButtonEvent(0, false);
        touches_.erase(touches_.begin() + long(i));
        return;
    }
}

void App::mouseLook(float dx, float dy) {
    if (gyroMode_) return;
    float k = 0.0042f / std::max(uiScale_ * 0.6f, 1.0f);
    camera.yaw -= dx * k;
    camera.pitch = clampf(camera.pitch - dy * k, -1.5f, 1.5f);
}

void App::mouseWheel(float d) { ImGui::GetIO().AddMouseWheelEvent(0.0f, d); }

void App::setGyroMode(bool on) {
    if (on == gyroMode_ || !hasWater_) return;
    gyroMode_ = on;
    if (on) {
        freeCamera_ = camera;
    } else {
        camera = freeCamera_;
    }
    renderer_.resetHistory();
}

void App::splash() {
    if (!hasWater_) return;
    const auto& d = water_.desc();
    water_.poke(d.sizeX * 0.18f * std::sin(simTime_ * 7.0f), d.sizeZ * 0.15f * std::cos(simTime_ * 5.0f), 0.035f, 0.03f);
    kick_ = vec3(2.5f * std::cos(simTime_ * 3.0f), 0, 1.5f * std::sin(simTime_ * 3.0f));
}

void App::pokeAtScreen(float x, float y, float depth) {
    if (!hasWater_ || logicalW_ == 0) return;
    // ray through the touched pixel, intersected with the resting water surface
    float aspect = float(logicalW_) / float(logicalH_), th = std::tan(camera.fovY * 0.5f);
    vec3 f = camera.forward(), r = normalize(cross(f, camera.up)), u = cross(r, f);
    vec3 dir = f + r * ((x / float(logicalW_) * 2.0f - 1.0f) * th * aspect) - u * ((y / float(logicalH_) * 2.0f - 1.0f) * th);
    const auto& d = water_.desc();
    float planeY = tankCenter_.y + d.restDepth;
    if (dir.y > -1e-4f) return;
    vec3 hit = camera.pos + dir * ((planeY - camera.pos.y) / dir.y);
    float tx = hit.x - tankCenter_.x, tz = hit.z - tankCenter_.z;
    if (std::fabs(tx) > d.sizeX * 0.5f || std::fabs(tz) > d.sizeZ * 0.5f) return;
    water_.poke(tx, tz, 0.016f, depth);
    pokeCooldown_ = 0.04f;
}

void App::stepWater(float dt) {
    if (!hasWater_) return;
    simTime_ += dt;
    pokeCooldown_ -= dt;
    vec3 g(0, -9.81f, 0);
    float yaw = 0;
    if (gyroMode_) {
        if (haveSensors_) {
            // screen frame -> tray frame: tray +X = screen right, tray +Y = out of the screen, tray +Z = screen down
            vec3 s = devGravity_;
            g = vec3(s.x * sensitivity_, s.z, -s.y * sensitivity_);
            yaw = devYawRate_;
        } else {
            // no sensors (desktop): a slow swirl of the tray so there is something to see
            float t = simTime_;
            g = vec3(0.7f * std::sin(t * 2.3f) + 0.3f * std::sin(t * 5.1f), -9.81f, 0.5f * std::cos(t * 1.9f));
        }
    } else {
        // The tray stands on the table: now and then something disturbs it a little.
        idleTimer_ -= dt;
        if (idleTimer_ <= 0) {
            float a = simTime_ * 12.9898f;
            const auto& d = water_.desc();
            water_.poke(d.sizeX * 0.4f * std::sin(a), d.sizeZ * 0.35f * std::sin(a * 1.7f), 0.02f, 0.006f);
            idleTimer_ = 3.5f + 2.0f * (0.5f + 0.5f * std::sin(a * 3.1f));
        }
    }
    g += kick_;
    kick_ = kick_ * std::exp(-dt * 9.0f);
    water_.advance(dt, g, yaw);
    renderer_.updateWater(water_.depth().data(), water_.depth().size());
    dropBuf_.clear();
    for (const phys::Droplet& dr : water_.droplets()) {
        if (dropBuf_.size() >= Renderer::kMaxDroplets * 4) break;
        dropBuf_.insert(dropBuf_.end(), {dr.p.x, dr.p.y, dr.p.z, dr.r});
    }
    renderer_.updateDroplets(dropBuf_.data(), dropBuf_.size() / 4);
    scene_.waters[0].absorption = baseAbsorption_ * tint_;
    if (gyroMode_) {
        // Camera above the tray, leaning towards the near (bottom-of-screen) side so the
        // height of the waves and the flying drops read; the whole tray stays in view.
        const auto& d = water_.desc();
        float aspect = logicalH_ ? float(logicalW_) / float(logicalH_) : 2.0f;
        float fov = 38.0f * kDegToRad, tilt = viewTilt_ * kDegToRad;
        tankViewHalfH_ = std::max(d.sizeZ * 0.5f + 0.02f, (d.sizeX * 0.5f + 0.02f) / aspect);
        float dist = tankViewHalfH_ / std::tan(fov * 0.5f) * (1.0f + 0.55f * std::sin(tilt)) + d.wallHeight * 0.5f;
        vec3 target = tankCenter_ + vec3(0, d.restDepth, 0);
        camera.pos = target + vec3(0, std::cos(tilt), std::sin(tilt)) * dist;
        vec3 f = normalize(target - camera.pos);
        camera.yaw = std::atan2(f.x, f.z);
        camera.pitch = std::asin(clampf(f.y, -1.0f, 1.0f));
        camera.up = vec3(0, 0, -1);
        camera.fovY = fov;
    }
}

void App::drawWaterUi() {
    if (!hasWater_) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float s = uiScale_;
    auto button = [&](const Btn& b, const char* label, bool sel) {
        dl->AddRectFilled(ImVec2(b.x, b.y), ImVec2(b.x + b.w, b.y + b.h), sel ? IM_COL32(90, 150, 255, 215) : IM_COL32(20, 22, 28, 170),
                          10.0f * s);
        ImVec2 ts = ImGui::CalcTextSize(label);
        dl->AddText(ImVec2(b.x + (b.w - ts.x) * 0.5f, b.y + (b.h - ts.y) * 0.5f), IM_COL32(255, 255, 255, 235), label);
    };
    button(gyroBtn_, tr(gyroMode_ ? "fly" : "gyro"), gyroMode_);
    button(splashBtn_, tr("splash"), false);
    button(resetBtn_, tr("reset"), false);
    if (!gyroMode_) return;
    // Side view of the tray: where the water stands high. Bottom left.
    water_.profileX(profMax_, profMean_);
    const auto& d = water_.desc();
    float m = 24.0f * s, w = std::min(logicalW_ * 0.30f, 330.0f * s), h = w * 0.34f;
    float x0 = m, y0 = logicalH_ - m - h;
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), IM_COL32(12, 14, 18, 175), 10.0f * s);
    float pad = 10.0f * s, ix0 = x0 + pad, ix1 = x0 + w - pad, iy1 = y0 + h - pad, ih = h - 2 * pad - 14.0f * s;
    auto Y = [&](float depth) { return iy1 - clampf(depth / d.wallHeight, 0.0f, 1.0f) * ih; };
    int n = int(profMax_.size());
    for (int pass = 0; pass < 2; ++pass) {
        const std::vector<float>& p = pass ? profMean_ : profMax_;
        ImU32 col = pass ? IM_COL32(70, 150, 235, 235) : IM_COL32(130, 190, 250, 110);
        for (int i = 0; i + 1 < n; ++i) {
            float xa = ix0 + (ix1 - ix0) * float(i) / float(n - 1), xb = ix0 + (ix1 - ix0) * float(i + 1) / float(n - 1);
            dl->AddQuadFilled(ImVec2(xa, iy1), ImVec2(xa, Y(p[size_t(i)])), ImVec2(xb, Y(p[size_t(i + 1)])), ImVec2(xb, iy1), col);
        }
    }
    float yr = Y(d.restDepth);
    for (float xx = ix0; xx < ix1; xx += 10.0f * s) dl->AddLine(ImVec2(xx, yr), ImVec2(std::min(xx + 5.0f * s, ix1), yr), IM_COL32(255, 255, 255, 120), 1.5f * s);
    // glass walls and bottom
    ImU32 gc = IM_COL32(220, 235, 240, 210);
    dl->AddLine(ImVec2(ix0, Y(d.wallHeight)), ImVec2(ix0, iy1), gc, 2.5f * s);
    dl->AddLine(ImVec2(ix1, Y(d.wallHeight)), ImVec2(ix1, iy1), gc, 2.5f * s);
    dl->AddLine(ImVec2(ix0, iy1), ImVec2(ix1, iy1), gc, 2.5f * s);
    float hi = 0;
    for (float v : profMax_) hi = std::max(hi, v);
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s: %.0f / %.0f", tr("depthMm"), hi * 1000.0f, d.wallHeight * 1000.0f);
    dl->AddText(ImVec2(x0 + pad, y0 + 4.0f * s), IM_COL32(255, 255, 255, 215), buf);
}

void App::updateCamera(float dt) {
    stickX_ = stickY_ = 0;
    if (gyroMode_) return;
    camera.up = vec3(0, 1, 0);
    for (const Touch& t : touches_)
        if (t.role == 1) {
            float dx = (t.x - stickCx_) / stickR_, dy = (t.y - stickCy_) / stickR_;
            float l = std::hypot(dx, dy);
            if (l > 1) { dx /= l; dy /= l; }
            stickX_ = dx;
            stickY_ = dy;
        }
    float fwd = -stickY_ + keyMove_.z, right = stickX_ + keyMove_.x, up = keyMove_.y;
    float mag = std::min(1.0f, std::hypot(fwd, right));
    // Fine control near the centre: speed grows with the 1.6 power of the deflection.
    float gain = mag > 0 ? std::pow(mag, 1.6f) / mag : 0.0f;
    float speed = kWalk * kSpeeds[speedIndex_];
    vec3 f = camera.forward();
    vec3 r = normalize(cross(f, vec3(0, 1, 0)));
    camera.pos += (f * fwd + r * right) * (gain * speed * dt) + vec3(0, 1, 0) * (up * speed * dt);
}

void App::drawOverlay() {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float s = uiScale_;
    drawWaterUi();
    // Stick
    if (!gyroMode_) {
    dl->AddCircleFilled(ImVec2(stickCx_, stickCy_), stickR_, IM_COL32(255, 255, 255, 28), 64);
    dl->AddCircle(ImVec2(stickCx_, stickCy_), stickR_, IM_COL32(255, 255, 255, 90), 64, 2.0f * s);
    float kx = stickCx_ + stickX_ * stickR_, ky = stickCy_ + stickY_ * stickR_;
    dl->AddCircleFilled(ImVec2(kx, ky), stickR_ * 0.36f, IM_COL32(255, 255, 255, 120), 48);
    // Speed multiplier
    for (int i = 0; i < int(speedBtns_.size()); ++i) {
        const Btn& b = speedBtns_[i];
        bool sel = i == speedIndex_;
        dl->AddRectFilled(ImVec2(b.x, b.y), ImVec2(b.x + b.w, b.y + b.h),
                          sel ? IM_COL32(90, 150, 255, 200) : IM_COL32(20, 22, 28, 150), 8.0f * s);
        char buf[16];
        std::snprintf(buf, sizeof buf, "x%g", kSpeeds[i]);
        ImVec2 ts = ImGui::CalcTextSize(buf);
        dl->AddText(ImVec2(b.x + (b.w - ts.x) * 0.5f, b.y + (b.h - ts.y) * 0.5f), IM_COL32(255, 255, 255, 230), buf);
    }
    }
    // Gear
    ImU32 gc = settingsOpen ? IM_COL32(90, 150, 255, 230) : IM_COL32(255, 255, 255, 200);
    dl->AddCircleFilled(ImVec2(gearX_, gearY_), gearR_, IM_COL32(20, 22, 28, 150), 48);
    for (int i = 0; i < 8; ++i) {
        float a = i * kPi / 4;
        ImVec2 p0(gearX_ + std::cos(a) * gearR_ * 0.45f, gearY_ + std::sin(a) * gearR_ * 0.45f);
        ImVec2 p1(gearX_ + std::cos(a) * gearR_ * 0.78f, gearY_ + std::sin(a) * gearR_ * 0.78f);
        dl->AddLine(p0, p1, gc, 4.0f * s);
    }
    dl->AddCircle(ImVec2(gearX_, gearY_), gearR_ * 0.5f, gc, 32, 3.0f * s);
    dl->AddCircleFilled(ImVec2(gearX_, gearY_), gearR_ * 0.2f, gc, 24);
    // HUD
    if (g_showHud) {
        const FrameStats& st = renderer_.stats();
        int hh = int(settings.timeOfDayHours), mm = int((settings.timeOfDayHours - hh) * 60), ss = int(((settings.timeOfDayHours - hh) * 60 - mm) * 60);
        char buf[160];
        std::snprintf(buf, sizeof buf, "%.0f %s  %.1f ms   %02d:%02d:%02d   sun %.1f deg", fpsSmoothed_, tr("fps"), frameMs_, hh, mm,
                      ss, st.sunElevationDeg);
        dl->AddText(ImVec2(16 * s, 12 * s), IM_COL32(255, 255, 255, 200), buf);
    }
    if (adaptLevel_ > 0) {
        char buf[160];
        std::snprintf(buf, sizeof buf, "%s: %d / 4", tr("adaptLow"), adaptLevel_);
        dl->AddText(ImVec2(16 * s, 36 * s), IM_COL32(255, 200, 90, 230), buf);
    }
    dl->AddRectFilled(ImVec2(testBtn_.x, testBtn_.y), ImVec2(testBtn_.x + testBtn_.w, testBtn_.y + testBtn_.h), IM_COL32(20, 22, 28, 170), 10.0f * s);
    const char* label = tr(test_.running() ? "testStop" : "test");
    ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(testBtn_.x + (testBtn_.w - ts.x) * 0.5f, testBtn_.y + (testBtn_.h - ts.y) * 0.5f), IM_COL32(255, 255, 255, 235), label);
    if (test_.running()) {
        char buf[160];
        std::snprintf(buf, sizeof buf, "%d / %d  %s", int(test_.caseIndex() + 1), int(test_.caseCount()), lang == Lang::Ru ? test_.current().ru : test_.current().en);
        dl->AddText(ImVec2(testBtn_.x, testBtn_.y + testBtn_.h + 8 * s), IM_COL32(255, 255, 255, 235), buf);
    }
}

// ---- Speed test ----

void App::startSpeedTest(int framesPerCase) {
    if (test_.running() || !modelOnly.empty()) return;
    kept_ = {settings, adaptBase_, camera, freeCamera_, qualityPreset_, adaptLevel_, timeSpeedIndex_, adaptive_, gyroMode_, settingsOpen, hideUi};
    testShown_ = false;
    testThermal_ = platform.thermal;
    touches_.clear();
    adaptive_ = false;
    gyroMode_ = false;
    settingsOpen = false;
    timeSpeedIndex_ = 0;
    testNext_ = false;
    keptWait_ = renderer_.waitsForPipelines();
    renderer_.setWaitForPipelines(true);  // else the first part of a case is drawn by the general shader
    test_.start(renderer_.rtAvailable(), renderer_.halfAvailable(), framesPerCase, platform.rebuilds);
    testCase();
}

// Settings and scene of the current case, always from the same start.
void App::testCase() {
    const SpeedCase& c = test_.current();
    settings = RenderSettings{};
    settings.passTimes = true;
    applyPreset(c.preset);
    if (c.change) c.change(settings);
    renderer_.resize(logicalW_, logicalH_, settings.renderScale, settings.aoFullRes);
    hideUi = !c.ui;
    if (hasWater_) water_.reset();
    simTime_ = 0;
    idleTimer_ = 0.5f;
    renderer_.resetHistory();
    test_.restartCase();
}

void App::testEnd(bool finished) {
    test_.stop();
    renderer_.setWaitForPipelines(keptWait_);
    testNext_ = false;
    settings = kept_.settings;
    adaptBase_ = kept_.adaptBase;
    camera = kept_.camera;
    freeCamera_ = kept_.freeCamera;
    qualityPreset_ = kept_.preset;
    adaptLevel_ = kept_.adaptLevel;
    forgetReserve();
    timeSpeedIndex_ = kept_.timeSpeed;
    adaptive_ = kept_.adaptive;
    gyroMode_ = kept_.gyro;
    settingsOpen = kept_.settingsOpen;
    hideUi = kept_.hideUi;
    renderer_.resize(logicalW_, logicalH_, settings.renderScale, settings.aoFullRes);
    renderer_.resetHistory();
    if (!finished) return;

    const VkPhysicalDeviceProperties& pr = ctx_->props;
    const uint32_t dv = pr.driverVersion;
    char b[256];
    testHead_.clear();
    std::snprintf(b, sizeof b, "%s, driver %u.%u.%u (0x%x), Vulkan %u.%u", ctx_->deviceName.c_str(), VK_VERSION_MAJOR(dv), VK_VERSION_MINOR(dv),
                  VK_VERSION_PATCH(dv), dv, VK_VERSION_MAJOR(pr.apiVersion), VK_VERSION_MINOR(pr.apiVersion));
    testHead_.push_back(b);
    static const char* heat[7] = {"none", "light", "moderate", "severe", "critical", "emergency", "shutdown"};
    auto heatName = [&](int t) { return t >= 0 && t < 7 ? heat[t] : "?"; };
    std::snprintf(b, sizeof b, "output %ux%u, rotation %d, display %.0f Hz, throttling %s -> %s, swapchain rebuilt %u times", physW_, physH_, transform_,
                  double(platform.refreshHz), heatName(testThermal_), heatName(platform.thermal), test_.rebuilds(platform.rebuilds));
    testHead_.push_back(b);
    static const char* names[4] = {"Low", "Medium", "High", "Ultra"};
    std::snprintf(b, sizeof b, "before the test: %s, adaptive %s, target %d, lowered %d / 4 (off in the test); build %s%s", names[std::clamp(kept_.preset, 0, 3)],
                  kept_.adaptive ? "on" : "off", int(std::lround(targetFps())), kept_.adaptLevel, __DATE__, ctx_->timestamps ? "" : "; NO GPU TIMESTAMPS");
    testHead_.push_back(b);
    if (const std::string l = test_.summary(); !l.empty()) testHead_.push_back(l);
    if (const std::string l = test_.halfSummary(); !l.empty()) testHead_.push_back(l);

    logf("SPEED TEST begin");
    for (const std::string& l : testHead_) logf("SPEED %s", l.c_str());
    for (const std::string& l : test_.detailLines()) logf("SPEED %s", l.c_str());
    logf("SPEED TEST end");
    testShown_ = true;
}

void App::drawTest() {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const bool ru = lang == Lang::Ru;
    const SpeedTest::Rows tables[2] = {test_.caseRows(ru), test_.passRows(ru)};
    std::vector<std::string> head = testHead_;
    head.push_back(tr("testNote1"));
    head.push_back(tr("testNote2"));
    // Everything measured with a letter height of 1, then scaled to what fits the screen.
    const float unit = 32.0f, line = 1.28f, gap = 0.7f;
    auto width = [&](const std::string& t) { return font->CalcTextSizeA(unit, 1e9f, 0.0f, t.c_str()).x / unit; };
    std::vector<float> cols[2];
    float tw[2] = {0, 0}, headW = 0;
    for (int t = 0; t < 2; ++t) {
        for (const auto& row : tables[t]) {
            cols[t].resize(std::max(cols[t].size(), row.size()), 0.0f);
            for (size_t c = 0; c < row.size(); ++c) cols[t][c] = std::max(cols[t][c], width(row[c]) + (c ? gap : 0.0f));
        }
        for (float w : cols[t]) tw[t] += w;
    }
    for (const std::string& h : head) headW = std::max(headW, width(h));
    const bool wide = logicalW_ > logicalH_;
    // Away from the round corners and the camera hole
    const float mx = wide ? 0.05f * float(logicalW_) : 0.02f * float(logicalW_), my = wide ? 0.03f * float(logicalH_) : 0.05f * float(logicalH_);
    const float W = float(logicalW_) - 2 * mx, H = float(logicalH_) - 2 * my, close = 1.8f;
    const float rows0 = float(tables[0].size()), rows1 = float(tables[1].size()), headRows = float(head.size());
    const float allW = wide ? std::max(tw[0] + 2.0f + tw[1], headW + 7.0f) : std::max(std::max(tw[0], tw[1]), headW);
    const float allH = wide ? (headRows + 0.6f + std::max(rows0, rows1)) * line : (headRows + rows0 + rows1 + 1.2f) * line + close + 0.5f;
    const float size = std::min(W / allW, H / allH);

    dl->AddRectFilled(ImVec2(0, 0), ImVec2(float(logicalW_), float(logicalH_)), IM_COL32(10, 12, 16, 238));
    auto text = [&](float x, float y, const std::string& t, ImU32 col) { dl->AddText(font, size, ImVec2(x, y), col, t.c_str()); };
    float y = my;
    for (const std::string& h : head) { text(mx, y, h, IM_COL32(200, 210, 225, 255)); y += line * size; }
    y += 0.6f * line * size;
    float x = mx;
    for (int t = 0; t < 2; ++t) {
        float ry = y;
        for (size_t r = 0; r < tables[t].size(); ++r) {
            if (r % 2 == 0 && r) dl->AddRectFilled(ImVec2(x, ry), ImVec2(x + tw[t] * size, ry + line * size), IM_COL32(255, 255, 255, 14));
            float cx = x;
            for (size_t c = 0; c < tables[t][r].size(); ++c) {
                const std::string& cell = tables[t][r][c];
                cx += cols[t][c] * size;
                const float left = c ? cx - width(cell) * size : x;
                text(left, ry + 0.12f * size, cell, r == 0 ? IM_COL32(130, 185, 255, 255) : IM_COL32(255, 255, 255, 245));
            }
            ry += line * size;
        }
        if (wide) x += (tw[t] + 2.0f) * size;
        else y = ry + 0.6f * line * size;
    }
    const float cw = 6.0f * size, ch = close * size;
    testCloseBtn_ = wide ? Btn{float(logicalW_) - mx - cw, my, cw, ch} : Btn{(float(logicalW_) - cw) * 0.5f, y, cw, ch};
    const Btn& b = testCloseBtn_;
    dl->AddRectFilled(ImVec2(b.x, b.y), ImVec2(b.x + b.w, b.y + b.h), IM_COL32(90, 150, 255, 215), 0.4f * size);
    const std::string label = tr("close");
    text(b.x + (b.w - width(label) * size) * 0.5f, b.y + (b.h - size) * 0.5f, label, IM_COL32(255, 255, 255, 255));
}

void App::drawSettings() {
    if (!settingsOpen) {
        settingsRect_[2] = settingsRect_[3] = 0;
        return;
    }
    float s = uiScale_;
    float w = std::min(logicalW_ * 0.55f, 640.0f * s);
    float h = logicalH_ - 2 * (24 * s + gearR_ * 2) + gearR_ * 2;
    ImGui::SetNextWindowPos(ImVec2(logicalW_ - w - 24 * s, 24 * s + gearR_ * 2 + 12 * s));
    ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGui::Begin(tr("settings"), &settingsOpen, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
    ImVec2 p = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
    settingsRect_[0] = p.x; settingsRect_[1] = p.y; settingsRect_[2] = sz.x; settingsRect_[3] = sz.y;

    // Language toggle always on top.
    ImGui::TextUnformatted(tr("language"));
    ImGui::SameLine();
    if (ImGui::RadioButton("English", lang == Lang::En)) lang = Lang::En;
    ImGui::SameLine();
    if (ImGui::RadioButton("Русский", lang == Lang::Ru)) lang = Lang::Ru;

    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.48f);
    if (ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
        if (ImGui::BeginTabItem(tr("graphics"))) {
            const char* presets[4] = {tr("low"), tr("medium"), tr("high"), tr("ultra")};
            int p2 = qualityPreset_;
            if (ImGui::Combo(tr("preset"), &p2, presets, 4)) applyPreset(p2);
            {
                // Ray tracing: an option; greyed out with the reason where the GPU lacks it.
                const bool rtOk = renderer_.rtAvailable();
                ImGui::BeginDisabled(!rtOk);
                bool rtOn = rtOk && settings.rayTracing;
                if (ImGui::Checkbox(tr("rt"), &rtOn)) settings.rayTracing = rtOn;
                ImGui::EndDisabled();
                if (!rtOk) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("(%s: %s)", tr("rtNo"), renderer_.rtUnavailableReason());
                } else if (settings.rayTracing) {
                    ImGui::Checkbox(tr("rtShadows"), &settings.rtShadows);
                    const char* disp[3] = {tr("rtDispOff"), tr("rtDisp1"), tr("rtDisp3")};
                    ImGui::Combo(tr("rtDispersion"), &settings.rtDispersion, disp, 3);
                    ImGui::SliderInt(tr("rtBounces"), &settings.rtMaxBounces, 2, 32);
                    const char* be[4] = {tr("auto"), "ray query", "RT pipeline", tr("off")};
                    ImGui::Combo(tr("rtBackend"), &settings.rtBackend, be, 4);
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s", renderer_.rtBackendName());
                }
            }
            if (!renderer_.stats().rtActive) {  // glass without rays
                const char* gq[4] = {tr("glassFlat"), tr("glassPhone"), tr("high"), tr("ultra")};
                ImGui::Combo(tr("glass"), &settings.glassQuality, gq, 4);
                int ps = settings.glassProbeSize >= 256 ? 2 : settings.glassProbeSize >= 128 ? 1 : 0;
                const char* sz3[3] = {"64", "128", "256"};
                if (ImGui::Combo(tr("glassProbe"), &ps, sz3, 3)) settings.glassProbeSize = 64 << ps;
            }
            if (ImGui::SliderFloat(tr("renderScale"), &settings.renderScale, 0.4f, 1.0f, "%.2f")) {
                renderer_.resize(logicalW_, logicalH_, settings.renderScale, settings.aoFullRes);
            }
            ImGui::Checkbox(tr("shadows"), &settings.shadows);
            int resIdx = settings.shadowResolution >= 4096 ? 2 : settings.shadowResolution >= 2048 ? 1 : 0;
            const char* res[3] = {"1024", "2048", "4096"};
            if (ImGui::Combo(tr("shadowRes"), &resIdx, res, 3)) settings.shadowResolution = 1024 << resIdx;
            ImGui::SliderInt(tr("shadowSamples"), &settings.shadowSamples, 4, 16);
            ImGui::Checkbox(tr("ao"), &settings.ao);
            ImGui::SliderFloat(tr("aoRadius"), &settings.aoRadius, 0.05f, 1.0f, "%.2f m");
            ImGui::SliderFloat(tr("aoPower"), &settings.aoPower, 0.5f, 3.0f, "%.2f");
            ImGui::SliderInt(tr("aoSamples"), &settings.aoSamples, 4, 16);
            if (ImGui::Checkbox(tr("aoFull"), &settings.aoFullRes))
                renderer_.resize(logicalW_, logicalH_, settings.renderScale, settings.aoFullRes);
            ImGui::Checkbox(tr("lampShadows"), &settings.lampShadows);
            ImGui::Checkbox(tr("ssr"), &settings.ssr);
            ImGui::Checkbox(tr("planar"), &settings.planarReflection);
            ImGui::SliderInt(tr("ssrSteps"), &settings.ssrSteps, 8, 64);
            ImGui::Checkbox(tr("bloom"), &settings.bloom);
            ImGui::SliderFloat(tr("bloomStrength"), &settings.bloomStrength, 0.0f, 0.2f, "%.3f");
            ImGui::Checkbox(tr("pile"), &settings.pileDetail);
            ImGui::SliderFloat(tr("pileRadius"), &settings.pileRadius, 0.3f, 2.5f, "%.1f m");
            ImGui::SliderFloat(tr("pileDensity"), &settings.pileDensity, 0.25f, 3.0f, "x%.2f");
            ImGui::Checkbox(tr("taa"), &settings.taa);
            ImGui::Checkbox(tr("compact"), &settings.compactFrame);
            if (renderer_.halfAvailable()) ImGui::Checkbox(tr("half"), &settings.half);
#ifdef D3_HAVE_FLUX
            ImGui::Checkbox(tr("flux"), &settings.flux);
#endif
            ImGui::Checkbox(tr("gi"), &settings.gi);
            ImGui::SliderFloat(tr("giStrength"), &settings.giStrength, 0.0f, 2.0f, "%.2f");
            ImGui::SliderInt(tr("giSamples"), &settings.giSamples, 8, 64);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("time"))) {
            float tod = float(settings.timeOfDayHours);
            int hh = int(tod), mm = int((tod - hh) * 60), ss = int(((tod - hh) * 60 - mm) * 60 + 0.5f) % 60;
            char fmt[32];
            std::snprintf(fmt, sizeof fmt, "%02d:%02d:%02d", hh, mm, ss);
            if (ImGui::SliderFloat(tr("timeOfDay"), &tod, 0.0f, 23.9997f, fmt)) settings.timeOfDayHours = tod;
            const double steps[6] = {-1.0, -1.0 / 60, -1.0 / 3600, 1.0 / 3600, 1.0 / 60, 1.0};
            const char* labels[6] = {"-1h", "-1m", "-1s", "+1s", "+1m", "+1h"};
            for (int i = 0; i < 6; ++i) {
                if (i) ImGui::SameLine();
                if (ImGui::Button(labels[i])) settings.timeOfDayHours = std::fmod(settings.timeOfDayHours + steps[i] + 24.0, 24.0);
            }
            const char* flows[4] = {tr("stopped"), "x60", "x600", "x3600"};
            ImGui::Combo(tr("timeFlow"), &timeSpeedIndex_, flows, 4);
            ImGui::SliderFloat(tr("dayOfYear"), &settings.dayOfYear, 1.0f, 365.0f, "%.0f");
            ImGui::SliderFloat(tr("latitude"), &settings.latitude, -66.0f, 66.0f, "%.2f");
            const char* lampModes[3] = {tr("auto"), tr("on"), tr("off")};
            ImGui::Combo(tr("lamp"), &settings.lampMode, lampModes, 3);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("camera"))) {
            const char* modes[2] = {tr("auto"), tr("manual")};
            ImGui::Combo(tr("exposure"), &settings.exposureMode, modes, 2);
            ImGui::SliderFloat(tr("ev"), &settings.manualEV100, -2.0f, 16.0f, "%.1f");
            ImGui::SliderFloat(tr("evComp"), &settings.evCompensation, -4.0f, 4.0f, "%.1f");
            ImGui::Checkbox(tr("awb"), &settings.autoWhiteBalance);
            ImGui::SliderFloat(tr("awbStrength"), &settings.whiteBalanceStrength, 0.0f, 1.0f, "%.2f");
            float fov = camera.fovY / kDegToRad;
            if (ImGui::SliderFloat(tr("fov"), &fov, 30.0f, 100.0f, "%.0f")) camera.fovY = fov * kDegToRad;
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("color"))) {
            ImGui::SliderFloat(tr("saturation"), &settings.saturation, 0.0f, 2.0f, "%.2f");
            ImGui::SliderFloat(tr("contrast"), &settings.contrast, 0.5f, 1.5f, "%.2f");
            ImGui::SliderFloat(tr("dither"), &settings.dither, 0.0f, 2.0f, "%.1f");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("air"))) {
            static float pending = -1;
            if (pending < 0) pending = settings.aerosol;
            ImGui::SliderFloat(tr("aerosol"), &pending, 1.0f, 60.0f, "%.1f");
            if (ImGui::IsItemDeactivatedAfterEdit()) settings.aerosol = pending;
            ImGui::TextWrapped("%s", tr("aerosolNote"));
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("optimizer"))) {
            if (ImGui::Checkbox(tr("adaptive"), &adaptive_) && !adaptive_) applyAdaptLevel(0);
            {
                float most = 0;
                for (float r : displayRates) most = std::max(most, r);
                char first[48];
                std::snprintf(first, sizeof first, "%s (%d)", tr("auto"), autoRate_);
                const char* names[5] = {first, "30", "60", "90", "120"};
                const int rates[5] = {0, 30, 60, 90, 120};
                int n = 3, at = 0;
                while (n < 5 && (most == 0 || float(rates[n]) < most + 2.0f)) ++n;
                for (int i = 0; i < n; ++i) if (rates[i] == rateMode_) at = i;
                if (ImGui::Combo(tr("targetFps"), &at, names, n)) rateMode_ = rates[at];
                if (platform.refreshHz > 0) ImGui::Text("%s: %.0f Hz", tr("display"), double(platform.refreshHz));
                if (reserve_.known) ImGui::Text("%s: %.0f", tr("reserve"), double(reserve_.fps));
            }
            ImGui::Text("%s: %d / 4", tr("adaptLevel"), adaptive_ ? heldLevel_ : 0);
            ImGui::SliderFloat(tr("pileRadius"), &settings.pileRadius, 0.3f, 2.5f, "%.1f m");
            ImGui::TextWrapped("%s", tr("optNote"));
            ImGui::EndTabItem();
        }
        if (hasWater_ && ImGui::BeginTabItem(tr("water"))) {
            bool gm = gyroMode_;
            if (ImGui::Checkbox(tr("gyro"), &gm)) setGyroMode(gm);
            ImGui::SliderFloat(tr("sensitivity"), &sensitivity_, 0.2f, 3.0f, "%.1f");
            ImGui::SliderFloat(tr("viewTilt"), &viewTilt_, 0.0f, 60.0f, "%.0f deg");
            ImGui::SliderFloat(tr("tint"), &tint_, 0.0f, 12.0f, "%.1f");
            ImGui::Text("%s: %d", tr("drops"), int(water_.droplets().size()));
            if (ImGui::Button(tr("splash"))) splash();
            ImGui::SameLine();
            if (ImGui::Button(tr("reset"))) water_.reset();
            ImGui::Text("%s: %.0f ml", tr("waterVolume"), water_.volume() * 1e6f);
            ImGui::Text("%s: %.2f m/s", tr("waveSpeed"), water_.maxSpeed());
            ImGui::TextWrapped("%s", tr("waterNote"));
            if (!haveSensors_) ImGui::TextWrapped("%s", tr("noSensors"));
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("info"))) {
            const FrameStats& st = renderer_.stats();
            ImGui::Text("%s: %.1f", tr("fps"), fpsSmoothed_);
            ImGui::Text("%s: %.2f ms", tr("frame"), frameMs_);
            ImGui::TextWrapped("%s: %s", tr("gpu"), gpuName.c_str());
            ImGui::Text("%s: %u x %u", tr("resolution"), unsigned(logicalW_ * settings.renderScale), unsigned(logicalH_ * settings.renderScale));
            ImGui::Text("%s: %u x %u, rot %d, view %u x %u", tr("output"), physW_, physH_, transform_ * 90, logicalW_, logicalH_);
            ImGui::Text("%s: %.1f deg", tr("sunElev"), st.sunElevationDeg);
            ImGui::Text("%s: %.0f lx", tr("indirect"), st.interiorIndirectLux);
            ImGui::Checkbox(tr("hud"), &g_showHud);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopItemWidth();
    ImGui::End();
}

void App::rotateDrawData(ImDrawData* dd) {
    if (transform_ == 0) return;
    const float LW = float(logicalW_), LH = float(logicalH_);
    auto tx = [&](float x, float y, float& ox, float& oy) {
        switch (transform_) {
            case 1: ox = LH - y; oy = x; break;          // 90 deg clockwise
            case 2: ox = LW - x; oy = LH - y; break;     // 180
            default: ox = y; oy = LW - x; break;         // 270
        }
    };
    for (ImDrawList* l : dd->CmdLists) {
        for (ImDrawVert& v : l->VtxBuffer) {
            float ox, oy;
            tx(v.pos.x, v.pos.y, ox, oy);
            v.pos = ImVec2(ox, oy);
        }
        for (ImDrawCmd& c : l->CmdBuffer) {
            float ax, ay, bx, by;
            tx(c.ClipRect.x, c.ClipRect.y, ax, ay);
            tx(c.ClipRect.z, c.ClipRect.w, bx, by);
            c.ClipRect = ImVec4(std::min(ax, bx), std::min(ay, by), std::max(ax, bx), std::max(ay, by));
        }
    }
    dd->DisplayPos = ImVec2(0, 0);
    dd->DisplaySize = ImVec2(float(physW_), float(physH_));
}

void App::frame(VkCommandBuffer cmd, uint32_t frameSlot, uint32_t outputIndex, float dt) {
    using Clock = std::chrono::steady_clock;
    auto msBetween = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<float, std::milli>(b - a).count(); };
    const Clock::time_point t0 = Clock::now();
    const float sinceLast = lastFrame_ == Clock::time_point{} ? 0.0f : msBetween(lastFrame_, t0);
    lastFrame_ = t0;
    const float ms = std::clamp(dt, 0.0f, 1.0f) * 1000.0f;
    dt = std::clamp(dt, 0.0f, 0.25f);
    if (dt > 0 && !reserve_.running) {
        // The time is smoothed, not the rate: one frame of a microsecond (the first) would count as a million a second.
        frameMs_ = frameMs_ <= 0 ? ms : frameMs_ + (ms - frameMs_) * 0.05f;
        fpsSmoothed_ = frameMs_ > 0 ? 1000.0f / frameMs_ : 0.0f;
    }
    settings.timeOfDayHours = std::fmod(settings.timeOfDayHours + dt * kTimeSpeeds[timeSpeedIndex_] / 3600.0, 24.0);
    layout();
    if (testNext_) {  // now, not after the last record: new images may not take the place of those that it uses
        testNext_ = false;
        if (test_.running()) testCase();
        else testEnd(true);
    }
    if (test_.running()) {  // one look to the left and to the right over the whole scene, with a small step aside
        const float a = 2.0f * kPi * std::max(test_.path(), 0.0f);
        camera = Camera{};
        camera.pos = vec3(6.62f, 1.06f, 7.05f) + vec3(0.25f, 0.0f, -0.20f) * std::sin(a);
        camera.yaw = 0.70f + 0.45f * std::sin(a);
        camera.pitch = -0.52f + 0.12f * std::sin(2.0f * a);
    } else {
        updateCamera(dt);
    }
    const Clock::time_point t1 = Clock::now();
    if (settings.water) stepWater(dt);
    measureReserve(dt);
    const Clock::time_point t2 = Clock::now();
    if (!settingsOpen && !testShown_ && !test_.running() && !reserve_.running) {  // not while the user is tuning by hand
        adapt(dt);
    }

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(logicalW_), float(logicalH_));
    io.DisplayFramebufferScale = ImVec2(1, 1);
    io.DeltaTime = dt > 0 ? dt : 1.0f / 60.0f;
    ImGui_ImplVulkan_NewFrame();
    ImGui::NewFrame();
    if (testShown_) {
        drawTest();
    } else if (modelOnly.empty() && !hideUi) {  // model sheets are clean renders
        drawOverlay();
        drawSettings();
    }
    ImGui::Render();
    ImDrawData* dd = ImGui::GetDrawData();
    rotateDrawData(dd);
    const Clock::time_point t3 = Clock::now();
    float uiRecord = 0;
    renderer_.setOutputCommands(outputCmd);
    renderer_.record(cmd, frameSlot, outputIndex, camera, settings, dt, [&](VkCommandBuffer c) {
        const Clock::time_point u = Clock::now();
        ImGui_ImplVulkan_RenderDrawData(dd, c);
        uiRecord = msBetween(u, Clock::now());
    });
    if (!test_.running()) return;
    if (sinceLast > 3000.0f) { test_.restartCase(); return; }  // the app was away
    FrameTimes ft;
    ft.frame = sinceLast;
    ft.water = settings.water ? water_.stepMs() : 0.0f;
    ft.ui = msBetween(t2, t3) + uiRecord;
    ft.cpu = std::max(sinceLast - platform.gpuWaitMs - platform.imageWaitMs, 0.0f);
    ft.record = msBetween(t3, Clock::now()) - uiRecord;
    ft.gpu = renderer_.stats().gpuMs;
    std::copy(std::begin(renderer_.stats().passMs), std::end(renderer_.stats().passMs), ft.pass);
    ft.platform = platform;
    testNext_ = test_.add(ft, renderer_.renderWidth(), renderer_.renderHeight());
}

}  // namespace showcase
