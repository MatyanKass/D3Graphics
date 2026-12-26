#include "speedtest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace d3::gfx;

namespace showcase {

namespace {

constexpr float kWarmSeconds = 1.2f, kMeasureSeconds = 2.6f;
constexpr int kWarmFrames = 8;  // at least: new images, history, and timestamps come two frames late

const SpeedCase kCases[] = {
    {"Low", "Низкий", 0, nullptr},
    {"Medium", "Средний", 1, nullptr},
    {"High", "Высокий", 2, nullptr},
    {"Ultra", "Ультра", 3, nullptr},
    {"High + RT", "Высокий + лучи", 2, [](RenderSettings& r) { r.rayTracing = true; }, true, true, SpeedCase::Rays},
    {"High: glass flat", "Выс.: стекло плоское", 2, [](RenderSettings& r) { r.glassQuality = 0; }},
    {"High: no water", "Выс.: без воды", 2, [](RenderSettings& r) { r.water = false; }},
    {"High: no SSR", "Выс.: без SSR", 2, [](RenderSettings& r) { r.ssr = false; }},
    {"High: no AO", "Выс.: без AO", 2, [](RenderSettings& r) { r.ao = false; }},
    {"High: no bloom", "Выс.: без bloom", 2, [](RenderSettings& r) { r.bloom = false; }},
    {"High: no TAA, SSR", "Выс.: без TAA, SSR", 2, [](RenderSettings& r) { r.taa = false; }},
    {"High: no sun shadow", "Выс.: без теней", 2, [](RenderSettings& r) { r.shadows = false; }},
    {"High: no UI", "Выс.: без кнопок", 2, nullptr, false},
    {"High: half scale", "Выс.: масштаб / 2", 2, [](RenderSettings& r) { r.renderScale *= 0.5f; }},
    {"High: 16 bit", "Выс.: 16 бит", 2, [](RenderSettings& r) { r.half = true; }, true, true, SpeedCase::Half},
    {"High again", "Высокий снова", 2, nullptr},  // how much slower the phone has become by its heat
    {"High, shown", "Высокий, на экране", 2, nullptr, true, false},
};
constexpr size_t kPresetCases = 5;  // the first ones: their passes are on the screen
constexpr size_t kHigh = 2;

struct Name { const char* en; const char* ru; };
const Name kPassNames[] = {
    {"RT build", "построение RT"}, {"sun shadow", "тень солнца"}, {"other maps", "прочие карты"}, {"sky table", "таблица неба"},
    {"depth, normals", "глубина, нормали"}, {"glass back faces", "грани стекла"}, {"cube", "куб окружения"}, {"RT shadow", "тени лучами"},
    {"AO", "AO"}, {"opaque + sky", "сцена + небо"}, {"scene copy, mips", "копия кадра, mip"}, {"glass", "стекло"},
    {"RT glass, water", "стекло, вода лучами"}, {"water", "вода"}, {"TAA", "TAA"}, {"exposure", "экспозиция"}, {"bloom", "bloom"},
    {"post + UI", "финал + кнопки"}, {"wait for image*", "ждёт кадр экрана*"}, {"rest", "остальное"},
};
static_assert(sizeof kPassNames / sizeof kPassNames[0] == size_t(kGpuPasses));

float medianOf(std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    const size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + long(m), v.end());
    return v[m];
}

// Clock of an Adreno where the system lets an app read it (many do not), MHz; 0: unknown.
float gpuClockMHz() {
#ifdef __ANDROID__
    static const char* path = "/sys/class/kgsl/kgsl-3d0/gpuclk";
    if (!path) return 0.0f;
    FILE* f = std::fopen(path, "r");
    double hz = 0;
    if (!f || std::fscanf(f, "%lf", &hz) != 1) path = nullptr;
    if (f) std::fclose(f);
    return float(hz * 1e-6);
#else
    return 0.0f;
#endif
}

std::string num(float v, const char* fmt = "%.1f") {
    char b[32];
    std::snprintf(b, sizeof b, fmt, double(v));
    return b;
}

float seconds(std::chrono::steady_clock::time_point since) {
    return std::chrono::duration<float>(std::chrono::steady_clock::now() - since).count();
}

}  // namespace

void SpeedTest::start(bool rayTracing, bool half, int framesPerCase, unsigned rebuilds) {
    cases_.clear();
    results_.clear();
    for (const SpeedCase& c : kCases)
        if (c.need == SpeedCase::Nothing || (c.need == SpeedCase::Rays ? rayTracing : half)) cases_.push_back(c);
    framesPerCase_ = framesPerCase;
    rebuildsBefore_ = rebuilds;
    at_ = 0;
    running_ = true;
    restartCase();
}

