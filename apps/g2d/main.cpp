// d3_g2d: demo / benchmark front-end of d3graphics2d (headless, no window needed).
//
//   d3_g2d --bench-g2d [--scene prism] [--size 1920x1080] [--rays N] [--frames N]
//       Realtime GPU time (median gpu_ms, per pass), then one Offline frame at 2560x1440
//       (--no-offline: skip it).
//   d3_g2d --g2d-shot <scene> out.png [--size WxH] [--rays N] [--quality realtime|offline]
//          [--time T] [--bounces N] [--seed S] [--ev EV] [--haze H] [--cpu]
//          [--method wedge|rays]  (light transport of the GPU renderer, default wedge)
//       Renders a built-in scene (prism, mirror, glass, oled, crimson, kinex) to a PNG. --cpu: CPU reference.
//   d3_g2d --g2d-seq <scene> <dir> [--fps 120] [--frames 300] [--from I] [--to J] [--size WxH]
//          [--rays N] [--quality realtime|offline]   (scenes with afterglow warm up on the
//          second before --from, so partial ranges match a full run)
//       Animation frames <dir>/%04d.png at t = i / fps, one process, one seed (no shimmer).
// Common: --validation (Vulkan validation layers, prints the error count).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "d3/g2d/demo_scenes.h"
#include "d3/g2d/renderer2d.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace d3::g2d;
using Clock = std::chrono::steady_clock;

