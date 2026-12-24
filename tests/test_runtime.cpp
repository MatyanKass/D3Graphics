// Glass and other things added, moved and removed while the renderer runs, and the size of the picture changed, on a real
// Vulkan device under the validation layer. A picture after changes must equal one of a renderer that started with that scene.
//   d3_runtime_tests [mode [part parts]]    mode: phone, flux, ultra, rt; all of them when left out
// Every part makes all changes; it compares every parts-th picture, starting with the part-th (from 0). All parts of a mode
// together make all comparisons.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>

#include "d3/graphics/renderer.h"
#include "d3/graphics/scene.h"
#include "d3/graphics/vk_context.h"
#ifdef D3_HAVE_FLUX
#include "flux_volume.h"
#endif

using namespace d3;
using namespace d3::gfx;

static int gFailed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++gFailed; } } while (0)

struct Mats { uint32_t wall, red, clear, frosted; };

static Scene room(Mats& m) {
    Scene s;
    auto mat = [&](vec3 a, float rough) { Material k; k.albedo = a; k.roughness = rough; return s.addMaterial(k); };
    m.wall = mat(vec3(0.7f), 0.9f);
    m.red = mat(vec3(0.7f, 0.1f, 0.1f), 0.8f);
    m.clear = mat(vec3(1.0f), 0.0f);
    m.frosted = m.clear;
    s.room.interiorMin = {0, 0, 0}; s.room.interiorMax = {4, 2.7f, 3.5f};
    s.room.windowMin = {1, 0.9f, 3.5f}; s.room.windowMax = {3, 2.2f, 3.5f};
    s.room.lampMaterial = m.red;
    const float t = 0.2f;
    MeshBuilder b;
    b.box({-t, -t, -t}, {4 + t, 0, 3.5f + t}); s.add(b, m.wall);
    b.box({-t, 2.7f, -t}, {4 + t, 2.7f + t, 3.5f + t}); s.add(b, m.wall);
    b.box({-t, 0, -t}, {0, 2.7f, 3.5f + t}); s.add(b, m.red);
    b.box({4, 0, -t}, {4 + t, 2.7f, 3.5f + t}); s.add(b, m.wall);
    b.box({0, 0, -t}, {4, 2.7f, 0}); s.add(b, m.wall);
    b.box({0, 0, 3.5f}, {4, 0.9f, 3.5f + t}); s.add(b, m.wall);
    b.box({0, 2.2f, 3.5f}, {4, 2.7f, 3.5f + t}); s.add(b, m.wall);
    b.box({0, 0.9f, 3.5f}, {1, 2.2f, 3.5f + t}); s.add(b, m.wall);
    b.box({3, 0.9f, 3.5f}, {4, 2.2f, 3.5f + t}); s.add(b, m.wall);
    b.box({1.2f, 0, 1.2f}, {1.5f, 0.6f, 1.5f}); s.add(b, m.red);
    return s;
}
static DrawItem addBox(Scene& s, vec3 mn, vec3 mx, uint32_t mat, DrawKind kind) {
    MeshBuilder b;
    b.box(mn, mx);
    s.add(b, mat, kind);
    return s.draws.back();
}

struct Shot { std::vector<unsigned char> px; };

