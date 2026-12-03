// d3graphics2d GPU renderer (see renderer2d.h). Passes per frame:
//   mask (only when scene/camera/size change) -> [trace -> fold] x batches -> resolve.
#include "d3/g2d/renderer2d.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "spv/g2d_fold_comp.h"
#include "spv/g2d_glow_comp.h"
#include "spv/g2d_mask_comp.h"
#include "spv/g2d_resolve_comp.h"
#include "spv/g2d_trace_comp.h"

namespace d3::g2d {

using namespace d3::gfx;

struct Renderer2D::PC {
    float view_lt[2];
    float k, ka;
    int32_t out_size[2];
    int32_t acc_size[2];
    uint32_t first_ray, total_rays, batch_rays, n_lights;
    uint32_t max_bounces, seed, flags;
    float haze, surface_gain, tfar, fp_scale, resolve_scale, exposure_mul, ambient;
    uint32_t n_shapes, div;
    float glow;
    uint32_t glow_pass;  // g2d_glow.comp: 0 downsample, 1 horizontal blur, 2 vertical blur
    int32_t glow_size[2];
};
static_assert(sizeof(float) * 28 == 112, "push constant layout");

namespace {
struct GPrim {
    float ab[4];
    int32_t meta[4];
};
struct GNode {
    float box[4];
    int32_t meta[4];
};
struct GShape {
    int32_t meta[4];
    float geo[4];
    float box[4];
};
struct GMaterial {
    float albedo[4];
    float emission[4];
    float optics[4];
};
struct GLight {
    float pos_dir[4];
    float params[4];
    float col_spec[4];
    float col_rgb[4];
    uint32_t range[4];
    int32_t media[4];
};
constexpr float kFpScale = 256.0f;  // per unit of ray weight x pixel length; 2^20 rays/batch stay < 2^32
constexpr VkBufferUsageFlags kSsbo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

void destroy(Context& c, Buffer& b) {
    if (b.buffer) c.destroyBuffer(b);
    b = Buffer{};
}

Buffer upload_vec(Context& c, Buffer& b, const void* data, size_t bytes) {
    destroy(c, b);
    size_t sz = std::max<size_t>(bytes, 64);
    b = c.createBuffer(sz, kSsbo, false);
    if (bytes) c.uploadBuffer(b, data, bytes);
    return b;
}

Buffer make_readback(Context& c, VkDeviceSize size) {
    Buffer b;
    b.size = size;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    D3_VK_CHECK(vmaCreateBuffer(c.allocator, &bci, &aci, &b.buffer, &b.alloc, &info));
    b.mapped = info.pMappedData;
    return b;
}
}  // namespace

bool Renderer2D::init(Context& ctx) {
    ctx_ = &ctx;
    VkDescriptorSetLayoutBinding b[12]{};
    for (uint32_t i = 0; i < 12; ++i) {
        b[i].binding = i;
        b[i].descriptorType = i == 9 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = 12;
    dli.pBindings = b;
    D3_VK_CHECK(vkCreateDescriptorSetLayout(ctx.device, &dli, nullptr, &dsl_));
    VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PC)};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &dsl_;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    D3_VK_CHECK(vkCreatePipelineLayout(ctx.device, &pli, nullptr, &layout_));

    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 11}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 1;
    dpi.poolSizeCount = 2;
    dpi.pPoolSizes = ps;
    D3_VK_CHECK(vkCreateDescriptorPool(ctx.device, &dpi, nullptr, &dpool_));
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool = dpool_;
    dai.descriptorSetCount = 1;
    dai.pSetLayouts = &dsl_;
    D3_VK_CHECK(vkAllocateDescriptorSets(ctx.device, &dai, &set_));

    auto make = [&](const uint32_t* code, size_t bytes) {
        VkShaderModule m = ctx.shaderModule(code, bytes);
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        ci.stage.module = m;
        ci.stage.pName = "main";
        ci.layout = layout_;
        VkPipeline p;
        D3_VK_CHECK(vkCreateComputePipelines(ctx.device, VK_NULL_HANDLE, 1, &ci, nullptr, &p));
        vkDestroyShaderModule(ctx.device, m, nullptr);
        return p;
    };
    trace_ = make(g2d_trace_comp, sizeof(g2d_trace_comp));
    fold_ = make(g2d_fold_comp, sizeof(g2d_fold_comp));
    mask_ = make(g2d_mask_comp, sizeof(g2d_mask_comp));
    resolve_ = make(g2d_resolve_comp, sizeof(g2d_resolve_comp));
    glow_ = make(g2d_glow_comp, sizeof(g2d_glow_comp));

    if (ctx.timestamps) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = 2;
        D3_VK_CHECK(vkCreateQueryPool(ctx.device, &qi, nullptr, &queries_));
    }
    Scene2 empty;
    upload(empty);
    return true;
}

