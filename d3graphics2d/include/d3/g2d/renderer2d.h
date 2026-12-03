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
#include <string>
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

    // Geometry, materials and lights (blocking upload). Resets accumulation. An invalid
    // scene (validate_scene: not finite, beyond Limits2, bad indices) is refused: false,
    // last_error() says why, and an empty scene is used instead.
    bool upload(const Scene2& scene);
    // Records the frame into cmd (outside a render pass). With settings.accumulate and
    // nothing changed since the last call, adds to the previous frames. Invalid settings
    // or camera (validate_settings) record nothing and set last_error().
    void render(const Camera2& cam, const RenderSettings2& rs, VkCommandBuffer cmd);
    // Records, submits and waits (in chunks for big ray counts), then reads back RGBA8.
    // false (with last_error()) for invalid settings.
    bool render_to_rgba8(const Camera2& cam, const RenderSettings2& rs, std::vector<uint8_t>& out);
    const std::string& last_error() const { return error_; }

    // After the command buffer of render() has completed:
    bool readback_rgba8(std::vector<uint8_t>& out);  // width*height*4, top row first
    bool readback_linear(std::vector<float>& rgb);   // light before resolve, width*height*3 (tests)
    double last_gpu_ms() const { return gpu_ms_; }   // GPU time of the last completed render()
    void poll_timestamps() { fetch_timestamps(); }  // refresh last_gpu_ms() once the frame completed
    // GPU time per pass of the last completed render() (ms; passes repeated per batch are summed).
    struct PassTime {
        const char* name;
        double ms;
    };
    const std::vector<PassTime>& pass_times() const { return pass_ms_; }
    // Wedge method diagnostics of the last frame (blocking readback): wedges drawn, wedges
    // wanted before the buffer cap, ray pairs.
    struct WedgeStats {
        uint32_t drawn = 0, wanted = 0, pairs = 0;
        uint32_t traces = 0, unresolved = 0, full_paths = 0;
        uint32_t bvh_nodes = 0, bvh_prims = 0;  // wedge BVH (shared memory up to 384 / 768)
        std::vector<uint32_t> intervals_per_round;  // rays traced, intervals left unmatched, paths at the segment cap
    };
    WedgeStats wedge_stats();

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
    void record_wedges(VkCommandBuffer cmd, PC& pc);
    void ensure_wedge_buffers(uint32_t n_pairs);
    void fetch_timestamps();
    void mark(VkCommandBuffer cmd, const char* name);  // timestamp after the pass just recorded
    uint32_t prepare(const Camera2& cam, RenderSettings2& rs);  // returns the batch count

    d3::gfx::Context* ctx_ = nullptr;
    VkDescriptorSetLayout dsl_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool dpool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    VkPipeline trace_ = VK_NULL_HANDLE, fold_ = VK_NULL_HANDLE, mask_ = VK_NULL_HANDLE, resolve_ = VK_NULL_HANDLE,
               glow_ = VK_NULL_HANDLE, wedge_ = VK_NULL_HANDLE, scan_ = VK_NULL_HANDLE, wfold_ = VK_NULL_HANDLE,
               relief_ = VK_NULL_HANDLE;
    // Wedge light target per quality: [0] half float (Realtime: twice the blend rate),
    // [1] 32-bit float when it can blend (Offline), else half float.
    VkPipeline wdraw_[2] = {};
    VkRenderPass wpass_[2] = {};
    VkFormat wformat_[2] = {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT};
    int wq_ = 0;  // which one the current targets use
    VkFramebuffer wfb_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkQueryPool queries_ = VK_NULL_HANDLE;
    bool queries_pending_ = false;
    static constexpr uint32_t kMaxQueries = 64;
    uint32_t n_queries_ = 0;
    const char* query_names_[kMaxQueries] = {};
    std::vector<PassTime> pass_ms_;

    d3::gfx::Buffer prims_, nodes_, index_, shapes_, materials_, lights_, accU_, accF_, mask_buf_, glowA_, glowB_;
    d3::gfx::Buffer wedges_, pair_counts_, draw_args_, wnodes_, windex_, intervals_;
    d3::gfx::Buffer wanted_host_;  // host-visible copy of draw_args_[0..31] (wanted counts of last frame)
    d3::gfx::Buffer ray_tab_, segpool_, ray_req_;  // traced paths of the wedge method
    d3::gfx::Buffer reliefs_;                      // per accumulation pixel relief data (g2d_relief.comp)
    uint32_t ray_cap_ = 0, seg_cap_ = 0, n_base_rays_ = 0;
    uint32_t wedge_cap_ = 0, iv_cap_ = 0, n_pairs_ = 0;
    uint32_t refine_rounds_ = 1;  // refinement rounds recorded per frame (max depth + 1)
    uint32_t wnode_count_ = 0, wprim_count_ = 0;  // wedge BVH size (shared memory when small)
    d3::gfx::Image out_, wimg_;
    int W_ = 0, H_ = 0, div_ = 0, Wa_ = 0, Ha_ = 0, Wg_ = 0, Hg_ = 0;  // g: glow grid (1/4 res)
    uint32_t n_lights_ = 0, n_shapes_ = 0;
    float total_power_ = 0;
    float dispersion_ = 0;  // strongest glass dispersion of the scene (wedge layers)
    bool scatter_ = false;  // the scene has diffuse / rough surfaces (wedge layers)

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
    std::string error_;
    uint32_t lights_for_rays_ = 0;
    uint64_t lights_cfg_ = ~0ull;  // wedge layer/sample configuration of the uploaded lights
    void upload_lights(uint32_t total_rays, const RenderSettings2& rs, float px_per_m);
};

}  // namespace d3::g2d