struct Rig {
    Context& ctx;
    Scene& scene;
    Renderer r;
    RenderSettings set;
    Camera cam;
    Image target{};
    Buffer back{};
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    uint32_t w = 0, h = 0, frame = 0;
#ifdef D3_HAVE_FLUX
    std::unique_ptr<FluxVolume> flux;
#endif
    Rig(Context& c, Scene& s, int quality, int rt, bool withFlux) : ctx(c), scene(s) {
        set.glassQuality = quality; set.glassProbeSize = 64; set.glassProbeInterval = 1;
        set.compactFrame = quality < 3;  // not used with rays
        set.renderScale = 1; set.shadowResolution = 512; set.shadowSamples = 4; set.skySteps = 6; set.timeOfDayHours = 13;
        set.gi = false; set.bloom = true; set.taa = true; set.lampMode = 2; set.planarReflection = false;
        set.rtBackend = rt; set.rayTracing = rt == 0;
        cam.pos = {2, 1.4f, 0.3f}; cam.yaw = 0; cam.pitch = -0.35f; cam.fovY = 1.2f;
        if (!r.init(ctx, scene, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)) { std::printf("renderer does not start\n"); std::exit(1); }
#ifdef D3_HAVE_FLUX
        if (withFlux) {
            FluxOptions o;
            o.cells = 32; o.cellSize = 0.25f; o.budget = 20000;  // enough to be at rest within one shot
            flux = makeFluxVolume(scene, o);
            r.setIndirectVolume(flux.get());
            set.flux = true;
        }
#else
        (void)withFlux;
#endif
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = ctx.pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
        D3_VK_CHECK(vkAllocateCommandBuffers(ctx.device, &ai, &cmd));
        size(96, 72);
    }
    void size(uint32_t nw, uint32_t nh) {
        vkDeviceWaitIdle(ctx.device);
        if (target.image) { ctx.destroyImage(target); ctx.destroyBuffer(back); }
        w = nw; h = nh;
        target = ctx.createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        back = ctx.createBuffer(VkDeviceSize(w) * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        r.resize(w, h, set.renderScale, set.aoFullRes);
        r.setOutputs({target.view}, w, h, 0);
    }
    void run(int n, const std::function<void(int)>& each = nullptr, float dt = 1.0f / 60) {
        for (int i = 0; i < n; ++i) {
            if (each) each(i);
            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            vkBeginCommandBuffer(cmd, &bi);
            r.record(cmd, frame++ % Renderer::kFramesInFlight, 0, cam, set, dt, [](VkCommandBuffer) {});
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            b.oldLayout = b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = target.image; b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            VkBufferImageCopy c{};
            c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            c.imageExtent = {w, h, 1};
            vkCmdCopyImageToBuffer(cmd, target.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, back.buffer, 1, &c);
            vkEndCommandBuffer(cmd);
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            si.commandBufferCount = 1; si.pCommandBuffers = &cmd;
            D3_VK_CHECK(vkQueueSubmit(ctx.queue, 1, &si, VK_NULL_HANDLE));
            vkQueueWaitIdle(ctx.queue);
        }
    }
    // At rest: frames enough for both cubes and TAA (24 are too few), and half a second each, so that the exposure has settled as well.
    Shot shot(int n = 40) {
        run(n, nullptr, 0.5f);
        vmaInvalidateAllocation(ctx.allocator, back.alloc, 0, VK_WHOLE_SIZE);
        Shot s;
        s.px.resize(size_t(w) * h * 4);
        std::memcpy(s.px.data(), back.mapped, s.px.size());
        return s;
    }
    ~Rig() {
        vkDeviceWaitIdle(ctx.device);
        r.shutdown();
        vkFreeCommandBuffers(ctx.device, ctx.pool, 1, &cmd);
        ctx.destroyImage(target);
        ctx.destroyBuffer(back);
    }
};

static double differ(const Shot& a, const Shot& b) {  // mean, steps of 255
    if (a.px.size() != b.px.size()) return 1e9;
    double d = 0;
    for (size_t i = 0; i < a.px.size(); ++i) if (i % 4 != 3) d += std::abs(int(a.px[i]) - int(b.px[i]));
    return d / (double(a.px.size()) * 0.75);
}

int main(int argc, char** argv) {
    const char* only = argc > 1 ? argv[1] : nullptr;
    const int part = argc > 3 ? std::atoi(argv[2]) : 0, parts = argc > 3 ? std::atoi(argv[3]) : 1;
    bool known = !only;
    for (const char* k : {"phone", "flux", "ultra", "rt"}) known = known || std::strcmp(only, k) == 0;
    if (!known || argc == 3 || argc > 4 || parts < 1 || part < 0 || part >= parts) { std::printf("d3_runtime_tests [mode [part parts]]\n"); return 2; }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    Context ctx;
    ContextDesc cd;
    cd.needSwapchain = false; cd.validation = true; cd.rayTracing = true;
    if (!ctx.init(cd) || !ctx.selectQueue(VK_NULL_HANDLE)) { std::printf("no Vulkan device: skipped\n"); return 77; }

    int modes = 0, compared = 0;
    struct Mode { const char *key, *name; int quality; bool rt, flux; };
    for (const Mode& mode : {Mode{"phone", "phone", 1, false, false}, Mode{"flux", "high, Flux", 2, false, true}, Mode{"ultra", "ultra", 3, false, false}, Mode{"rt", "ray tracing", 2, true, false}}) {
        if (only && std::strcmp(only, mode.key) != 0) continue;
#ifndef D3_HAVE_FLUX
        if (mode.flux) continue;
#endif
        if (mode.rt && !ctx.rt.any()) { std::printf("%s: not on this device\n", mode.name); continue; }
        ++modes;
        const int rt = mode.rt ? 0 : 3;
        // The picture of a renderer that starts with the scene as it is.
        auto fresh = [&](const Scene& s, uint32_t w = 96, uint32_t h = 72) {
            Scene c = s;
            Rig f(ctx, c, mode.quality, rt, mode.flux);
            f.size(w, h);
            return f.shot();
        };
        Mats m;
        Scene s = room(m);
        Rig g(ctx, s, mode.quality, rt, mode.flux);
        // Compares, or in the parts that leave this comparison to another one only runs on for a few frames.
        int step = 0;
        auto mine = [&](int k) { return k % parts == part; };
        auto report = [&](const char* what, uint32_t w = 96, uint32_t h = 72) {
            if (!mine(step++)) { g.run(4); return; }
            const Shot now = g.shot();
            const double d = differ(now, fresh(s, w, h));
            std::printf("%-12s %-46s differs from a fresh start by %.2f of 255\n", mode.name, what, d);
            CHECK(d < 1.0);
            ++compared;
        };
        // After a change without a call: the raster picture is right at once; ray tracing steps aside until it is told.
        auto untold = [&] {
            if (!mode.rt) return;
            g.run(1);
            CHECK(std::strcmp(g.r.rtBackendName(), "off") == 0);
            g.r.sceneChanged();
            g.run(1);
            CHECK(std::strcmp(g.r.rtBackendName(), "off") != 0);
        };
        Shot empty;
        if (mine(1)) empty = g.shot();
        report("nothing changed (the measure itself)");

        // New geometry and material: glass where there was none.
        const DrawItem ball = addBox(s, {1.75f, 0.7f, 1.6f}, {2.25f, 1.2f, 2.0f}, m.clear, DrawKind::GlassOuter);
        g.r.sceneChanged();
        report("glass added");
        if (mine(1)) CHECK(differ(g.shot(1), empty) > 1.0);

        // The first frosted glass: the copies of the frame need smaller sizes from now on.
        Material fm; fm.albedo = vec3(1.0f); fm.roughness = 0.35f;
        m.frosted = s.addMaterial(fm);
        addBox(s, {2.4f, 0.6f, 1.7f}, {2.9f, 1.3f, 1.74f}, m.frosted, DrawKind::GlassOuter);
        g.r.sceneChanged();
        report("frosted glass and a material added");

        // One goes and another comes in the same frame, from the same geometry: the count stays.
        const size_t at = s.draws.size() - 2;
        s.draws.erase(s.draws.begin() + long(at));
        DrawItem copy = ball;
        copy.model = translate(vec3(-0.9f, 0.1f, 0.2f));
        s.draws.push_back(copy);
        untold();
        report("one removed, a copy of it added, no call");

        // An opaque thing goes from the middle of the list: all after it move up.
        s.draws.erase(s.draws.begin() + 9);
        untold();
        report("an opaque box removed from the middle, no call");

        // Moving every frame, through the edge of the picture and past the eye.
        g.run(24, [&](int i) { s.draws.back().model = translate(vec3(-0.9f + 0.1f * float(i), 0.1f, 0.2f - 0.09f * float(i))) * rotateY(0.1f * float(i)); });
        s.draws.back().model = translate(vec3(-0.5f, 0.1f, 0.0f));
        report("moved about");

        // Sizes, among them a single pixel, with glass in the picture and while it comes and goes.
        for (auto z : {std::pair<uint32_t, uint32_t>{33, 17}, {1, 1}, {160, 20}, {64, 128}}) { g.size(z.first, z.second); g.run(3); }
        const std::vector<DrawItem> kept = s.draws;
        s.draws.resize(s.draws.size() - 2);
        g.size(80, 60);
        untold();
        report("no glass left, another size", 80, 60);
        s.draws = kept;
        g.set.glassQuality = mode.quality == 3 ? 1 : 3;  // and another quality and colour format in between
        g.set.compactFrame = !g.set.compactFrame;
        g.run(3);
        g.set.glassQuality = mode.quality;
        g.set.compactFrame = !g.set.compactFrame;
        g.size(96, 72);
        untold();
        report("glass back, first size");

        const DrawItem last = s.draws.back();
        s.draws.clear();  // nothing at all
        g.run(3);
        s.draws = {last};
        g.run(3);
        s.draws = kept;
        g.r.sceneChanged();
        g.run(2);
    }
    if (!modes) { std::printf("nothing to do: skipped\n"); ctx.shutdown(); return 77; }
    CHECK(compared > 0);
    ctx.shutdown();
    std::printf("validation: %u errors, %u warnings\n", validationErrorCount(), validationWarningCount());
    CHECK(validationErrorCount() == 0);
    CHECK(validationWarningCount() == 0);
    std::printf(gFailed ? "%d checks FAILED\n" : "all checks passed\n", gFailed);
    return gFailed ? 1 : 0;
}