void Renderer2D::shutdown() {
    if (!ctx_) return;
    Context& c = *ctx_;
    vkDeviceWaitIdle(c.device);
    for (Buffer* b : {&prims_, &nodes_, &index_, &shapes_, &materials_, &lights_, &accU_, &accF_, &mask_buf_, &glowA_, &glowB_}) destroy(c, *b);
    if (out_.image) c.destroyImage(out_);
    for (VkPipeline p : {trace_, fold_, mask_, resolve_, glow_})
        if (p) vkDestroyPipeline(c.device, p, nullptr);
    if (queries_) vkDestroyQueryPool(c.device, queries_, nullptr);
    if (dpool_) vkDestroyDescriptorPool(c.device, dpool_, nullptr);
    if (layout_) vkDestroyPipelineLayout(c.device, layout_, nullptr);
    if (dsl_) vkDestroyDescriptorSetLayout(c.device, dsl_, nullptr);
    trace_ = fold_ = mask_ = resolve_ = VK_NULL_HANDLE;
    queries_ = VK_NULL_HANDLE;
    dpool_ = VK_NULL_HANDLE;
    layout_ = VK_NULL_HANDLE;
    dsl_ = VK_NULL_HANDLE;
    W_ = H_ = 0;
    ctx_ = nullptr;
}

void Renderer2D::upload(const Scene2& scene_in) {
    Context& c = *ctx_;
    vkDeviceWaitIdle(c.device);
    scene_ = scene_in;
    Scene2& s = scene_;
    if (!s.built) s.build();

    std::vector<GPrim> gp(s.prims.size());
    for (size_t i = 0; i < s.prims.size(); ++i) {
        const Prim2& p = s.prims[i];
        gp[i] = {{p.a.x, p.a.y, p.b.x, p.b.y}, {int32_t(p.kind), p.shape, 0, 0}};
    }
    std::vector<GNode> gn(std::max<size_t>(s.nodes.size(), 1));
    if (s.nodes.empty() || s.prims.empty()) {
        gn.assign(1, GNode{{1e30f, 1e30f, -1e30f, -1e30f}, {0, 1, 0, 0}});
    } else {
        for (size_t i = 0; i < s.nodes.size(); ++i) {
            const BvhNode2& n = s.nodes[i];
            gn[i] = {{n.bmin.x, n.bmin.y, n.bmax.x, n.bmax.y}, {n.left_or_first, n.count, 0, 0}};
        }
    }
    std::vector<GShape> gs(s.shapes.size());
    for (size_t i = 0; i < s.shapes.size(); ++i) {
        const Shape2& sh = s.shapes[i];
        bool seg = sh.kind == Shape2::Segment;
        gs[i] = {{int32_t(sh.kind), sh.material, int32_t(sh.first_prim), int32_t(sh.prim_count)},
                 {seg ? 0.0f : sh.bevel, sh.height, seg ? s.shape_thickness[i] : 0.0f, seg ? 0.0f : sh.relief},
                 {sh.bmin.x, sh.bmin.y, sh.bmax.x, sh.bmax.y}};
    }
    std::vector<GMaterial> gm(s.materials.size());
    for (size_t i = 0; i < s.materials.size(); ++i) {
        const Material2& m = s.materials[i];
        float A = m.ior_d, B = 0;
        if (m.abbe > 0) {
            const float ld = kLambdaD * 1e-3f, lf = kLambdaF * 1e-3f, lc = kLambdaC * 1e-3f;
            B = (m.ior_d - 1.0f) / (m.abbe * (1.0f / (lf * lf) - 1.0f / (lc * lc)));
            A = m.ior_d - B / (ld * ld);
        }
        gm[i] = {{m.albedo.x, m.albedo.y, m.albedo.z, float(uint32_t(m.kind))},
                 {m.emission.x, m.emission.y, m.emission.z, m.roughness},
                 {m.ior_d, m.abbe, A, B}};
    }
    upload_vec(c, prims_, gp.data(), gp.size() * sizeof(GPrim));
    upload_vec(c, nodes_, gn.data(), gn.size() * sizeof(GNode));
    upload_vec(c, index_, s.prim_index.data(), s.prim_index.size() * sizeof(uint32_t));
    upload_vec(c, shapes_, gs.data(), gs.size() * sizeof(GShape));
    upload_vec(c, materials_, gm.data(), gm.size() * sizeof(GMaterial));
    n_shapes_ = uint32_t(s.shapes.size());
    lights_for_rays_ = 0;
    upload_lights(1u << 18);
    scene_dirty_ = true;
    mask_dirty_ = true;
    if (W_ > 0) write_descriptors();
}

