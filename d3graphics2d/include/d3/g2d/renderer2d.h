// d3graphics2d GPU renderer: Vulkan compute light tracing of a Scene2 (optics.h).
//
//   d3::gfx::Context ctx; ... ctx.init(desc); ctx.selectQueue(surface_or_null);
//   d3::g2d::Renderer2D r;  r.init(ctx);
//   r.upload(scene);                                  // geometry, materials, lights
//   r.render(cam, settings, cmd);                     // records compute work into cmd
//   ... submit cmd, wait ...
//   r.output()                                        // RGBA8 image, layout GENERAL
//   r.readback_rgba8(pixels);                         // or read it back
//
// Offline frames: render_to_rgba8() splits the rays into several submits (no driver
// timeout) and reads the result back. The same seed gives the same image bit for bit
// (integer accumulation), so animations do not shimmer between frames.
#pragma once

#include <cstdint>
#include <vector>

#include "d3/g2d/optics.h"
#include "d3/graphics/vk_context.h"

namespace d3::g2d {

class Renderer2D {
public:
    static constexpr uint32_t kBatchRays = 1u << 20;  // rays per dispatch (fixed point headroom)

    bool init(d3::gfx::Context& ctx);
    void shutdown();
    ~Renderer2D() { shutdown(); }

    // Geometry, materials and lights (blocking upload). Resets accumulation.
    void upload(const Scene2& scene);
    // Records the frame into cmd (outside a render pass). With settings.accumulate and
    // nothing changed since the last call, adds to the previous frames.
    void render(const Camera2& cam, const RenderSettings2& rs, VkCommandBuffer cmd);
    // Records, submits and waits (in chunks for big ray counts), then reads back RGBA8.
    bool render_to_rgba8(const Camera2& cam, const RenderSettings2& rs, std::vector<uint8_t>& out);

    // After the command buffer of render() has completed:
    bool readback_rgba8(std::vector<uint8_t>& out);  // width*height*4, top row first
    bool readback_linear(std::vector<float>& rgb);   // light before resolve, width*height*3 (tests)
    double last_gpu_ms() const { return gpu_ms_; }   // GPU time of the last completed render()
    void poll_timestamps() { fetch_timestamps(); }  // refresh last_gpu_ms() once the frame completed

    const d3::gfx::Image& output() const { return out_; }  // RGBA8 UNORM, VK_IMAGE_LAYOUT_GENERAL
    int width() const { return W_; }
    int height() const { return H_; }
    uint64_t rays_accumulated() const { return rays_total_; }

private:
    struct PC;
    void ensure_targets(int W, int H, int div);
    void write_descriptors();
    void record_range(const Camera2& cam, const RenderSettings2& rs, VkCommandBuffer cmd, uint32_t batch_begin,
                      uint32_t batch_end, bool begin_frame, bool end_frame);
    void fill_pc(PC& pc, const Camera2& cam, const RenderSettings2& rs) const;
    void fetch_timestamps();
    uint32_t prepare(const Camera2& cam, RenderSettings2& rs);  // returns the batch count

    d3::gfx::Context* ctx_ = nullptr;
    VkDescriptorSetLayout dsl_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool dpool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    VkPipeline trace_ = VK_NULL_HANDLE, fold_ = VK_NULL_HANDLE, mask_ = VK_NULL_HANDLE, resolve_ = VK_NULL_HANDLE,
               glow_ = VK_NULL_HANDLE;
    VkQueryPool queries_ = VK_NULL_HANDLE;
    bool queries_pending_ = false;

    d3::gfx::Buffer prims_, nodes_, index_, shapes_, materials_, lights_, accU_, accF_, mask_buf_, glowA_, glowB_;
    d3::gfx::Image out_;
    int W_ = 0, H_ = 0, div_ = 0, Wa_ = 0, Ha_ = 0, Wg_ = 0, Hg_ = 0;  // g: glow grid (1/4 res)
    uint32_t n_lights_ = 0, n_shapes_ = 0;
    float total_power_ = 0;

    // Change detection for accumulation / mask caching.
    bool scene_dirty_ = true, mask_dirty_ = true;
    Camera2 last_cam_{};
    RenderSettings2 last_rs_{};
    bool have_last_ = false;
    uint64_t rays_total_ = 0;
    uint32_t frame_in_accum_ = 0;
    uint32_t frame_seed_ = 0;
    double gpu_ms_ = 0;
    Scene2 scene_;  // kept for light setup when the ray count changes
    uint32_t lights_for_rays_ = 0;
    void upload_lights(uint32_t total_rays);
};

}  // namespace d3::g2d
