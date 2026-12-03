// d3graphics2d GPU renderer vs the CPU reference, robustness, determinism, headless PNG.
// Needs a Vulkan device; validation layers are enabled when installed and must stay clean.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>

#include "d3/g2d/renderer2d.h"
#include "g2d_test.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace d3::g2d;

static d3::gfx::Context* g_ctx = nullptr;
static Renderer2D* g_r = nullptr;

// Beam -> 45 degree mirror -> up onto a diffuse ceiling (lit band = the "spot").
static Scene2 mirror_scene() {
    Scene2 s;
    Material2 mir;
    mir.kind = Surf::Mirror;
    mir.albedo = vec3(0.95f, 0.95f, 0.95f);
    int m = s.add_material(mir);
    Material2 wall;
    wall.kind = Surf::Diffuse;
    wall.albedo = vec3(0.8f, 0.8f, 0.8f);
    int w = s.add_material(wall);
    s.add_segment(vec2(0.6f, -0.6f), vec2(1.4f, 0.2f), m);  // 45 degrees
    s.add_polygon({Polygon2{{vec2(-8, 3), vec2(8, 3), vec2(8, 3.5f), vec2(-8, 3.5f)}}}, w, 0.2f, 0.2f);
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = vec2(-6, -0.1f);
    l.dir = vec2(1, 0);
    l.width = 0.3f;
    l.power = 1.0f;
    l.spectral = false;
    s.add_light(l);
    s.build();
    return s;
}

struct Stats {
    double sum = 0, cx = 0, cy = 0, w = 0;
    bool finite = true;
};
// Luminance sum over the image and the centroid of light in rows [y0, y1).
static Stats stats(const std::vector<float>& img, int W, int H, int y0, int y1) {
    Stats s;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float* p = &img[(size_t(y) * W + x) * 3];
            if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) s.finite = false;
            double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            s.sum += l;
            if (y >= y0 && y < y1) {
                s.cx += l * (x + 0.5);
                s.cy += l * (y + 0.5);
                s.w += l;
            }
        }
    if (s.w > 0) s.cx /= s.w, s.cy /= s.w;
    return s;
}

static bool gpu_render(const Scene2& s, const Camera2& cam, const RenderSettings2& rs, std::vector<float>* lin,
                       std::vector<uint8_t>* rgba) {
    g_r->upload(s);
    std::vector<uint8_t> px;
    if (!g_r->render_to_rgba8(cam, rs, rgba ? *rgba : px)) return false;
    if (lin) return g_r->readback_linear(*lin);
    return true;
}

G2D_TEST(gpu_matches_cpu_reference) {
    Scene2 s = mirror_scene();
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs;
    rs.width = 320;
    rs.height = 180;
    rs.rays_per_frame = 1 << 16;
    rs.quality = Quality::Offline;
    rs.seed = 42;
    // The CPU reference is the ray method (the wedge method is checked against the GPU ray
    // method in test_g2d_wedge.cpp; this scene's diffuse ceiling makes the two differ in noise).
    rs.method = Method::Rays;
    std::vector<float> cpu = render_reference(s, cam, rs), gpu;
    G2D_CHECK(gpu_render(s, cam, rs, &gpu, nullptr));
    // Ceiling at y = 3..3.5 m -> rows 0..22 at 22.5 px/m (top edge is y = 4).
    const int y0 = int((4.0f - 3.5f) * 22.5f), y1 = int((4.0f - 3.0f) * 22.5f) + 1;
    Stats a = stats(cpu, 320, 180, y0, y1), b = stats(gpu, 320, 180, y0, y1);
    if (std::getenv("G2D_DEBUG"))
        for (int y = y0 - 2; y < y1 + 2; ++y) {
            double rc = 0, rg = 0;
            for (int x = 0; x < 320; ++x) rc += cpu[(size_t(y) * 320 + x) * 3 + 1], rg += gpu[(size_t(y) * 320 + x) * 3 + 1];
            std::printf("  row %d cpu %.3f gpu %.3f\n", y, rc, rg);
        }
    std::printf("  cpu sum %.1f spot (%.2f, %.2f) | gpu sum %.1f spot (%.2f, %.2f)\n", a.sum, a.cx, a.cy, b.sum, b.cx, b.cy);
    G2D_CHECK(a.finite && b.finite);
    G2D_CHECK(a.w > 0 && b.w > 0);
    G2D_NEAR(b.sum / a.sum, 1.0, 0.02);
    G2D_NEAR(b.cx, a.cx, 1.0);
    G2D_NEAR(b.cy, a.cy, 1.0);
    G2D_NEAR(b.w / a.w, 1.0, 0.02);
    // The spot is where the optics say: the reflected beam rises at x = 1.1 m -> column 160 + 24.75.
    G2D_NEAR(a.cx, 160 + 1.1 * 22.5, 3.0);
    // Per-pixel agreement on most of the energy.
    double diff = 0;
    for (size_t i = 0; i < cpu.size(); ++i) diff += std::fabs(cpu[i] - gpu[i]);
    double tot = 0;
    for (float v : cpu) tot += v;
    std::printf("  mean abs pixel difference: %.3f%% of the energy\n", 100.0 * diff / tot);
    G2D_CHECK(diff / tot < 0.05);
}