void Renderer2D::upload_lights(uint32_t total_rays) {
    if (lights_for_rays_ == total_rays && lights_.buffer) return;
    Context& c = *ctx_;
    vkQueueWaitIdle(c.queue);
    auto ls = setup_lights(scene_, total_rays, total_power_);
    std::vector<GLight> gl(ls.size());
    for (size_t i = 0; i < ls.size(); ++i) {
        const Light2& l = scene_.lights[i];
        const LightSetup2& o = ls[i];
        vec2 d = normalize(l.dir);
        GLight g{};
        g.pos_dir[0] = l.pos.x, g.pos_dir[1] = l.pos.y, g.pos_dir[2] = d.x, g.pos_dir[3] = d.y;
        g.params[0] = l.width, g.params[1] = l.spread, g.params[2] = l.temperature_k > 0 ? l.temperature_k : 6504.0f;
        g.params[3] = o.weight;
        g.col_spec[0] = o.color_spectral.x, g.col_spec[1] = o.color_spectral.y, g.col_spec[2] = o.color_spectral.z;
        g.col_spec[3] = float(uint32_t(l.kind));
        g.col_rgb[0] = o.color_rgb.x, g.col_rgb[1] = o.color_rgb.y, g.col_rgb[2] = o.color_rgb.z;
        g.col_rgb[3] = l.spectral ? 1.0f : 0.0f;
        g.range[0] = o.first_ray, g.range[1] = o.ray_count, g.range[2] = uint32_t(o.media_count);
        std::memcpy(&g.range[3], &l.softness, sizeof(float));  // beam profile softness (float bits)
        for (int k = 0; k < 4; ++k) g.media[k] = o.media[k];
        gl[i] = g;
    }
    n_lights_ = uint32_t(gl.size());
    upload_vec(c, lights_, gl.data(), gl.size() * sizeof(GLight));
    lights_for_rays_ = total_rays;
    if (W_ > 0) write_descriptors();
}