namespace {
struct Options {
    bool bench = false, no_offline = false, cpu = false, validation = false, seq = false;
    std::string scene = "prism", out;
    float fps = 120;
    int from = 0, to = -1;
    int w = 0, h = 0, rays = 0, frames = 100, bounces = -1;
    float time = 0, ev = -100, haze = -1;
    uint32_t seed = 1;
    int quality = -1;  // 0 realtime, 1 offline
    int method = 0;    // 0 wedge, 1 rays
    int wlayers = 0, wsamples = 0, wrefine = -1;
};

double ms_since(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }
uint8_t to8(float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

// CPU reference -> PNG with a plain Reinhard curve (for comparisons only).
std::vector<uint8_t> cpu_image(const DemoScene& ds, const RenderSettings2& rs) {
    std::vector<float> lin = render_reference(ds.scene, ds.camera, rs);
    std::vector<uint8_t> px(size_t(rs.width) * rs.height * 4);
    float e = std::exp2(rs.exposure_ev);
    for (size_t i = 0; i < size_t(rs.width) * rs.height; ++i) {
        for (int c = 0; c < 3; ++c) {
            float v = lin[i * 3 + c] * e;
            px[i * 4 + c] = to8(std::pow(v / (1 + v), 1 / 2.2f));
        }
        px[i * 4 + 3] = 255;
    }
    return px;
}

int run_bench(Renderer2D& r, d3::gfx::Context& ctx, const DemoScene& ds, RenderSettings2 rs, const Options& o) {
    rs.width = o.w > 0 ? o.w : 1920;
    rs.height = o.h > 0 ? o.h : 1080;
    rs.rays_per_frame = o.rays > 0 ? o.rays : 1 << 18;
    rs.quality = Quality::Realtime;
    if (o.bounces >= 0) rs.max_bounces = o.bounces;
    rs.wedge_layers = o.wlayers;
    rs.wedge_samples = o.wsamples;
    rs.wedge_refine = o.wrefine;
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = ctx.pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    D3_VK_CHECK(vkAllocateCommandBuffers(ctx.device, &ai, &cmd));
    std::vector<double> ms;
    const int warmup = 10;
    for (int f = 0; f < warmup + o.frames; ++f) {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(cmd, &bi);
        r.render(ds.camera, rs, cmd);
        vkEndCommandBuffer(cmd);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        D3_VK_CHECK(vkQueueSubmit(ctx.queue, 1, &si, VK_NULL_HANDLE));
        vkQueueWaitIdle(ctx.queue);
        r.poll_timestamps();
        if (f >= warmup) ms.push_back(r.last_gpu_ms());
    }
    vkFreeCommandBuffers(ctx.device, ctx.pool, 1, &cmd);
    std::sort(ms.begin(), ms.end());
    double mean = 0;
    for (double v : ms) mean += v;
    mean /= double(ms.size());
    std::printf("BENCH g2d %s scene=%s Realtime %dx%d rays=%d bounces=%d: gpu_ms median %.3f mean %.3f min %.3f max %.3f\n",
                ctx.deviceName.c_str(), o.scene.c_str(), rs.width, rs.height, rs.rays_per_frame, rs.max_bounces,
                ms[ms.size() / 2], mean, ms.front(), ms.back());
    std::printf("  passes (last frame):");
    for (auto& p : r.pass_times()) std::printf(" %s %.3f", p.name, p.ms);
    if (rs.method == Method::Wedge) {
        auto ws = r.wedge_stats();
        std::printf(" | pairs %u wedges %u (wanted %u) traces %u unresolved %u full %u bvh %u/%u", ws.pairs, ws.drawn,
                    ws.wanted, ws.traces, ws.unresolved, ws.full_paths, ws.bvh_nodes, ws.bvh_prims);
        std::printf(" | intervals/round");
        for (uint32_t v : ws.intervals_per_round) std::printf(" %u", v);
    }
    std::printf("\n");
    if (o.no_offline) return 0;
    RenderSettings2 off = rs;  // one Offline frame in the splash format
    off.width = 2560;
    off.height = 1440;
    off.quality = Quality::Offline;
    off.rays_per_frame = 1 << 23;
    off.max_bounces = 12;
    std::vector<uint8_t> px;
    r.render_to_rgba8(ds.camera, off, px);  // warm: allocations, mask
    auto t0 = Clock::now();
    r.render_to_rgba8(ds.camera, off, px);
    std::printf("BENCH g2d scene=%s Offline 2560x1440 rays=%d bounces=%d: %.1f ms/frame wall (gpu %.1f ms)\n",
                o.scene.c_str(), off.rays_per_frame, off.max_bounces, ms_since(t0), r.last_gpu_ms());
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--bench-g2d") o.bench = true;
        else if (a == "--g2d-shot") {
            o.scene = next();
            o.out = next();
        } else if (a == "--g2d-seq") {
            o.seq = true;
            o.scene = next();
            o.out = next();
            o.frames = 300;
        } else if (a == "--fps") o.fps = std::clamp(float(std::atof(next())), 1.0f, 1000.0f);
        else if (a == "--from") o.from = std::max(std::atoi(next()), 0);
        else if (a == "--to") o.to = std::atoi(next());
        else if (a == "--scene") o.scene = next();
        else if (a == "--size") std::sscanf(next(), "%dx%d", &o.w, &o.h);
        else if (a == "--rays") o.rays = std::atoi(next());
        else if (a == "--frames") o.frames = std::clamp(std::atoi(next()), 1, 100000);
        else if (a == "--bounces") o.bounces = std::atoi(next());
        else if (a == "--time") o.time = float(std::atof(next()));
        else if (a == "--ev") o.ev = float(std::atof(next()));
        else if (a == "--haze") o.haze = float(std::atof(next()));
        else if (a == "--seed") o.seed = uint32_t(std::strtoul(next(), nullptr, 10));
        else if (a == "--quality") o.quality = std::string(next()) == "offline" ? 1 : 0;
        else if (a == "--cpu") o.cpu = true;
        else if (a == "--no-offline") o.no_offline = true;
        else if (a == "--wlayers") o.wlayers = std::clamp(std::atoi(next()), 0, 4096);
        else if (a == "--wsamples") o.wsamples = std::clamp(std::atoi(next()), 0, 65536);
        else if (a == "--wrefine") o.wrefine = std::clamp(std::atoi(next()), -1, 16);
        else if (a == "--method") o.method = std::string(next()) == "rays" ? 1 : 0;
        else if (a == "--validation") o.validation = true;
        else {
            std::fprintf(stderr, "unknown option %s\n", a.c_str());
            return 2;
        }
    }
    if (!o.bench && o.out.empty()) {
        std::fprintf(stderr, "usage: d3_g2d --bench-g2d | --g2d-shot <scene> out.png [options]\nscenes:");
        for (auto& n : demo_scene_names()) std::fprintf(stderr, " %s", n.c_str());
        std::fprintf(stderr, "\n");
        return 2;
    }
    DemoScene ds;
    if (!build_demo_scene(o.scene, o.time, ds)) {
        std::fprintf(stderr, "unknown scene '%s' (or font missing)\n", o.scene.c_str());
        return 2;
    }
    RenderSettings2 rs;
    rs.exposure_ev = o.ev > -99 ? o.ev : ds.exposure_ev;
    rs.haze = o.haze >= 0 ? o.haze : ds.haze;
    rs.ambient = ds.ambient;
    rs.surface_gain = ds.surface_gain;
    rs.glow = ds.glow;
    rs.seed = o.seed;
    rs.method = o.method == 1 ? Method::Rays : Method::Wedge;
    rs.wedge_layers = o.wlayers;
    rs.wedge_samples = o.wsamples;
    rs.wedge_refine = o.wrefine;

    if (o.cpu) {
        rs.width = o.w > 0 ? o.w : 640;
        rs.height = o.h > 0 ? o.h : 360;
        rs.rays_per_frame = o.rays > 0 ? o.rays : 1 << 18;
        rs.quality = o.quality == 0 ? Quality::Realtime : Quality::Offline;
        if (o.bounces >= 0) rs.max_bounces = o.bounces;
        auto t0 = Clock::now();
        auto px = cpu_image(ds, rs);
        std::printf("CPU reference %dx%d, %d rays: %.0f ms\n", rs.width, rs.height, rs.rays_per_frame, ms_since(t0));
        return stbi_write_png(o.out.c_str(), rs.width, rs.height, 4, px.data(), rs.width * 4) ? 0 : 1;
    }

    d3::gfx::Context ctx;
    d3::gfx::ContextDesc cd;
    cd.needSwapchain = false;
    cd.validation = o.validation;
    if (!ctx.init(cd) || !ctx.selectQueue(VK_NULL_HANDLE)) return 1;
    int rc = 0;
    {
        Renderer2D r;
        r.init(ctx);
        if (!r.upload(ds.scene)) {
            std::fprintf(stderr, "%s\n", r.last_error().c_str());
            rc = 1;
        }
        if (o.bench) {
            rc = run_bench(r, ctx, ds, rs, o);
        } else if (o.seq) {
            rs.width = o.w > 0 ? o.w : 2560;
            rs.height = o.h > 0 ? o.h : 1440;
            rs.quality = o.quality == 0 ? Quality::Realtime : Quality::Offline;
            rs.rays_per_frame = o.rays > 0 ? o.rays : 1 << 21;
            rs.max_bounces = o.bounces >= 0 ? o.bounces : 12;
            int last = o.to >= 0 ? std::min(o.to, o.frames - 1) : o.frames - 1;
            std::vector<uint8_t> px, done;
            std::thread writer;  // PNG encoding overlaps the next frame's GPU work
            bool write_ok = true;
            stbi_write_png_compression_level = 2;
            auto t0 = Clock::now();
            // Afterglow (see DemoScene::afterglow): kept light in linear RGB, frames before
            // --from are rendered (not written) so a partial range matches a full run.
            std::vector<float> glow_acc, to_lin(256);
            for (int i = 0; i < 256; ++i) {
                float c = i / 255.0f;
                to_lin[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
            }
            std::vector<uint8_t> to_srgb(65536);
            for (int i = 0; i < 65536; ++i) {
                float v = i / 65535.0f;
                float e = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
                to_srgb[i] = uint8_t(std::clamp(e * 255.0f + 0.5f, 0.0f, 255.0f));
            }
            int first = o.from;
            {
                DemoScene probe;
                build_demo_scene(o.scene, float(o.from) / o.fps, probe);
                if (probe.afterglow > 0) first = std::max(0, o.from - int(o.fps));
            }
            for (int f = first; f <= last && !rc; ++f) {
                float t = float(f) / o.fps;
                DemoScene fs;
                build_demo_scene(o.scene, t, fs);
                RenderSettings2 frs = rs;  // same seed every frame
                frs.exposure_ev = (o.ev > -99 ? o.ev : 0.0f) + fs.exposure_ev;
                frs.haze = o.haze >= 0 ? o.haze : fs.haze;
                frs.ambient = fs.ambient;
                frs.surface_gain = fs.surface_gain;
                frs.glow = fs.glow;
                if (!r.upload(fs.scene)) rc = 1;
                if (!r.render_to_rgba8(fs.camera, frs, px)) rc = 1;
                if (!rc && fs.afterglow > 0) {
                    float keep = std::pow(fs.afterglow, 120.0f / float(o.fps));
                    if (glow_acc.size() != px.size()) glow_acc.assign(px.size(), 0.0f);
                    for (size_t i = 0; i < px.size(); ++i) {
                        if ((i & 3) == 3) continue;
                        float v = std::max(to_lin[px[i]], glow_acc[i] * keep);
                        glow_acc[i] = v;
                        px[i] = to_srgb[size_t(std::min(v, 1.0f) * 65535.0f + 0.5f)];
                    }
                }
                if (f < o.from) continue;  // afterglow warm-up
                if (writer.joinable()) writer.join();
                if (!write_ok) rc = 1;
                if (!rc) {
                    done.swap(px);
                    std::string name(1024, ' ');
                    name.resize(size_t(std::snprintf(name.data(), name.size(), "%s/%04d.png", o.out.c_str(), f)));
                    int W = rs.width, H = rs.height;
                    writer = std::thread([&done, &write_ok, name, W, H] {
                        write_ok = stbi_write_png(name.c_str(), W, H, 4, done.data(), W * 4) != 0;
                    });
                }
                if (f == o.from || f % 30 == 0)
                    std::printf("frame %d t=%.3f gpu %.1f ms, %.1f s elapsed\n", f, t, r.last_gpu_ms(), ms_since(t0) * 1e-3);
                std::fflush(stdout);
            }
            if (writer.joinable()) writer.join();
            if (!write_ok) rc = 1;
            std::printf("g2d seq %s frames %d..%d -> %s: %.1f s\n", o.scene.c_str(), o.from, last, o.out.c_str(),
                        ms_since(t0) * 1e-3);
        } else {
            rs.width = o.w > 0 ? o.w : 1920;
            rs.height = o.h > 0 ? o.h : 1080;
            rs.quality = o.quality == 0 ? Quality::Realtime : Quality::Offline;
            rs.rays_per_frame = o.rays > 0 ? o.rays : (rs.quality == Quality::Offline ? 1 << 23 : 1 << 18);
            if (o.bounces >= 0) rs.max_bounces = o.bounces;
            else if (rs.quality == Quality::Offline) rs.max_bounces = 12;
            std::vector<uint8_t> px;
            auto t0 = Clock::now();
            if (!r.render_to_rgba8(ds.camera, rs, px)) {
                std::fprintf(stderr, "%s\n", r.last_error().c_str());
                rc = 1;
            }
            double wall = ms_since(t0);
            if (!rc && !stbi_write_png(o.out.c_str(), rs.width, rs.height, 4, px.data(), rs.width * 4)) rc = 1;
            std::printf("g2d shot %s -> %s (%dx%d, %s, %d rays): %.1f ms wall, gpu %.1f ms\n", o.scene.c_str(),
                        o.out.c_str(), rs.width, rs.height, rs.quality == Quality::Offline ? "offline" : "realtime",
                        rs.rays_per_frame, wall, r.last_gpu_ms());
            if (rs.method == Method::Wedge) {
                auto ws = r.wedge_stats();
                std::printf("  wedge: pairs %u wedges %u (wanted %u) rays %u unresolved %u\n", ws.pairs, ws.drawn, ws.wanted,
                            ws.traces, ws.unresolved);
            }
        }
        r.shutdown();
    }
    ctx.shutdown();
    if (o.validation) {
        std::printf("validation: %u errors, %u warnings\n", d3::gfx::validationErrorCount(), d3::gfx::validationWarningCount());
        if (d3::gfx::validationErrorCount()) rc = 1;
    }
    return rc;
}