void SpeedTest::restartCase() {
    frames_.clear();
    mhz_.clear();
    warmed_ = 0;
    caseStart_ = std::chrono::steady_clock::now();
}

float SpeedTest::path() const {
    if (frames_.empty()) return -1.0f;
    if (framesPerCase_ > 0) return float(frames_.size()) / float(framesPerCase_);
    return std::min(seconds(measureStart_) / kMeasureSeconds, 1.0f);
}

bool SpeedTest::add(const FrameTimes& t, uint32_t renderW, uint32_t renderH) {
    if (!running_) return false;
    if (frames_.empty() && (warmed_ < kWarmFrames || (framesPerCase_ == 0 && seconds(caseStart_) < kWarmSeconds))) {
        ++warmed_;
        return false;
    }
    if (frames_.empty()) measureStart_ = std::chrono::steady_clock::now();
    if (framesPerCase_ == 0 && frames_.size() % 16 == 8)
        if (const float m = gpuClockMHz(); m > 0) mhz_.push_back(m);
    frames_.push_back(t);
    const bool done = framesPerCase_ > 0 ? int(frames_.size()) >= framesPerCase_ : seconds(measureStart_) >= kMeasureSeconds;
    if (!done) return false;

    Result r;
    r.frames = int(frames_.size());
    r.w = renderW;
    r.h = renderH;
    std::vector<float> v;
    auto mid = [&](auto get) {
        v.clear();
        for (const FrameTimes& f : frames_) v.push_back(get(f));
        return medianOf(v);
    };
    float sum = 0;
    for (const FrameTimes& f : frames_) { sum += f.frame; r.worst = std::max(r.worst, f.frame); }
    r.fps = sum > 0 ? 1000.0f * float(frames_.size()) / sum : 0.0f;
    r.frame = mid([](const FrameTimes& f) { return f.frame; });
    r.gpu = mid([](const FrameTimes& f) { return f.gpu; });
    r.cpu = mid([](const FrameTimes& f) { return f.cpu; });
    r.water = mid([](const FrameTimes& f) { return f.water; });
    r.record = mid([](const FrameTimes& f) { return f.record; });
    r.ui = mid([](const FrameTimes& f) { return f.ui; });
    r.gpuWait = mid([](const FrameTimes& f) { return f.platform.gpuWaitMs; });
    r.imageWait = mid([](const FrameTimes& f) { return f.platform.imageWaitMs; });
    r.submit = mid([](const FrameTimes& f) { return f.platform.submitMs; });
    r.mhz = medianOf(mhz_);
    // Means here: some passes are drawn only every other frame, and means add up. What is missing from the whole is the rest.
    const float share = 1.0f / float(frames_.size());
    for (const FrameTimes& f : frames_) {
        r.gpuMean += f.gpu * share;
        for (int p = 0; p < kGpuPasses; ++p) r.pass[p] += f.pass[p] * share;
    }
    const float imageWait = r.pass[int(GpuPass::ImageWait)];  // not work: outside the sum
    float& rest = r.pass[int(GpuPass::Rest)];
    rest = r.gpuMean + imageWait;
    for (int p = 0; p < int(GpuPass::Rest); ++p) rest -= r.pass[p];
    if (std::fabs(rest) < 0.005f) rest = 0.0f;  // rounding
    results_.push_back(r);
    ++at_;
    if (at_ >= cases_.size()) { at_ = cases_.size() - 1; running_ = false; }
    restartCase();
    return true;
}

SpeedTest::Rows SpeedTest::caseRows(bool ru) const {
    bool clock = false;
    for (const Result& r : results_) clock = clock || r.mhz > 0;
    Rows out;
    if (ru) out.push_back({"мс, медианы", "FPS", "кадр", "GPU", "CPU", "запись", "кнопки", "сдача", "ожид.", "вода*", "предел"});
    else out.push_back({"ms, medians", "FPS", "frame", "GPU", "CPU", "record", "UI", "submit", "wait", "water*", "limit"});
    if (clock) out.back().push_back(ru ? "МГц" : "MHz");
    for (size_t i = 0; i < results_.size(); ++i) {
        const Result& r = results_[i];
        out.push_back({ru ? cases_[i].ru : cases_[i].en, num(r.fps), num(r.frame, "%.2f"), num(r.gpu, "%.2f"), num(r.cpu, "%.2f"),
                       num(r.record, "%.2f"), num(r.ui, "%.2f"), num(r.submit, "%.2f"), num(r.gpuWait + r.imageWait, "%.2f"), num(r.water, "%.2f"),
                       !cases_[i].fullLoad ? (ru ? "экран" : "display") : r.gpu > r.cpu ? "GPU" : "CPU"});
        if (clock) out.back().push_back(num(r.mhz, "%.0f"));
    }
    return out;
}