void Renderer2D::ensure_targets(int W, int H, int div) {
    if (W == W_ && H == H_ && div == div_) return;
    Context& c = *ctx_;
    vkDeviceWaitIdle(c.device);
    destroy(c, accU_);
    destroy(c, accF_);
    destroy(c, mask_buf_);
    destroy(c, glowA_);
    destroy(c, glowB_);
    if (out_.image) c.destroyImage(out_);
    W_ = W, H_ = H, div_ = div;
    Wa_ = (W + div - 1) / div, Ha_ = (H + div - 1) / div;
    accU_ = c.createBuffer(VkDeviceSize(Wa_) * Ha_ * 3 * 4, kSsbo | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
    accF_ = c.createBuffer(VkDeviceSize(Wa_) * Ha_ * 16, kSsbo | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
    mask_buf_ = c.createBuffer(VkDeviceSize(W) * H * 16, kSsbo, false);
    Wg_ = (W + 3) / 4, Hg_ = (H + 3) / 4;
    glowA_ = c.createBuffer(VkDeviceSize(Wg_) * Hg_ * 16, kSsbo, false);
    glowB_ = c.createBuffer(VkDeviceSize(Wg_) * Hg_ * 16, kSsbo, false);
    out_ = c.createImage(uint32_t(W), uint32_t(H), VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT);
    VkCommandBuffer cmd = c.beginOneShot();
    vkCmdFillBuffer(cmd, accU_.buffer, 0, VK_WHOLE_SIZE, 0);
    vkCmdFillBuffer(cmd, accF_.buffer, 0, VK_WHOLE_SIZE, 0);
    imageBarrier(cmd, out_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    c.endOneShot(cmd);
    write_descriptors();
    mask_dirty_ = true;
    scene_dirty_ = true;
}

void Renderer2D::write_descriptors() {
    VkDescriptorBufferInfo bi[11];
    Buffer* bufs[11] = {&prims_, &nodes_,   &index_,    &shapes_, &materials_, &lights_,
                        &accU_,  &accF_,    &mask_buf_, &glowA_,  &glowB_};
    VkWriteDescriptorSet w[12]{};
    for (uint32_t i = 0; i < 11; ++i) {
        uint32_t binding = i < 9 ? i : i + 1;  // 9 is the output image
        bi[i] = {bufs[i]->buffer, 0, VK_WHOLE_SIZE};
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstSet = set_;
        w[i].dstBinding = binding;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[i].pBufferInfo = &bi[i];
    }
    VkDescriptorImageInfo ii{VK_NULL_HANDLE, out_.view, VK_IMAGE_LAYOUT_GENERAL};
    w[11] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[11].dstSet = set_;
    w[11].dstBinding = 9;
    w[11].descriptorCount = 1;
    w[11].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    w[11].pImageInfo = &ii;
    vkUpdateDescriptorSets(ctx_->device, 12, w, 0, nullptr);
}

void Renderer2D::fill_pc(PC& pc, const Camera2& cam, const RenderSettings2& rs) const {
    const float k = float(rs.height) / std::fmax(cam.height_m, 1e-6f);
    pc = PC{};
    pc.view_lt[0] = cam.center.x - 0.5f * float(rs.width) / k;
    pc.view_lt[1] = cam.center.y + 0.5f * float(rs.height) / k;
    pc.k = k;
    pc.ka = k / float(div_);
    pc.out_size[0] = W_, pc.out_size[1] = H_;
    pc.acc_size[0] = Wa_, pc.acc_size[1] = Ha_;
    pc.total_rays = lights_for_rays_;
    pc.n_lights = n_lights_;
    pc.max_bounces = uint32_t(std::clamp(rs.max_bounces, 0, 256));
    pc.seed = frame_seed_;
    pc.flags = rs.quality == Quality::Offline ? 1u : 0u;
    pc.haze = std::fmax(rs.haze, 0.0f);
    pc.surface_gain = rs.surface_gain;
    pc.tfar = 4.0f * (float(rs.width) + float(rs.height)) / k + 1000.0f;
    pc.fp_scale = kFpScale;
    pc.resolve_scale = rays_total_ ? float(double(total_power_) * pc.ka / double(rays_total_)) : 0.0f;
    pc.exposure_mul = std::exp2(rs.exposure_ev);
    pc.ambient = rs.ambient;
    pc.n_shapes = n_shapes_;
    pc.div = uint32_t(div_);
    pc.glow = std::fmax(rs.glow, 0.0f);
    pc.glow_size[0] = Wg_, pc.glow_size[1] = Hg_;
}

static bool same_view(const Camera2& a, const Camera2& b) {
    return a.center.x == b.center.x && a.center.y == b.center.y && a.height_m == b.height_m;
}
static bool same_light(const RenderSettings2& a, const RenderSettings2& b) {
    return a.width == b.width && a.height == b.height && a.rays_per_frame == b.rays_per_frame &&
           a.max_bounces == b.max_bounces && a.haze == b.haze && a.seed == b.seed && a.quality == b.quality &&
           a.surface_gain == b.surface_gain;
}

void Renderer2D::fetch_timestamps() {
    if (!queries_ || !queries_pending_) return;
    uint64_t ts[2];
    if (vkGetQueryPoolResults(ctx_->device, queries_, 0, 2, sizeof ts, ts, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) ==
        VK_SUCCESS) {
        gpu_ms_ = double(ts[1] - ts[0]) * ctx_->timestampPeriod * 1e-6;
        queries_pending_ = false;
    }
}

void Renderer2D::record_range(const Camera2& cam, const RenderSettings2& rs, VkCommandBuffer cmd, uint32_t batch_begin,
                              uint32_t batch_end, bool begin_frame, bool end_frame) {
    const uint32_t N = lights_for_rays_;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &set_, 0, nullptr);
    PC pc;
    fill_pc(pc, cam, rs);
    if (begin_frame) {
        if (queries_) {
            vkCmdResetQueryPool(cmd, queries_, 0, 2);
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, queries_, 0);
        }
        if (frame_in_accum_ == 0) {
            vkCmdFillBuffer(cmd, accF_.buffer, 0, VK_WHOLE_SIZE, 0);
            fullBarrier(cmd);
        }
        if (mask_dirty_) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mask_);
            vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
            vkCmdDispatch(cmd, uint32_t(W_ + 7) / 8, uint32_t(H_ + 7) / 8, 1);
            fullBarrier(cmd);
            mask_dirty_ = false;
        }
    }
    const uint32_t foldGroups = uint32_t(Wa_ * Ha_ + 255) / 256;
    for (uint32_t b = batch_begin; b < batch_end; ++b) {
        pc.first_ray = b * kBatchRays;
        pc.batch_rays = std::min(kBatchRays, N - pc.first_ray);
        if (n_lights_ > 0 && total_power_ > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, trace_);
            vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
            vkCmdDispatch(cmd, (pc.batch_rays + 63) / 64, 1, 1);
            fullBarrier(cmd);
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fold_);
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
        vkCmdDispatch(cmd, foldGroups, 1, 1);
        fullBarrier(cmd);
    }
    if (end_frame) {
        rays_total_ += N;
        ++frame_in_accum_;
        fill_pc(pc, cam, rs);  // resolve scale with this frame counted
        if (pc.glow > 0.0f) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, glow_);
            for (uint32_t pass = 0; pass < 3; ++pass) {
                pc.glow_pass = pass;
                vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
                vkCmdDispatch(cmd, uint32_t(Wg_ + 7) / 8, uint32_t(Hg_ + 7) / 8, 1);
                fullBarrier(cmd);
            }
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, resolve_);
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
        vkCmdDispatch(cmd, uint32_t(W_ + 7) / 8, uint32_t(H_ + 7) / 8, 1);
        fullBarrier(cmd);
        if (queries_) {
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queries_, 1);
            queries_pending_ = true;
        }
    }
}