G2D_TEST(gpu_matches_cpu_spectral_prism) {
    Scene2 s;
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.6f;
    gl.abbe = 11;
    gl.albedo = vec3(1, 1, 1);
    int g = s.add_material(gl);
    s.add_polygon({Polygon2{{vec2(-1.3f, -1.0f), vec2(1.3f, -1.0f), vec2(0, 1.25f)}}}, g, 0.05f, 0.05f);
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = vec2(-6, -0.9f);
    l.dir = normalize(vec2(1, 0.22f));
    l.width = 0.15f;
    l.spectral = true;
    s.add_light(l);
    s.build();
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs;
    rs.width = 256;
    rs.height = 144;
    rs.rays_per_frame = 1 << 16;
    rs.quality = Quality::Offline;
    std::vector<float> cpu = render_reference(s, cam, rs), gpu;
    G2D_CHECK(gpu_render(s, cam, rs, &gpu, nullptr));
    double sc[3] = {0, 0, 0}, sg[3] = {0, 0, 0};
    for (size_t i = 0; i < cpu.size(); ++i) sc[i % 3] += cpu[i], sg[i % 3] += gpu[i];
    for (int c = 0; c < 3; ++c) G2D_NEAR(sg[c] / sc[c], 1.0, 0.02);
}

G2D_TEST(light2d_grazing_vertex_no_nan_gpu) {
    Scene2 s;
    Material2 ab;
    ab.kind = Surf::Absorber;
    int abs_id = s.add_material(ab);
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.5f;
    gl.abbe = 20;
    gl.albedo = vec3(1, 1, 1);
    int glass_id = s.add_material(gl);
    s.add_polygon({Polygon2{{vec2(-3, -3), vec2(3, -3), vec2(3, 3), vec2(-3, 3)}}}, abs_id);
    s.add_polygon({Polygon2{{vec2(1, 0), vec2(2, 1), vec2(1, 2), vec2(0, 1)}}}, glass_id);
    s.add_polygon({Polygon2{{vec2(-2, -2), vec2(-0.5f, -2), vec2(-2, -0.5f)}}}, glass_id);
    // Point lights sitting exactly on the line through vertices, one inside the diamond.
    for (vec2 p : {vec2(0, 0), vec2(1, 1), vec2(-1.8f, -1.8f)}) {
        Light2 l;
        l.kind = Light2::Point;
        l.pos = p;
        l.spectral = true;
        s.add_light(l);
    }
    s.build();
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs;
    rs.width = 320;
    rs.height = 180;
    rs.rays_per_frame = 1 << 18;  // 2^18 rays: many pass exactly through vertices
    rs.max_bounces = 32;
    rs.quality = Quality::Offline;
    std::vector<float> img;
    G2D_CHECK(gpu_render(s, cam, rs, &img, nullptr));
    const float k = 180.0f / 8.0f;
    double outside = 0, inside = 0;
    bool finite = true;
    for (int y = 0; y < 180; ++y)
        for (int x = 0; x < 320; ++x) {
            const float* p = &img[(size_t(y) * 320 + x) * 3];
            for (int c = 0; c < 3; ++c) finite &= std::isfinite(p[c]);
            float wx = (x + 0.5f - 160) / k, wy = (90 - y - 0.5f) / k;
            bool out = std::fabs(wx) > 3.0f + 1.5f / k || std::fabs(wy) > 3.0f + 1.5f / k;
            (out ? outside : inside) += p[0] + p[1] + p[2];
        }
    G2D_CHECK(finite);
    G2D_CHECK(inside > 0);
    std::printf("  light inside %.1f, leaked outside %.6f\n", inside, outside);
    G2D_CHECK(outside == 0);
}