SpeedTest::Rows SpeedTest::passRows(bool ru) const {
    Rows out;
    std::vector<size_t> cols;
    for (size_t i = 0; i < results_.size() && i < kPresetCases; ++i)
        if (!cases_[i].change || cases_[i].en == kCases[4].en) cols.push_back(i);
    out.push_back({ru ? "проход GPU, среднее, мс" : "GPU pass, mean ms"});
    for (size_t i : cols) out.back().push_back(ru ? cases_[i].ru : cases_[i].en);
    out.push_back({ru ? "размер рендера" : "render size"});
    for (size_t i : cols) out.back().push_back(std::to_string(results_[i].w) + "x" + std::to_string(results_[i].h));
    for (int p = 0; p < kGpuPasses; ++p) {
        bool any = p == int(GpuPass::Rest);
        for (size_t i : cols) any = any || results_[i].pass[p] >= 0.005f;
        if (!any) continue;
        out.push_back({ru ? kPassNames[p].ru : kPassNames[p].en});
        for (size_t i : cols) out.back().push_back(num(results_[i].pass[p], "%.2f"));
    }
    out.push_back({ru ? "всего GPU" : "GPU total"});
    for (size_t i : cols) out.back().push_back(num(results_[i].gpuMean, "%.2f"));
    return out;
}

std::string SpeedTest::halfSummary() const {
    for (size_t i = 0; i + 1 < results_.size(); ++i) {
        if (cases_[i].need != SpeedCase::Half) continue;
        const Result &a = results_[i + 1], &b = results_[i];  // "High again", measured right after it
        std::string l = "32 -> 16 bit, ms:";
        for (auto [p, name] : {std::pair{GpuPass::Opaque, " opaque "}, {GpuPass::Taa, ", TAA "}, {GpuPass::Bloom, ", bloom "}})
            l += name + num(a.pass[int(p)], "%.2f") + " -> " + num(b.pass[int(p)], "%.2f");
        return l + ", GPU " + num(a.gpu, "%.2f") + " -> " + num(b.gpu, "%.2f");
    }
    return {};
}

std::string SpeedTest::summary() const {
    if (results_.size() < 2 || results_.size() != cases_.size()) return {};
    const Result& shown = results_.back();
    const Result& again = results_[results_.size() - 2];
    const Result& first = results_[std::min(kHigh, results_.size() - 1)];
    char b[200];
    std::snprintf(b, sizeof b, "High shown: %.1f FPS, worst frame %.1f ms; High at full load: %.0f FPS, a minute later %+.0f %% (heat)", double(shown.fps),
                  double(shown.worst), double(first.fps), first.fps > 0 ? 100.0 * double(again.fps / first.fps - 1.0f) : 0.0);
    return b;
}

std::vector<std::string> SpeedTest::detailLines() const {
    std::vector<std::string> out;
    for (size_t i = 0; i < results_.size(); ++i) {
        const Result& r = results_[i];
        char b[320];
        std::snprintf(b, sizeof b, "%s: %ux%u, %d frames, %.1f fps, frame %.2f worst %.2f, gpu %.2f, cpu %.2f, water %.2f record %.2f ui %.2f, "
                      "wait gpu %.2f wait image %.2f submit %.2f, %.0f MHz", cases_[i].en, r.w, r.h, r.frames, double(r.fps), double(r.frame),
                      double(r.worst), double(r.gpu), double(r.cpu), double(r.water), double(r.record), double(r.ui), double(r.gpuWait), double(r.imageWait),
                      double(r.submit), double(r.mhz));
        out.push_back(b);
        std::string line = "  passes:";
        for (int p = 0; p < kGpuPasses; ++p)
            if (r.pass[p] >= 0.005f || r.pass[p] <= -0.005f) line += std::string(" ") + kPassNames[p].en + " " + num(r.pass[p], "%.2f") + ";";
        out.push_back(line);
    }
    return out;
}

}  // namespace showcase