// Shared frame setup of render() / render_to_rgba8(): returns the number of batches.
static uint32_t batches_for(uint32_t N) { return (N + Renderer2D::kBatchRays - 1) / Renderer2D::kBatchRays; }

uint32_t Renderer2D::prepare(const Camera2& cam, RenderSettings2& rs) {
    fetch_timestamps();
    rs.width = std::max(rs.width, 1);
    rs.height = std::max(rs.height, 1);
    const uint32_t N = uint32_t(std::clamp(rs.rays_per_frame, 64, 1 << 28));
    upload_lights(N);
    ensure_targets(rs.width, rs.height, rs.quality == Quality::Realtime ? 2 : 1);
    bool keep = rs.accumulate && have_last_ && !scene_dirty_ && same_view(cam, last_cam_) && same_light(rs, last_rs_);
    if (!have_last_ || !same_view(cam, last_cam_) || rs.width != last_rs_.width || rs.height != last_rs_.height)
        mask_dirty_ = true;
    if (!keep) {
        frame_in_accum_ = 0;
        rays_total_ = 0;
    }
    // The first frame uses the seed as given (the same image as without accumulation);
    // later accumulated frames take fresh samples.
    frame_seed_ = frame_in_accum_ == 0 ? rs.seed : hash_u32(rs.seed + frame_in_accum_ * 0x9E3779B9u);
    scene_dirty_ = false;
    last_cam_ = cam;
    last_rs_ = rs;
    have_last_ = true;
    return batches_for(N);
}