G2D_TEST(gpu_same_seed_same_image) {
    Scene2 s = mirror_scene();
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs;
    rs.width = 256;
    rs.height = 144;
    rs.rays_per_frame = 1 << 17;
    rs.seed = 7;
    rs.bounce = Bounce::Beams;  // the seed picks the directions of the diffuse fan (a glow bounce has none)
    std::vector<uint8_t> a, b, c;
    G2D_CHECK(gpu_render(s, cam, rs, nullptr, &a));
    G2D_CHECK(gpu_render(s, cam, rs, nullptr, &b));
    G2D_CHECK(a == b);  // bit-identical: integer accumulation, deterministic sampling
    rs.seed = 8;
    G2D_CHECK(gpu_render(s, cam, rs, nullptr, &c));
    G2D_CHECK(a != c);
    // Accumulation keeps adding when nothing changes.
    rs.accumulate = true;
    g_r->upload(s);
    std::vector<uint8_t> px;
    for (int i = 0; i < 3; ++i) g_r->render_to_rgba8(cam, rs, px);
    G2D_CHECK(g_r->rays_accumulated() == 3u * (1u << 17));
}

G2D_TEST(headless_render_png) {
    Scene2 s;
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.6f;
    gl.abbe = 11;
    gl.albedo = vec3(1, 1, 1);
    int g = s.add_material(gl);
    Material2 wall;
    wall.albedo = vec3(0.7f, 0.7f, 0.7f);
    int w = s.add_material(wall);
    s.add_polygon({Polygon2{{vec2(-1.3f, -1.0f), vec2(1.3f, -1.0f), vec2(0, 1.25f)}}}, g, 0.06f, 0.06f);
    s.add_polygon({Polygon2{{vec2(6.5f, -5), vec2(7.5f, -5), vec2(7.5f, 5), vec2(6.5f, 5)}}}, w);
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = vec2(-8, -0.9f);
    l.dir = normalize(vec2(1, 0.22f));
    l.width = 0.15f;
    s.add_light(l);
    s.build();
    Camera2 cam{vec2(0, 0), 9.0f};
    RenderSettings2 rs;
    rs.width = 512;
    rs.height = 288;
    rs.rays_per_frame = 1 << 18;
    rs.quality = Quality::Realtime;
    std::vector<uint8_t> px;
    G2D_CHECK(gpu_render(s, cam, rs, nullptr, &px));
    G2D_CHECK(px.size() == size_t(512) * 288 * 4);
    int bright = 0;
    for (size_t i = 0; i < px.size(); i += 4) bright += (px[i] + px[i + 1] + px[i + 2]) > 200;
    G2D_CHECK(bright > 200);
    const char* path = "g2d_headless.png";
    G2D_CHECK(stbi_write_png(path, 512, 288, 4, px.data(), 512 * 4) != 0);
    FILE* f = std::fopen(path, "rb");
    G2D_CHECK(f != nullptr);
    if (f) {
        std::fseek(f, 0, SEEK_END);
        G2D_CHECK(std::ftell(f) > 1000);
        std::fclose(f);
    }
    std::printf("  wrote %s, %d bright pixels, gpu %.3f ms\n", path, bright, g_r->last_gpu_ms());
}

G2D_TEST(gpu_empty_scene_and_resize) {
    Scene2 s;
    Camera2 cam{vec2(0, 0), 5.0f};
    RenderSettings2 rs;
    rs.width = 64;
    rs.height = 32;
    std::vector<uint8_t> px;
    G2D_CHECK(gpu_render(s, cam, rs, nullptr, &px));
    rs.width = 1;  // degenerate sizes are clamped, never zero
    rs.height = 0;
    G2D_CHECK(gpu_render(s, cam, rs, nullptr, &px));
    G2D_CHECK(px.size() == 4);
}