void Renderer2D::render(const Camera2& cam, const RenderSettings2& rs_in, VkCommandBuffer cmd) {
    RenderSettings2 rs = rs_in;
    uint32_t nb = prepare(cam, rs);
    record_range(cam, rs, cmd, 0, nb, true, true);
}

bool Renderer2D::render_to_rgba8(const Camera2& cam, const RenderSettings2& rs_in, std::vector<uint8_t>& out) {
    Context& c = *ctx_;
    RenderSettings2 rs = rs_in;
    const uint32_t nb = prepare(cam, rs), chunk = 4;  // a few batches per submit: no driver timeout
    for (uint32_t b = 0; b < nb; b += chunk) {
        VkCommandBuffer cmd = c.beginOneShot();
        record_range(cam, rs, cmd, b, std::min(nb, b + chunk), b == 0, b + chunk >= nb);
        c.endOneShot(cmd);
    }
    return readback_rgba8(out);
}

bool Renderer2D::readback_rgba8(std::vector<uint8_t>& out) {
    if (!out_.image) return false;
    Context& c = *ctx_;
    Buffer rb = make_readback(c, VkDeviceSize(W_) * H_ * 4);
    VkCommandBuffer cmd = c.beginOneShot();
    fullBarrier(cmd);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {uint32_t(W_), uint32_t(H_), 1};
    vkCmdCopyImageToBuffer(cmd, out_.image, VK_IMAGE_LAYOUT_GENERAL, rb.buffer, 1, &region);
    fullBarrier(cmd);
    c.endOneShot(cmd);
    vmaInvalidateAllocation(c.allocator, rb.alloc, 0, VK_WHOLE_SIZE);
    out.resize(size_t(W_) * H_ * 4);
    std::memcpy(out.data(), rb.mapped, out.size());
    c.destroyBuffer(rb);
    fetch_timestamps();
    return true;
}

bool Renderer2D::readback_linear(std::vector<float>& rgb) {
    if (!accF_.buffer) return false;
    Context& c = *ctx_;
    Buffer rb = make_readback(c, VkDeviceSize(Wa_) * Ha_ * 16);
    VkCommandBuffer cmd = c.beginOneShot();
    fullBarrier(cmd);
    VkBufferCopy region{0, 0, rb.size};
    vkCmdCopyBuffer(cmd, accF_.buffer, rb.buffer, 1, &region);
    fullBarrier(cmd);
    c.endOneShot(cmd);
    vmaInvalidateAllocation(c.allocator, rb.alloc, 0, VK_WHOLE_SIZE);
    const float* acc = static_cast<const float*>(rb.mapped);
    const float ka = float(H_) / last_cam_.height_m / float(div_);
    const float scale = rays_total_ ? float(double(total_power_) * ka / double(rays_total_)) : 0.0f;
    rgb.assign(size_t(W_) * H_ * 3, 0.0f);
    for (int y = 0; y < H_; ++y)
        for (int x = 0; x < W_; ++x) {
            float v[3] = {0, 0, 0};
            if (div_ == 1) {
                const float* p = acc + (size_t(y) * Wa_ + x) * 4;
                v[0] = p[0], v[1] = p[1], v[2] = p[2];
            } else {
                float fx = (x + 0.5f) / div_ - 0.5f, fy = (y + 0.5f) / div_ - 0.5f;
                int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
                float tx = fx - x0, ty = fy - y0;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        int xx = std::clamp(x0 + i, 0, Wa_ - 1), yy = std::clamp(y0 + j, 0, Ha_ - 1);
                        float wgt = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
                        const float* p = acc + (size_t(yy) * Wa_ + xx) * 4;
                        for (int ch = 0; ch < 3; ++ch) v[ch] += p[ch] * wgt;
                    }
            }
            float* o = &rgb[(size_t(y) * W_ + x) * 3];
            o[0] = v[0] * scale, o[1] = v[1] * scale, o[2] = v[2] * scale;
        }
    c.destroyBuffer(rb);
    return true;
}

}  // namespace d3::g2d