// The GPU renderer refuses invalid scenes and settings (message, nothing recorded) and keeps
// working afterwards.
G2D_TEST(g2d_rejects_oversized_and_nonfinite_input_gpu) {
    Scene2 good = mirror_scene();
    Scene2 bad = good;
    bad.prims[0].b.y = std::nanf("");
    G2D_CHECK(!g_r->upload(bad));
    std::printf("  upload error: %s\n", g_r->last_error().c_str());
    G2D_CHECK(!g_r->last_error().empty());
    bad = good;
    bad.shapes[0].material = 1000;  // would read past the material buffer
    G2D_CHECK(!g_r->upload(bad));
    G2D_CHECK(g_r->upload(good) && g_r->last_error().empty());
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs;
    rs.width = 9000;  // over Limits2::kMaxImageSize
    std::vector<uint8_t> px;
    G2D_CHECK(!g_r->render_to_rgba8(cam, rs, px));
    std::printf("  render error: %s\n", g_r->last_error().c_str());
    rs.width = 64;
    rs.height = 36;
    rs.max_bounces = 1000;
    G2D_CHECK(!g_r->render_to_rgba8(cam, rs, px));
    rs.max_bounces = 8;
    rs.rays_per_frame = 1 << 30;
    G2D_CHECK(!g_r->render_to_rgba8(cam, rs, px));
    rs.rays_per_frame = 1 << 14;
    Camera2 bad_cam{vec2(0, std::numeric_limits<float>::infinity()), 8.0f};
    G2D_CHECK(!g_r->render_to_rgba8(bad_cam, rs, px));
    G2D_CHECK(g_r->render_to_rgba8(cam, rs, px) && px.size() == size_t(64) * 36 * 4);
}

// ---- uploads of moving scenes -----------------------------------------------------------

// Records into its own command buffers and submits like an engine frame loop: `inflight`
// frames may run on the GPU while the next one is recorded (no waiting in between).
struct FrameLoop {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd[2] = {};
    VkFence fence[2] = {};
    uint32_t frame = 0;
    explicit FrameLoop(d3::gfx::Context& c) {
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pi.queueFamilyIndex = c.queueFamily;
        vkCreateCommandPool(c.device, &pi, nullptr, &pool);
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 2;
        vkAllocateCommandBuffers(c.device, &ai, cmd);
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (VkFence& f : fence) vkCreateFence(c.device, &fi, nullptr, &f);
    }
    ~FrameLoop() {
        vkDeviceWaitIdle(g_ctx->device);
        for (VkFence f : fence) vkDestroyFence(g_ctx->device, f, nullptr);
        vkDestroyCommandPool(g_ctx->device, pool, nullptr);
    }
    // Waits until this slot's previous frame is done (the engine's fence wait), outside the
    // measured part.
    VkCommandBuffer begin_wait() {
        const uint32_t s = frame % 2;
        vkWaitForFences(g_ctx->device, 1, &fence[s], VK_TRUE, UINT64_MAX);
        vkResetFences(g_ctx->device, 1, &fence[s]);
        return cmd[s];
    }
    static void begin(VkCommandBuffer c) {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(c, &bi);
    }
    void submit(VkCommandBuffer c) {
        vkEndCommandBuffer(c);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &c;
        vkQueueSubmit(g_ctx->queue, 1, &si, fence[frame % 2]);
        ++frame;
    }
};

static std::vector<vec2> rect(vec2 c, vec2 half, float rot) {
    const float cs = std::cos(rot), sn = std::sin(rot);
    std::vector<vec2> p;
    for (vec2 o : {vec2(-half.x, -half.y), vec2(half.x, -half.y), vec2(half.x, half.y), vec2(-half.x, half.y)})
        p.push_back(vec2(c.x + o.x * cs - o.y * sn, c.y + o.x * sn + o.y * cs));
    return p;
}

// The engine's templates/2d-empty as a light scene (built like its bridge: from scratch every
// frame, no BVH build), with the bodies moving and turning over time t.
static Scene2 engine_scene(float t) {
    Scene2 s;
    auto solid = [&](vec3 c) {
        Material2 m;
        m.kind = Surf::Diffuse;
        m.albedo = c;
        return s.add_material(m);
    };
    s.add_polygon({Polygon2{rect(vec2(0, -1.5f), vec2(9, 0.5f), 0)}}, solid(vec3(0.22f, 0.24f, 0.28f)));
    s.add_polygon({Polygon2{rect(vec2(-3 + 2 * std::sin(t), 1.5f), vec2(0.5f, 0.5f), 0.3f + t)}},
                  solid(vec3(0.95f, 0.55f, 0.2f)));
    s.add_polygon({Polygon2{rect(vec2(-2.4f, 3.5f - std::fabs(std::sin(1.3f * t))), vec2(0.6f, 0.4f), -0.2f - 0.5f * t)}},
                  solid(vec3(0.3f, 0.6f, 0.95f)));
    std::vector<vec2> ball;
    for (int i = 0; i < 24; ++i) {
        float a = 6.2831853f * i / 24;
        ball.push_back(vec2(-3.6f + std::cos(0.7f * t) + 0.45f * std::cos(a), 5 - t * 0.1f + 0.45f * std::sin(a)));
    }
    s.add_polygon({Polygon2{ball}}, solid(vec3(0.5f, 0.85f, 0.4f)));
    Material2 mir;
    mir.kind = Surf::Mirror;
    s.add_segment(vec2(5 - 0.5657f, 7 + 0.5657f), vec2(5 + 0.5657f, 7 - 0.5657f), s.add_material(mir), 0.04f);
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.5f;
    s.add_polygon({Polygon2{rect(vec2(5, 3), vec2(0.9f, 0.5f), 0.35f)}}, s.add_material(gl));
    Light2 b;
    b.kind = Light2::Beam;
    b.pos = vec2(-8, 7);
    b.dir = vec2(1, 0);
    b.width = 0.12f;
    b.power = 1.5f;
    s.add_light(b);
    Light2 p;
    p.kind = Light2::Point;
    p.pos = vec2(7.5f, 7.5f);
    p.power = 0.15f;
    p.temperature_k = 3200;
    s.add_light(p);
    return s;
}

static RenderSettings2 engine_settings() {
    RenderSettings2 rs;
    rs.width = 1920;
    rs.height = 1080;
    rs.quality = Quality::Realtime;
    rs.rays_per_frame = 1 << 18;
    rs.max_bounces = 12;
    rs.ambient = 0;
    rs.haze = 0.6f;
    rs.exposure_ev = -0.5f;
    return rs;
}

// Moving objects re-upload the scene every frame: upload() + render() must only record
// (no waiting for the GPU). CPU time of upload + render over 600 frames, Release; the
// timing limit (median <= 0.3 ms) is asserted with D3_G2D_PERF_ASSERT=1 (CI machines vary).
G2D_TEST(upload_does_not_block) {
    FrameLoop loop(*g_ctx);
    const Camera2 cam{vec2(0, 3), 10.5f};
    const RenderSettings2 rs = engine_settings();
    std::vector<double> ms;
    const int warm = 30, frames = 600;
    for (int i = 0; i < warm + frames; ++i) {
        Scene2 s = engine_scene(float(i) / 60.0f);
        VkCommandBuffer cmd = loop.begin_wait();
        auto t0 = std::chrono::steady_clock::now();
        G2D_CHECK(g_r->upload(s));
        FrameLoop::begin(cmd);
        g_r->render(cam, rs, cmd);
        auto t1 = std::chrono::steady_clock::now();
        loop.submit(cmd);
        if (i >= warm) ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    vkDeviceWaitIdle(g_ctx->device);
    g_r->poll_timestamps();
    std::sort(ms.begin(), ms.end());
    const double med = ms[ms.size() / 2], p95 = ms[ms.size() * 95 / 100], mx = ms.back();
    std::printf("  upload + render CPU over %d moving frames (1080p): median %.3f ms, p95 %.3f ms, max %.3f ms; GPU %.3f ms\n",
                frames, med, p95, mx, g_r->last_gpu_ms());
    for (const auto& p : g_r->pass_times()) std::printf("    %s %.3f ms\n", p.name, p.ms);
    G2D_CHECK(g_r->last_error().empty());
    if (const char* e = std::getenv("D3_G2D_PERF_ASSERT"); e && *e && *e != '0') G2D_CHECK(med <= 0.3);
}

// A light beam across the view, an absorbing post that moves: the shadow follows the post in
// the same frame (upload + render recorded together), and the incrementally updated scene
// (refitted BVH, partial copies) renders like a freshly uploaded one.
static Scene2 post_scene(float x) {
    Scene2 s;
    Material2 ab;
    ab.kind = Surf::Absorber;
    int a = s.add_material(ab);
    Material2 wall;
    wall.albedo = vec3(0.8f, 0.8f, 0.8f);
    int w = s.add_material(wall);
    s.add_polygon({Polygon2{rect(vec2(x, 0), vec2(0.3f, 1.5f), 0)}}, a, 0.1f, 0.1f);
    s.add_polygon({Polygon2{rect(vec2(5.5f, 0), vec2(0.3f, 3), 0)}}, w);
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = vec2(-6, 0);
    l.dir = vec2(1, 0);
    l.width = 1.0f;
    l.spectral = false;
    s.add_light(l);
    return s;
}

G2D_TEST(moved_object_shadow_same_frame) {
    const Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs;
    rs.width = 320;
    rs.height = 180;
    rs.quality = Quality::Realtime;
    const float k = 180 / 8.0f;
    auto lum = [&](const std::vector<float>& img, float x0, float x1) {  // beam rows, world x range
        double sum = 0;
        for (int y = 0; y < 180; ++y)
            for (int x = 0; x < 320; ++x) {
                float wx = (x + 0.5f - 160) / k, wy = (90 - y - 0.5f) / k;
                if (wx < x0 || wx > x1 || std::fabs(wy) > 0.3f) continue;
                const float* p = &img[(size_t(y) * 320 + x) * 3];
                sum += p[0] + p[1] + p[2];
            }
        return sum;
    };
    FrameLoop loop(*g_ctx);
    std::vector<float> img[2];
    std::vector<uint8_t> out;
    rs.ambient = 0.3f;  // shapes visible in the resolved image
    for (int f = 0; f < 2; ++f) {
        const float post = f == 0 ? -2.0f : 1.5f;
        VkCommandBuffer cmd = loop.begin_wait();
        G2D_CHECK(g_r->upload(post_scene(post)));
        FrameLoop::begin(cmd);
        g_r->render(cam, rs, cmd);
        loop.submit(cmd);
        vkDeviceWaitIdle(g_ctx->device);
        G2D_CHECK(g_r->readback_linear(img[f]));
        G2D_CHECK(g_r->readback_rgba8(out));
    }
    // Frame 0: post at x = -2: dark from -1.7 on. Frame 1: post at 1.5: lit up to 1.2, dark after 1.8.
    const double lit0 = lum(img[0], -5, -2.5), between0 = lum(img[0], -1.2, 0.8), behind0 = lum(img[0], 2.2, 4.8);
    const double between1 = lum(img[1], -1.2, 0.8), behind1 = lum(img[1], 2.2, 4.8);
    std::printf("  frame 0: before %.1f, between %.3f, behind %.3f; frame 1: between %.1f, behind %.3f\n", lit0,
                between0, behind0, between1, behind1);
    G2D_CHECK(lit0 > 0 && between0 < 1e-3 * lit0 && behind0 < 1e-3 * lit0);
    G2D_CHECK(between1 > 0.5 * lit0 * (2.0 / 2.5));  // newly lit where the post was in frame 0
    G2D_CHECK(behind1 < 1e-3 * lit0);
    // The same scene uploaded fresh into a second renderer.
    Renderer2D fresh;
    fresh.init(*g_ctx);
    std::vector<float> ref;
    fresh.upload(post_scene(1.5f));
    std::vector<uint8_t> px;
    G2D_CHECK(fresh.render_to_rgba8(cam, rs, px));
    G2D_CHECK(fresh.readback_linear(ref));
    double diff = 0, tot = 0;
    for (size_t i = 0; i < ref.size(); ++i) diff += std::fabs(ref[i] - img[1][i]), tot += ref[i];
    std::printf("  incremental vs fresh upload: %.2e of the energy\n", tot > 0 ? diff / tot : 0.0);
    G2D_CHECK(tot > 0 && diff <= 1e-4 * tot);
    // The resolved image too: shapes are drawn from the mask, which only moved shapes redo.
    int px_diff = 0;
    for (size_t i = 0; i < px.size() && i < out.size(); ++i) px_diff += std::abs(int(px[i]) - int(out[i])) > 1;
    std::printf("  resolved pixels differing: %d\n", px_diff);
    G2D_CHECK(px.size() == out.size() && px_diff == 0);
    fresh.shutdown();
}

int main(int argc, char** argv) {
    d3::gfx::Context ctx;
    d3::gfx::ContextDesc cd;
    cd.needSwapchain = false;
    cd.validation = std::getenv("D3_NO_VALIDATION") == nullptr;
    if (!ctx.init(cd) || !ctx.selectQueue(VK_NULL_HANDLE)) {
        std::printf("no Vulkan device: GPU tests skipped\n");
        return 0;
    }
    Renderer2D r;
    r.init(ctx);
    g_ctx = &ctx;
    g_r = &r;
    int rc = g2dtest::run_all(argc, argv);
    r.shutdown();
    ctx.shutdown();
    uint32_t errs = d3::gfx::validationErrorCount(), warns = d3::gfx::validationWarningCount();
    std::printf("validation: %u errors, %u warnings\n", errs, warns);
    if (errs) rc = 1;
    return rc;
}
