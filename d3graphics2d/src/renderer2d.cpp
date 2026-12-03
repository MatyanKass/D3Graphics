// d3graphics2d GPU renderer (see renderer2d.h). Passes per frame:
//   mask (only when scene/camera/size change) -> [trace -> fold] x batches -> resolve.
#include "d3/g2d/renderer2d.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "spv/g2d_bounce_comp.h"
#include "spv/g2d_fold_comp.h"
#include "spv/g2d_glow_comp.h"
#include "spv/g2d_mask_comp.h"
#include "spv/g2d_relief_comp.h"
#include "spv/g2d_resolve_comp.h"
#include "spv/g2d_scan_comp.h"
#include "spv/g2d_trace_comp.h"
#include "spv/g2d_wedge_comp.h"
#include "spv/g2d_wedge_frag.h"
#include "spv/g2d_wedge_vert.h"
#include "spv/g2d_wfold_comp.h"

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
    uint32_t n_pairs, wedge_cap, refine, wedge_mode;
};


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
    uint32_t wedge[4];  // first pair, layers, samples per layer, pairs per layer
};
constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
constexpr uint32_t kBindings = 23;

// Wedge sampling of one light: layers (wavelength / secondary sample) x rays per layer.
struct WedgeCfg {
    uint32_t layers, samples;
};
// px_per_m: output pixels per metre (a beam gets about one ray per 3 px of its width;
// refinement adds rays where the beam spreads or changes topology).
// Below this dispersion ((n_d - 1) / Abbe, reliefs x 0.12) the colours of a spectral light
// separate by well under a pixel: the wedge method draws it with its average colour instead
// of wavelength layers (discrete layers would only add coloured fringes).
constexpr float kMinDispersion = 0.005f;
// Base rays (layers x rays per layer, all lights) per frame: keeps any scene's frame bounded.
constexpr uint64_t kWedgeBudgetRealtime = 8192, kWedgeBudgetOffline = 32768;
constexpr uint32_t kMaxWedges = 1u << 21;  // wedge buffer limit (64 bytes each)

// dispersion: strongest (n_d - 1) / Abbe of the scene's glass (spectral layers follow it).
// scatter: the scene has diffuse or rough surfaces (their bounces differ per layer, so more
// layers give a smoother glow).
WedgeCfg wedge_cfg(const Light2& l, const RenderSettings2& rs, float px_per_m, float dispersion, bool scatter) {
    const bool off = rs.quality == Quality::Offline;
    uint32_t layers = scatter ? (off ? 64u : 16u) : 1u;
    if (l.kind == Light2::Spot && l.width > 0) {
        // Soft edges: positions across the emitter, about one per 2.5 px of its width.
        float w_px = std::isfinite(px_per_m) ? std::fabs(l.width) * px_per_m : 0.0f;
        uint32_t soft = uint32_t(std::clamp(std::ceil(w_px / 2.5f), 1.0f, off ? 64.0f : 16.0f));
        layers = std::max(layers, soft);
    }
    else if (l.kind == Light2::Beam && l.spread > 0) layers = std::max(layers, off ? 8u : 2u);  // divergence
    if (l.spectral && dispersion >= kMinDispersion) {
        uint32_t spec = uint32_t(std::clamp(dispersion * (off ? 4000.0f : 1500.0f), 8.0f, off ? 384.0f : 128.0f));
        layers = rs.wedge_layers > 0 ? uint32_t(rs.wedge_layers) : std::max(layers, spec);
    }
    uint32_t samples;
    if (rs.wedge_samples > 0) samples = uint32_t(rs.wedge_samples);
    else if (l.kind == Light2::Beam) {
        // px_per_m is in accumulation pixels: about one ray per 2 px across the emitter.
        float w_px = std::isfinite(px_per_m) ? std::fabs(l.width) * px_per_m : 0.0f;
        samples = uint32_t(std::clamp(w_px / 2.0f, 0.0f, 64.0f)) + 3u;
    } else if (l.kind == Light2::Spot) samples = off ? 128u : 48u;
    else samples = off ? 512u : 192u;
    layers = std::clamp(layers, 1u, 4096u);
    samples = std::clamp(samples, 2u, 65536u);
    return {layers, samples};
}
constexpr float kFpScale = 256.0f;
constexpr float kWedgeUnit = 1024.0f;  // wedge light per ray unit x N: keeps half floats in range  // per unit of ray weight x pixel length; 2^20 rays/batch stay < 2^32
constexpr VkBufferUsageFlags kSsbo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

void destroy(Context& c, Buffer& b) {
    if (b.buffer) c.destroyBuffer(b);
    b = Buffer{};
}

// Same primitives, shapes and materials (kinds, links, counts): only positions / values
// differ, so the previous BVH structure and the derived per-shape data stay valid.
bool same_topology(const Scene2& a, const Scene2& b) {
    if (a.prims.size() != b.prims.size() || a.shapes.size() != b.shapes.size() ||
        a.materials.size() != b.materials.size())
        return false;
    for (size_t i = 0; i < a.prims.size(); ++i)
        if (a.prims[i].kind != b.prims[i].kind || a.prims[i].shape != b.prims[i].shape) return false;
    for (size_t i = 0; i < a.shapes.size(); ++i) {
        const Shape2 &x = a.shapes[i], &y = b.shapes[i];
        if (x.kind != y.kind || x.material != y.material || x.first_prim != y.first_prim ||
            x.prim_count != y.prim_count || (x.relief > 0) != (y.relief > 0))
            return false;
    }
    for (size_t i = 0; i < a.materials.size(); ++i)
        if (a.materials[i].kind != b.materials[i].kind) return false;
    return true;
}
constexpr uint32_t kRefitsPerBuild = 120;  // refitted trees loosen as things move: rebuild now and then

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
    VkDescriptorSetLayoutBinding b[kBindings]{};
    for (uint32_t i = 0; i < kBindings; ++i) {
        b[i].binding = i;
        b[i].descriptorType = i == 9    ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                              : i == 15 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                        : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[i].descriptorCount = 1;
        b[i].stageFlags = kStages;
    }
    VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = kBindings;
    dli.pBindings = b;
    D3_VK_CHECK(vkCreateDescriptorSetLayout(ctx.device, &dli, nullptr, &dsl_));
    VkPushConstantRange pcr{kStages, 0, sizeof(PC)};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &dsl_;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    D3_VK_CHECK(vkCreatePipelineLayout(ctx.device, &pli, nullptr, &layout_));

    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 21},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1},
                                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 1;
    dpi.poolSizeCount = 3;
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
    wedge_ = make(g2d_wedge_comp, sizeof(g2d_wedge_comp));
    scan_ = make(g2d_scan_comp, sizeof(g2d_scan_comp));
    wfold_ = make(g2d_wfold_comp, sizeof(g2d_wfold_comp));
    relief_ = make(g2d_relief_comp, sizeof(g2d_relief_comp));
    bounce_ = make(g2d_bounce_comp, sizeof(g2d_bounce_comp));

    // Wedge light targets: half float (Realtime) and 32-bit float when it can blend (Offline).
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    wformat_[0] = VK_FORMAT_R16G16B16A16_SFLOAT;
    wformat_[1] = ctx.formatSupports(VK_FORMAT_R32G32B32A32_SFLOAT, need) ? VK_FORMAT_R32G32B32A32_SFLOAT
                                                                           : VK_FORMAT_R16G16B16A16_SFLOAT;
    for (int fi = 0; fi < 2; ++fi) {
        VkAttachmentDescription at{};
        at.format = wformat_[fi];
        at.samples = VK_SAMPLE_COUNT_1_BIT;
        at.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        at.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        at.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        at.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;
        VkSubpassDependency dep[2]{};
        dep[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        dep[0].dstSubpass = 0;
        dep[0].srcStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        dep[0].dstStageMask = VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                              VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        dep[0].dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT |
                               VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep[1].srcSubpass = 0;
        dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep[1].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep[1].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
        VkRenderPassCreateInfo rpi{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rpi.attachmentCount = 1;
        rpi.pAttachments = &at;
        rpi.subpassCount = 1;
        rpi.pSubpasses = &sub;
        rpi.dependencyCount = 2;
        rpi.pDependencies = dep;
        D3_VK_CHECK(vkCreateRenderPass(ctx.device, &rpi, nullptr, &wpass_[fi]));

        VkShaderModule vm = ctx.shaderModule(g2d_wedge_vert, sizeof(g2d_wedge_vert));
        VkShaderModule fm = ctx.shaderModule(g2d_wedge_frag, sizeof(g2d_wedge_frag));
        VkPipelineShaderStageCreateInfo st[2]{};
        st[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        st[0].module = vm;
        st[0].pName = "main";
        st[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        st[1].module = fm;
        st[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1;
        vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState ba{};
        ba.blendEnable = VK_TRUE;
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.colorBlendOp = VK_BLEND_OP_ADD;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.alphaBlendOp = VK_BLEND_OP_ADD;
        ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                            VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &ba;
        VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2;
        ds.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gp.stageCount = 2;
        gp.pStages = st;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &ds;
        gp.layout = layout_;
        gp.renderPass = wpass_[fi];
        D3_VK_CHECK(vkCreateGraphicsPipelines(ctx.device, VK_NULL_HANDLE, 1, &gp, nullptr, &wdraw_[fi]));
        vkDestroyShaderModule(ctx.device, vm, nullptr);
        vkDestroyShaderModule(ctx.device, fm, nullptr);
    }
    {
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = si.minFilter = VK_FILTER_NEAREST;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        D3_VK_CHECK(vkCreateSampler(ctx.device, &si, nullptr, &sampler_));
    }
    ensure_wedge_buffers(1024);

    if (ctx.timestamps) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = kMaxQueries;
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
    for (Buffer* b : {&prims_, &nodes_, &index_, &shapes_, &materials_, &lights_, &accU_, &accF_, &mask_buf_, &glowA_,
                      &glowB_, &wedges_, &pair_counts_, &draw_args_, &wnodes_, &windex_, &intervals_, &wanted_host_,
                      &ray_tab_, &segpool_, &ray_req_, &reliefs_})
        destroy(c, *b);
    for (Buffer& b : upload_ring_) destroy(c, b);
    for (Staged& st : staged_) st = Staged{};
    upload_frame_ = 0;
    scene_ = Scene2{};
    wscene_ = Scene2{};
    worig_.clear();
    refits_ = 0;
    if (out_.image) c.destroyImage(out_);
    if (wimg_.image) c.destroyImage(wimg_);
    if (wfb_) vkDestroyFramebuffer(c.device, wfb_, nullptr);
    for (int fi = 0; fi < 2; ++fi) {
        if (wpass_[fi]) vkDestroyRenderPass(c.device, wpass_[fi], nullptr);
        if (wdraw_[fi]) vkDestroyPipeline(c.device, wdraw_[fi], nullptr);
        wpass_[fi] = VK_NULL_HANDLE;
        wdraw_[fi] = VK_NULL_HANDLE;
    }
    if (sampler_) vkDestroySampler(c.device, sampler_, nullptr);
    wfb_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;
    wedge_cap_ = iv_cap_ = ray_cap_ = seg_cap_ = 0;
    for (VkPipeline p : {trace_, fold_, mask_, resolve_, glow_, wedge_, scan_, wfold_, relief_, bounce_})
        if (p) vkDestroyPipeline(c.device, p, nullptr);
    wedge_ = scan_ = wfold_ = relief_ = glow_ = bounce_ = VK_NULL_HANDLE;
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

bool Renderer2D::upload(const Scene2& scene_in) {
    std::string why;
    const bool ok = validate_scene(scene_in, &why);
    static const Scene2 kEmpty;
    const Scene2& in = ok ? scene_in : kEmpty;
    if (ok) {
        error_.clear();
    } else {
        error_ = "scene refused: " + why;
        logf("d3graphics2d: %s", error_.c_str());
    }
    // Moved objects (same topology as the last scene): keep the BVH structure, refit boxes.
    bool refit = scene_.built && !scene_.nodes.empty() && !in.prims.empty() && same_topology(scene_, in) &&
                 refits_ + 1 < kRefitsPerBuild;
    if (refit) {
        std::vector<BvhNode2> nodes = std::move(scene_.nodes);
        std::vector<uint32_t> index = std::move(scene_.prim_index);
        scene_ = in;
        scene_.nodes = std::move(nodes);
        scene_.prim_index = std::move(index);
        scene_.built = true;
        refit = scene_.refit();
    } else {
        scene_ = in;
    }
    Scene2& s = scene_;
    if (refit) {
        ++refits_;
    } else {
        refits_ = 0;
        if (!s.built || s.prim_index.size() != s.prims.size()) s.build();
    }

    std::vector<GPrim> gp(s.prims.size());
    for (size_t i = 0; i < s.prims.size(); ++i) {
        const Prim2& p = s.prims[i];
        int32_t opaque_relief = 0;
        if (p.shape >= 0 && size_t(p.shape) < s.shapes.size()) {
            const Shape2& sh = s.shapes[size_t(p.shape)];
            bool glass = sh.material >= 0 && size_t(sh.material) < s.materials.size() &&
                         s.materials[size_t(sh.material)].kind == Surf::Glass;
            opaque_relief = sh.relief > 0 && !glass ? 1 : 0;
        }
        gp[i] = {{p.a.x, p.a.y, p.b.x, p.b.y}, {int32_t(p.kind), p.shape, opaque_relief, 0}};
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
    // Second BVH for the wedge tracer: without the edges of opaque reliefs (refitted along
    // with the main one: the same primitives are opaque reliefs when the topology is the same).
    StageResult r[kStaged];
    {
        Scene2& t = wscene_;
        if (refit && t.prims.size() == worig_.size()) {
            for (size_t i = 0; i < worig_.size(); ++i) t.prims[i] = s.prims[worig_[i]];
            if (!t.prims.empty()) t.refit();
        } else {
            t = Scene2{};
            worig_.clear();
            for (size_t i = 0; i < s.prims.size(); ++i)
                if (gp[i].meta[2] == 0) {
                    t.prims.push_back(s.prims[i]);
                    worig_.push_back(uint32_t(i));
                }
            if (!t.prims.empty()) t.build();
        }
        // Empty: one leaf that is never hit (an internal node with count 0 would loop).
        std::vector<GNode> wn(1, GNode{{1e30f, 1e30f, -1e30f, -1e30f}, {0, 1, 0, 0}});
        std::vector<uint32_t> wi(1, 0);
        if (!t.prims.empty()) {
            wn.resize(t.nodes.size());
            for (size_t i = 0; i < t.nodes.size(); ++i) {
                const BvhNode2& n = t.nodes[i];
                wn[i] = {{n.bmin.x, n.bmin.y, n.bmax.x, n.bmax.y}, {n.left_or_first, n.count, 0, 0}};
            }
            wi.resize(t.prim_index.size());
            for (size_t i = 0; i < wi.size(); ++i) wi[i] = worig_[t.prim_index[i]];
        }
        wnode_count_ = uint32_t(wn.size());
        wprim_count_ = uint32_t(wi.size());
        r[kWNodes] = stage(kWNodes, wn.data(), wn.size() * sizeof(GNode));
        r[kWIndex] = stage(kWIndex, wi.data(), wi.size() * sizeof(uint32_t));
    }
    // Moved shapes: the mask only changes where they were and where they are now.
    if (refit && !mask_dirty_ && staged_[kShapes].host.size() == gs.size() * sizeof(GShape) &&
        staged_[kPrims].host.size() == gp.size() * sizeof(GPrim)) {
        const GShape* old_s = reinterpret_cast<const GShape*>(staged_[kShapes].host.data());
        const GPrim* old_p = reinterpret_cast<const GPrim*>(staged_[kPrims].host.data());
        for (size_t i = 0; i < gs.size(); ++i) {
            const Shape2& sh = s.shapes[i];
            bool moved = std::memcmp(&old_s[i], &gs[i], sizeof(GShape)) != 0 ||
                         std::memcmp(&old_p[sh.first_prim], &gp[sh.first_prim], sizeof(GPrim) * sh.prim_count) != 0;
            if (!moved) continue;
            const float pad = std::max(gs[i].geo[2], old_s[i].geo[2]);  // segment thickness
            mask_rect_[0] = std::min({mask_rect_[0], old_s[i].box[0] - pad, gs[i].box[0] - pad});
            mask_rect_[1] = std::min({mask_rect_[1], old_s[i].box[1] - pad, gs[i].box[1] - pad});
            mask_rect_[2] = std::max({mask_rect_[2], old_s[i].box[2] + pad, gs[i].box[2] + pad});
            mask_rect_[3] = std::max({mask_rect_[3], old_s[i].box[3] + pad, gs[i].box[3] + pad});
        }
    } else if (!s.shapes.empty() || !staged_[kShapes].host.empty()) {
        mask_dirty_ = true;
    }
    r[kPrims] = stage(kPrims, gp.data(), gp.size() * sizeof(GPrim));
    r[kNodes] = stage(kNodes, gn.data(), gn.size() * sizeof(GNode));
    r[kIndex] = stage(kIndex, s.prim_index.data(), s.prim_index.size() * sizeof(uint32_t));
    r[kShapes] = stage(kShapes, gs.data(), gs.size() * sizeof(GShape));
    r[kMaterials] = stage(kMaterials, gm.data(), gm.size() * sizeof(GMaterial));
    bool grown = false;
    for (int i = 0; i < kLights; ++i) grown |= r[i].grown;
    // The mask and per-pixel relief data follow the shapes (moved ones: mask_rect_) and the
    // materials; lights alone do not.
    if (r[kMaterials].changed || ((r[kPrims].changed || r[kShapes].changed) && !refit)) mask_dirty_ = true;
    n_shapes_ = uint32_t(s.shapes.size());
    dispersion_ = 0;
    for (const Shape2& sh : s.shapes) {
        if (sh.material < 0 || size_t(sh.material) >= s.materials.size()) continue;
        const Material2& m = s.materials[size_t(sh.material)];
        if (m.kind != Surf::Glass || !(m.abbe > 0)) continue;
        float d = (m.ior_d - 1.0f) / m.abbe * (sh.relief > 0 ? 0.12f : 1.0f);  // reliefs bend 12%
        if (std::isfinite(d)) dispersion_ = std::max(dispersion_, std::fabs(d));
    }
    diffuse_ = rough_ = false;
    for (const Shape2& sh : s.shapes) {
        if (sh.relief > 0 || sh.material < 0 || size_t(sh.material) >= s.materials.size()) continue;
        const Material2& m = s.materials[size_t(sh.material)];
        diffuse_ |= m.kind == Surf::Diffuse;
        rough_ |= m.kind == Surf::Mirror && m.roughness > 0;
    }
    // Lights (their media and weights follow the geometry) are set up by the next frame's
    // prepare(), which knows the settings.
    lights_for_rays_ = 0;
    lights_cfg_ = ~0ull;
    scene_dirty_ = true;
    if (grown && W_ > 0) write_descriptors();  // stage() waited for the device before growing
    return ok;
}

Buffer& Renderer2D::staged_buffer(int slot) {
    Buffer* b[kStaged] = {&prims_, &nodes_, &index_, &shapes_, &materials_, &wnodes_, &windex_, &lights_};
    return *b[slot];
}

// Keeps a CPU copy of the buffer's content and widens the dirty range to the bytes that
// differ. A buffer that is too small is recreated larger (half again: moving scenes that
// grow a little do not reallocate every frame); that waits for the device, as frames in
// flight may still read the old one.
Renderer2D::StageResult Renderer2D::stage(int slot, const void* data, size_t bytes) {
    Context& c = *ctx_;
    Staged& st = staged_[slot];
    Buffer& b = staged_buffer(slot);
    StageResult res;
    const size_t need = std::max<size_t>(bytes, 64);
    if (!b.buffer || b.size < need) {
        size_t cap = need;
        if (b.buffer) {
            vkDeviceWaitIdle(c.device);
            cap = std::max(need, size_t(b.size) + size_t(b.size) / 2);
            destroy(c, b);
        }
        b = c.createBuffer(cap, kSsbo, false);
        st.host.clear();  // the new buffer holds nothing yet: everything is dirty
        st.lo = st.hi = 0;
        res.grown = true;
    }
    const uint8_t* p = static_cast<const uint8_t*>(data);
    const size_t old = st.host.size(), common = std::min(old, bytes);
    size_t lo = 0;
    while (lo < common && p[lo] == st.host[lo]) ++lo;
    size_t hi = bytes;
    if (bytes <= old)
        while (hi > lo && p[hi - 1] == st.host[hi - 1]) --hi;
    if (hi > lo) {
        res.changed = true;
        st.host.resize(bytes);
        std::memcpy(st.host.data() + lo, p + lo, hi - lo);
        if (st.hi > st.lo) {
            st.lo = std::min(st.lo, lo);
            st.hi = std::max(st.hi, hi);
        } else {
            st.lo = lo;
            st.hi = hi;
        }
    } else {
        st.host.resize(bytes);  // shrank (the tail is never read)
    }
    st.hi = std::min(st.hi, st.host.size());
    return res;
}

// Copies the dirty ranges into this frame's staging buffer and records the copies into cmd
// (before any pass reads the scene). No waiting: a staging buffer is rewritten only
// kUploadRing frames later (see upload() in renderer2d.h).
void Renderer2D::record_uploads(VkCommandBuffer cmd) {
    Context& c = *ctx_;
    size_t total = 0;
    for (const Staged& st : staged_)
        if (st.hi > st.lo) total += (st.hi - st.lo + 15) & ~size_t(15);
    if (total == 0) return;
    Buffer& ring = upload_ring_[upload_frame_++ % kUploadRing];
    if (ring.size < total) {
        if (ring.buffer) {
            vkDeviceWaitIdle(c.device);  // rare: the scene grew beyond what this slot held
            destroy(c, ring);
        }
        ring = c.createBuffer(std::max<size_t>(total + total / 2, 64 * 1024), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    }
    VkBufferCopy regions[kStaged];
    size_t at = 0;
    fullBarrier(cmd);  // earlier frames' reads of these buffers come first
    for (int i = 0; i < kStaged; ++i) {
        Staged& st = staged_[i];
        if (st.hi <= st.lo) continue;
        const size_t n = st.hi - st.lo;
        std::memcpy(static_cast<uint8_t*>(ring.mapped) + at, st.host.data() + st.lo, n);
        regions[i] = {VkDeviceSize(at), VkDeviceSize(st.lo), VkDeviceSize(n)};
        vkCmdCopyBuffer(cmd, ring.buffer, staged_buffer(i).buffer, 1, &regions[i]);
        at += (n + 15) & ~size_t(15);
        st.lo = st.hi = 0;
    }
    vmaFlushAllocation(c.allocator, ring.alloc, 0, VK_WHOLE_SIZE);
    fullBarrier(cmd);
}

bool Renderer2D::bounce_on(const RenderSettings2& rs) const {
    return rs.method == Method::Wedge && rs.bounce == Bounce::Glow && diffuse_ && rs.haze > 0 &&
           rs.bounce_radius > 0;
}

// Wedge sampling of all lights within a per-frame budget of base ray pairs (refinement adds
// rays only where needed): over budget, every light's rays per layer and layers shrink by
// the same factor. Keeps the work (and the time of one submit) bounded for any scene.
static std::vector<WedgeCfg> wedge_cfgs(const Scene2& s, const RenderSettings2& rs, float px_per_m, float dispersion,
                                        bool scatter) {
    std::vector<WedgeCfg> out;
    uint64_t pairs = 0;
    for (const Light2& l : s.lights) {
        out.push_back(wedge_cfg(l, rs, px_per_m, dispersion, scatter));
        pairs += uint64_t(out.back().layers) * out.back().samples;
    }
    const uint64_t budget = rs.quality == Quality::Offline ? kWedgeBudgetOffline : kWedgeBudgetRealtime;
    if (pairs > budget) {
        const double f = std::sqrt(double(budget) / double(pairs));
        for (WedgeCfg& c : out) {
            c.layers = std::max(1u, uint32_t(c.layers * f));
            c.samples = std::max(3u, uint32_t(c.samples * f));
        }
    }
    return out;
}

void Renderer2D::upload_lights(uint32_t total_rays, const RenderSettings2& rs, float px_per_m) {
    // Diffuse bounces differ per layer only when they fan out into beams.
    const bool scatter = rough_ || (diffuse_ && rs.bounce == Bounce::Beams);
    const std::vector<WedgeCfg> cfgs = wedge_cfgs(scene_, rs, px_per_m, dispersion_, scatter);
    uint64_t cfg = 1469598103934665603ull;
    for (const WedgeCfg& wc : cfgs) {
        cfg = (cfg ^ wc.layers) * 1099511628211ull;
        cfg = (cfg ^ wc.samples) * 1099511628211ull;
    }
    if (lights_for_rays_ == total_rays && lights_cfg_ == cfg && lights_.buffer) return;
    auto ls = setup_lights(scene_, total_rays, total_power_);
    std::vector<GLight> gl(ls.size());
    uint32_t pairs = 0, rays = 0;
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
        // 1: spectral; 2: spectral, but the wedge method uses the average colour (no dispersion).
        g.col_rgb[3] = l.spectral ? (dispersion_ >= kMinDispersion ? 1.0f : 2.0f) : 0.0f;
        g.range[0] = o.first_ray, g.range[1] = o.ray_count, g.range[2] = uint32_t(o.media_count);
        std::memcpy(&g.range[3], &l.softness, sizeof(float));  // beam profile softness (float bits)
        for (int k = 0; k < 4; ++k) g.media[k] = o.media[k];
        const WedgeCfg& wc = cfgs[i];
        uint32_t ppl = l.kind == Light2::Point ? wc.samples : wc.samples - 1;  // points wrap around
        g.wedge[0] = pairs;
        g.wedge[1] = o.ray_count > 0 ? wc.layers : 0;
        g.wedge[2] = wc.samples;
        g.wedge[3] = ppl;
        pairs += g.wedge[1] * ppl;
        rays += g.wedge[1] * g.wedge[2];
        gl[i] = g;
    }
    n_pairs_ = pairs;
    n_base_rays_ = rays;
    n_lights_ = uint32_t(gl.size());
    const bool grown = stage(kLights, gl.data(), gl.size() * sizeof(GLight)).grown;
    lights_for_rays_ = total_rays;
    lights_cfg_ = cfg;
    ensure_wedge_buffers(n_pairs_);  // writes the descriptors itself when it grows a buffer
    if (grown && W_ > 0) write_descriptors();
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
    destroy(c, reliefs_);
    if (out_.image) c.destroyImage(out_);
    if (wimg_.image) c.destroyImage(wimg_);
    if (wfb_) vkDestroyFramebuffer(c.device, wfb_, nullptr);
    wfb_ = VK_NULL_HANDLE;
    W_ = W, H_ = H, div_ = div;
    Wa_ = (W + div - 1) / div, Ha_ = (H + div - 1) / div;
    accU_ = c.createBuffer(VkDeviceSize(Wa_) * Ha_ * 3 * 4, kSsbo | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
    accF_ = c.createBuffer(VkDeviceSize(Wa_) * Ha_ * 16, kSsbo | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
    mask_buf_ = c.createBuffer(VkDeviceSize(W) * H * 16, kSsbo, false);
    Wg_ = (W + 3) / 4, Hg_ = (H + 3) / 4;
    // Also the scratch of the bounce blur (g2d_bounce.comp): 3 vec4 per 8x8-pixel cell.
    const VkDeviceSize glow_cells =
        std::max<VkDeviceSize>(VkDeviceSize(Wg_) * Hg_, VkDeviceSize((W + 7) / 8) * ((H + 7) / 8) * 3);
    glowA_ = c.createBuffer(glow_cells * 16, kSsbo, false);
    glowB_ = c.createBuffer(glow_cells * 16, kSsbo, false);
    out_ = c.createImage(uint32_t(W), uint32_t(H), VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT);
    reliefs_ = c.createBuffer(VkDeviceSize(Wa_) * Ha_ * 16, kSsbo, false);
    wq_ = div == 1 ? 1 : 0;  // Offline (full resolution) blends in 32-bit float when it can
    wimg_ = c.createImage(uint32_t(Wa_), uint32_t(Ha_), wformat_[wq_],
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fi.renderPass = wpass_[wq_];
    fi.attachmentCount = 1;
    fi.pAttachments = &wimg_.view;
    fi.width = uint32_t(Wa_);
    fi.height = uint32_t(Ha_);
    fi.layers = 1;
    D3_VK_CHECK(vkCreateFramebuffer(c.device, &fi, nullptr, &wfb_));
    VkCommandBuffer cmd = c.beginOneShot();
    imageBarrier(cmd, wimg_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vkCmdFillBuffer(cmd, accU_.buffer, 0, VK_WHOLE_SIZE, 0);
    vkCmdFillBuffer(cmd, accF_.buffer, 0, VK_WHOLE_SIZE, 0);
    imageBarrier(cmd, out_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    c.endOneShot(cmd);
    write_descriptors();
    mask_dirty_ = true;
    scene_dirty_ = true;
}

void Renderer2D::write_descriptors() {
    constexpr uint32_t NB = 21;
    VkDescriptorBufferInfo bi[NB];
    Buffer* bufs[NB] = {&prims_,  &nodes_,  &index_,      &shapes_,    &materials_, &lights_,  &accU_,
                        &accF_,   &mask_buf_, &glowA_,    &glowB_,     &wedges_,    &pair_counts_, &draw_args_,
                        &wnodes_, &windex_, &intervals_, &ray_tab_, &segpool_, &ray_req_, &reliefs_};
    static const uint32_t kBufBinding[NB] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21, 22};
    VkWriteDescriptorSet w[NB + 2]{};
    for (uint32_t i = 0; i < NB; ++i) {
        uint32_t binding = kBufBinding[i];  // 9: output image, 15: wedge light
        bi[i] = {bufs[i]->buffer, 0, VK_WHOLE_SIZE};
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstSet = set_;
        w[i].dstBinding = binding;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[i].pBufferInfo = &bi[i];
    }
    VkDescriptorImageInfo ii{VK_NULL_HANDLE, out_.view, VK_IMAGE_LAYOUT_GENERAL};
    w[NB] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[NB].dstSet = set_;
    w[NB].dstBinding = 9;
    w[NB].descriptorCount = 1;
    w[NB].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    w[NB].pImageInfo = &ii;
    VkDescriptorImageInfo wi{sampler_, wimg_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    w[NB + 1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[NB + 1].dstSet = set_;
    w[NB + 1].dstBinding = 15;
    w[NB + 1].descriptorCount = 1;
    w[NB + 1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w[NB + 1].pImageInfo = &wi;
    vkUpdateDescriptorSets(ctx_->device, NB + 2, w, 0, nullptr);
}

void Renderer2D::ensure_wedge_buffers(uint32_t n_pairs) {
    Context& c = *ctx_;
    // Interval lists of the refinement rounds (a round refines 4 levels in-thread, so a pair
    // can hand up to 16 intervals to the next round; topology changes hand on 2).
    const uint32_t want_iv = uint32_t(std::clamp<uint64_t>(uint64_t(n_pairs) * 8 + 16384, 16384u, 1u << 17));
    // ~24 wedges per pair on average is generous (refined pairs make more, most make a few).
    const uint32_t want_cap = uint32_t(std::clamp<uint64_t>(uint64_t(n_pairs) * 24, 1u << 16, 1u << 20));
    bool changed = false;
    if (iv_cap_ < want_iv) {
        vkDeviceWaitIdle(c.device);
        destroy(c, pair_counts_);
        destroy(c, intervals_);
        destroy(c, ray_req_);
        iv_cap_ = want_iv;
        pair_counts_ = c.createBuffer(VkDeviceSize(iv_cap_) * 8, kSsbo, false);
        intervals_ = c.createBuffer(VkDeviceSize(iv_cap_) * 2 * 40 * 4, kSsbo, false);  // 40 words each (g2d_wedge.comp)
        ray_req_ = c.createBuffer(VkDeviceSize(iv_cap_ / 2 + 1) * 8, kSsbo, false);
        changed = true;
    }
    // Ray table: the base rays plus the midpoints of a few rounds of splits.
    const uint32_t want_rays = uint32_t(std::min<uint64_t>(uint64_t(n_base_rays_) + 2ull * want_iv, 1u << 20));
    if (ray_cap_ < want_rays) {
        vkDeviceWaitIdle(c.device);
        destroy(c, ray_tab_);
        ray_cap_ = want_rays;
        ray_tab_ = c.createBuffer(VkDeviceSize(ray_cap_) * 8, kSsbo, false);
        changed = true;
    }
    if (seg_cap_ == 0) {  // path pool (48 bytes per segment); grows after an overflow
        seg_cap_ = 1u << 17;
        segpool_ = c.createBuffer(VkDeviceSize(seg_cap_) * 48, kSsbo, false);
        changed = true;
    }
    if (wedge_cap_ < want_cap) {
        vkDeviceWaitIdle(c.device);
        destroy(c, wedges_);
        wedge_cap_ = want_cap;
        wedges_ = c.createBuffer(VkDeviceSize(wedge_cap_) * 64, kSsbo, false);
        changed = true;
    }
    if (!draw_args_.buffer) {
        // Device local (shaders read it all the time); the wanted wedge count is copied to a
        // small host-visible buffer at the end of each frame for the capacity check.
        draw_args_ = c.createBuffer(2048, kSsbo | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
        wanted_host_ = make_readback(c, 128);
        std::memset(wanted_host_.mapped, 0, 128);
        changed = true;
    }
    if (changed && W_ > 0) write_descriptors();
}

// Wedge method: count -> scan -> emit -> rasterise -> fold (see g2d_wedge.comp).
void Renderer2D::record_wedges(VkCommandBuffer cmd, PC& pc, const RenderSettings2& rs) {
    if (n_pairs_ == 0 || n_lights_ == 0 || total_power_ <= 0) return;
    const uint32_t groups = (n_pairs_ + 63) / 64;
    pc.n_pairs = n_pairs_;
    pc.wedge_cap = wedge_cap_;
    // State words (g2d_scan.comp): draw args, totals, diagnostics, list capacity.
    uint32_t hdr[20] = {6, 0, 0, 0, 0, 0, 0, 0, 0, 0, iv_cap_, 0, wnode_count_, wprim_count_, n_base_rays_, 0,
                        0, seg_cap_, ray_cap_, 0};
    vkCmdUpdateBuffer(cmd, draw_args_.buffer, 0, sizeof hdr, hdr);
    fullBarrier(cmd);
    // Rounds: trace the round's rays (round 0: all base rays), then count, scan and write
    // the wedges of its intervals (round 0: the base pairs). Later rounds are indirect
    // dispatches sized by the previous scan (usually small or empty).
    const uint32_t rounds = refine_rounds_;
    for (uint32_t r = 0; r < rounds; ++r) {
        const VkDeviceSize args = VkDeviceSize(32 + 8 * r) * 4, targs = args + 16;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, wedge_);
        pc.wedge_mode = (r << 4) | 2u;
        vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
        if (r == 0) vkCmdDispatch(cmd, (n_base_rays_ + 63) / 64, 1, 1);
        else vkCmdDispatchIndirect(cmd, draw_args_.buffer, targs);
        fullBarrier(cmd);
        for (uint32_t mode = 0; mode < 2; ++mode) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, wedge_);
            pc.wedge_mode = (r << 4) | mode;
            vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
            if (r == 0) vkCmdDispatch(cmd, groups, 1, 1);
            else vkCmdDispatchIndirect(cmd, draw_args_.buffer, args);
            fullBarrier(cmd);
            if (mode == 0) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, scan_);
                vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
                vkCmdDispatch(cmd, 1, 1, 1);
                fullBarrier(cmd);
            }
        }
        VkBufferCopy next{11 * 4, 9 * 4, 4};  // the next round's interval count
        vkCmdCopyBuffer(cmd, draw_args_.buffer, draw_args_.buffer, 1, &next);
        fullBarrier(cmd);
    }
    {
        VkBufferCopy hc{0, 0, 128};  // draw args + wanted counts -> host (capacity checks)
        vkCmdCopyBuffer(cmd, draw_args_.buffer, wanted_host_.buffer, 1, &hc);
        fullBarrier(cmd);
    }
    mark(cmd, "wedges");
    const float bounce_scale = (pc.flags & 4u) != 0u ? record_bounce(cmd, pc, rs) : 0.0f;

    VkClearValue clear{};
    VkRenderPassBeginInfo rb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rb.renderPass = wpass_[wq_];
    rb.framebuffer = wfb_;
    rb.renderArea = {{0, 0}, {uint32_t(Wa_), uint32_t(Ha_)}};
    rb.clearValueCount = 1;
    rb.pClearValues = &clear;
    vkCmdBeginRenderPass(cmd, &rb, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp{0, 0, float(Wa_), float(Ha_), 0, 1};
    VkRect2D sc{{0, 0}, {uint32_t(Wa_), uint32_t(Ha_)}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, wdraw_[wq_]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set_, 0, nullptr);
    vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
    vkCmdDrawIndirect(cmd, draw_args_.buffer, 0, 1, sizeof(VkDrawIndirectCommand));
    vkCmdEndRenderPass(cmd);
    fullBarrier(cmd);
    mark(cmd, "raster");

    PC fp = pc;
    fp.fp_scale = float(double(lights_for_rays_) / kWedgeUnit);
    fp.glow = bounce_scale;  // g2d_wfold.comp adds the bounce glow (glowB) too
    fp.glow_size[0] = (W_ + 7) / 8, fp.glow_size[1] = (H_ + 7) / 8;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, wfold_);
    vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof fp, &fp);
    vkCmdDispatch(cmd, uint32_t(Wa_ + 7) / 8, uint32_t(Ha_ + 7) / 8, 1);
    fullBarrier(cmd);
    mark(cmd, "fold");
}

// Bounce::Glow: spreads the light the wedges left on diffuse surfaces (the grid in accU_,
// one cell per 8x8 output pixels) into glowB (g2d_bounce.comp); the wedge fold adds it to
// the running sum with the returned scale.
float Renderer2D::record_bounce(VkCommandBuffer cmd, const PC& pc, const RenderSettings2& rs) {
    const int Wb = (W_ + 7) / 8, Hb = (H_ + 7) / 8;
    const float cell = 8.0f / float(div_);  // accumulation pixels per cell
    PC bp = pc;
    bp.glow_size[0] = Wb, bp.glow_size[1] = Hb;
    bp.glow = rs.bounce_radius * pc.ka / cell;  // R in cells
    // Grid energy (wedge units) -> running-sum units per accumulation pixel: a Lambertian
    // bounce of power E whose rays travel R lights the haze with E * haze * R, spread over
    // cell^2 accumulation pixels per cell; wedge -> sum units as the wedge fold.
    const float scale = float(double(pc.haze) * rs.bounce_radius * pc.ka * (double(lights_for_rays_) / kWedgeUnit) /
                              (double(cell) * cell));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, bounce_);
    for (uint32_t pass = 0; pass < 2; ++pass) {
        bp.glow_pass = pass;
        vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof bp, &bp);
        vkCmdDispatch(cmd, uint32_t(Wb + 7) / 8, uint32_t(Hb + 7) / 8, 1);
        fullBarrier(cmd);
        if (pass == 0) {  // the grid is read: clear it for the next frame (and the ray method's fold)
            vkCmdFillBuffer(cmd, accU_.buffer, 0, VkDeviceSize(Wb) * Hb * 3 * 4, 0);
            fullBarrier(cmd);
        }
    }
    mark(cmd, "bounce");
    return scale;
}

void Renderer2D::fill_pc(PC& pc, const Camera2& cam, const RenderSettings2& rs) const {
    static_assert(sizeof(PC) == 128, "push constant layout (128 bytes: the guaranteed minimum)");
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
    // 1: offline; 2: diffuse paths end in a bounce glow; 4: deposit it (the bounce passes run).
    pc.flags = rs.quality == Quality::Offline ? 1u : 0u;
    if (rs.method == Method::Wedge && rs.bounce == Bounce::Glow) pc.flags |= 2u;
    if (bounce_on(rs)) pc.flags |= 4u;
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
    pc.n_pairs = n_pairs_;
    pc.wedge_cap = wedge_cap_;
    const bool off = rs.quality == Quality::Offline;
    const uint32_t topo = uint32_t(rs.wedge_refine >= 0 ? std::min(rs.wedge_refine, 16) : (off ? 12 : 4));
    const uint32_t geo = std::min(topo, off ? 6u : 3u);
    const uint32_t spread_px = off ? 6u : 8u;  // accumulation px between neighbouring rays
    pc.refine = topo | (geo << 8) | (spread_px << 16);
    const_cast<Renderer2D*>(this)->refine_rounds_ = topo + 1;  // one level per round (g2d_wedge.comp LEVELS)
}

static bool same_view(const Camera2& a, const Camera2& b) {
    return a.center.x == b.center.x && a.center.y == b.center.y && a.height_m == b.height_m;
}
static bool same_light(const RenderSettings2& a, const RenderSettings2& b) {
    return a.width == b.width && a.height == b.height && a.rays_per_frame == b.rays_per_frame &&
           a.max_bounces == b.max_bounces && a.haze == b.haze && a.seed == b.seed && a.quality == b.quality &&
           a.surface_gain == b.surface_gain && a.method == b.method && a.wedge_layers == b.wedge_layers &&
           a.wedge_samples == b.wedge_samples && a.wedge_refine == b.wedge_refine && a.bounce == b.bounce &&
           a.bounce_radius == b.bounce_radius;
}

void Renderer2D::fetch_timestamps() {
    if (!queries_ || !queries_pending_ || n_queries_ < 2) return;
    uint64_t ts[kMaxQueries];
    if (vkGetQueryPoolResults(ctx_->device, queries_, 0, n_queries_, sizeof(uint64_t) * n_queries_, ts, sizeof(uint64_t),
                              VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
        const double k = ctx_->timestampPeriod * 1e-6;
        gpu_ms_ = double(ts[n_queries_ - 1] - ts[0]) * k;
        pass_ms_.clear();
        for (uint32_t i = 1; i < n_queries_; ++i) {
            double ms = double(ts[i] - ts[i - 1]) * k;
            bool found = false;
            for (auto& p : pass_ms_)
                if (std::strcmp(p.name, query_names_[i]) == 0) p.ms += ms, found = true;
            if (!found) pass_ms_.push_back({query_names_[i], ms});
        }
        queries_pending_ = false;
    }
}

void Renderer2D::mark(VkCommandBuffer cmd, const char* name) {
    if (!queries_ || n_queries_ >= kMaxQueries - 1) return;
    query_names_[n_queries_] = name;
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queries_, n_queries_++);
}

void Renderer2D::record_range(const Camera2& cam, const RenderSettings2& rs, VkCommandBuffer cmd, uint32_t batch_begin,
                              uint32_t batch_end, bool begin_frame, bool end_frame) {
    const uint32_t N = lights_for_rays_;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &set_, 0, nullptr);
    PC pc;
    fill_pc(pc, cam, rs);
    if (begin_frame) {
        if (queries_) {
            vkCmdResetQueryPool(cmd, queries_, 0, kMaxQueries);
            n_queries_ = 0;
            queries_pending_ = false;
            query_names_[n_queries_] = "begin";
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, queries_, n_queries_++);
        }
        const uint32_t uploads = upload_frame_;
        record_uploads(cmd);  // scene changes since the last frame, before anything reads them
        if (upload_frame_ != uploads) mark(cmd, "upload");
        if (frame_in_accum_ == 0) {
            vkCmdFillBuffer(cmd, accF_.buffer, 0, VK_WHOLE_SIZE, 0);
            fullBarrier(cmd);
            mark(cmd, "clear");
        }
        // Mask: all of it, or only the pixels where moved shapes were or are (+ 2 px for the
        // antialiased margin). The pixel offset goes in first_ray (x | y << 16), unused there.
        int x0 = 0, y0 = 0, x1 = W_, y1 = H_;
        bool do_mask = mask_dirty_;
        if (!do_mask && mask_rect_[0] <= mask_rect_[2]) {
            x0 = std::max(0, int(std::floor((mask_rect_[0] - pc.view_lt[0]) * pc.k)) - 2);
            x1 = std::min(W_, int(std::ceil((mask_rect_[2] - pc.view_lt[0]) * pc.k)) + 2);
            y0 = std::max(0, int(std::floor((pc.view_lt[1] - mask_rect_[3]) * pc.k)) - 2);
            y1 = std::min(H_, int(std::ceil((pc.view_lt[1] - mask_rect_[1]) * pc.k)) + 2);
            // Accumulation pixels sample the mask at their centre: whole ones.
            x0 = x0 / div_ * div_, y0 = y0 / div_ * div_;
            do_mask = x1 > x0 && y1 > y0;
        }
        if (do_mask) {
            PC mp = pc;
            mp.first_ray = uint32_t(x0) | (uint32_t(y0) << 16);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mask_);
            vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof mp, &mp);
            vkCmdDispatch(cmd, uint32_t(x1 - x0 + 7) / 8, uint32_t(y1 - y0 + 7) / 8, 1);
            fullBarrier(cmd);
            const int ax0 = x0 / div_, ay0 = y0 / div_;
            const int ax1 = std::min(Wa_, (x1 + div_ - 1) / div_), ay1 = std::min(Ha_, (y1 + div_ - 1) / div_);
            mp.first_ray = uint32_t(ax0) | (uint32_t(ay0) << 16);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, relief_);  // per pixel relief data (wedges)
            vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof mp, &mp);
            vkCmdDispatch(cmd, uint32_t(ax1 - ax0 + 7) / 8, uint32_t(ay1 - ay0 + 7) / 8, 1);
            fullBarrier(cmd);
            mark(cmd, "mask");
        }
        mask_dirty_ = false;
        mask_rect_[0] = mask_rect_[1] = 1e30f;
        mask_rect_[2] = mask_rect_[3] = -1e30f;
    }
    const uint32_t foldGroups = uint32_t(Wa_ * Ha_ + 255) / 256;
    if (rs.method == Method::Wedge) {
        if (begin_frame) {
            record_wedges(cmd, pc, rs);
        }
        batch_end = batch_begin;  // no ray batches
    }
    for (uint32_t b = batch_begin; b < batch_end; ++b) {
        pc.first_ray = b * kBatchRays;
        pc.batch_rays = std::min(kBatchRays, N - pc.first_ray);
        if (n_lights_ > 0 && total_power_ > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, trace_);
            vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
            vkCmdDispatch(cmd, (pc.batch_rays + 63) / 64, 1, 1);
            fullBarrier(cmd);
            mark(cmd, "trace");
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fold_);
        vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
        vkCmdDispatch(cmd, foldGroups, 1, 1);
        fullBarrier(cmd);
        mark(cmd, "fold");
    }
    if (end_frame) {
        rays_total_ += N;
        ++frame_in_accum_;
        fill_pc(pc, cam, rs);  // resolve scale with this frame counted
        if (pc.glow > 0.0f) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, glow_);
            for (uint32_t pass = 0; pass < 3; ++pass) {
                pc.glow_pass = pass;
                vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
                vkCmdDispatch(cmd, uint32_t(Wg_ + 7) / 8, uint32_t(Hg_ + 7) / 8, 1);
                fullBarrier(cmd);
            }
            mark(cmd, "glow");
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, resolve_);
        vkCmdPushConstants(cmd, layout_, kStages, 0, sizeof pc, &pc);
        vkCmdDispatch(cmd, uint32_t(W_ + 7) / 8, uint32_t(H_ + 7) / 8, 1);
        fullBarrier(cmd);
        mark(cmd, "resolve");
        if (queries_) queries_pending_ = true;
    }
}

// Shared frame setup of render() / render_to_rgba8(): returns the number of batches.
static uint32_t batches_for(uint32_t N) { return (N + Renderer2D::kBatchRays - 1) / Renderer2D::kBatchRays; }

uint32_t Renderer2D::prepare(const Camera2& cam, RenderSettings2& rs) {
    fetch_timestamps();
    rs.width = std::max(rs.width, 1);
    rs.height = std::max(rs.height, 1);
    const uint32_t N = uint32_t(std::clamp(rs.rays_per_frame, 64, 1 << 28));
    const int div = rs.quality == Quality::Realtime ? 2 : 1;
    upload_lights(N, rs, float(rs.height) / std::fmax(cam.height_m, 1e-6f) / float(div));
    if (wanted_host_.mapped && wedge_cap_) {  // grow the wedge buffer after an overflow
        vmaInvalidateAllocation(ctx_->allocator, wanted_host_.alloc, 0, VK_WHOLE_SIZE);
        const uint32_t wanted = static_cast<const uint32_t*>(wanted_host_.mapped)[4];
        const uint32_t segs = static_cast<const uint32_t*>(wanted_host_.mapped)[19];
        if (segs > seg_cap_ && seg_cap_ < (1u << 21)) {  // path pool overflow: grow
            uint32_t cap = seg_cap_;
            while (cap < segs + segs / 4 && cap < (1u << 21)) cap *= 2;
            vkDeviceWaitIdle(ctx_->device);
            destroy(*ctx_, segpool_);
            seg_cap_ = cap;
            segpool_ = ctx_->createBuffer(VkDeviceSize(cap) * 48, kSsbo, false);
            if (W_ > 0) write_descriptors();
        }
        if (wanted > wedge_cap_ && wedge_cap_ < kMaxWedges) {
            uint32_t cap = wedge_cap_;
            while (cap < wanted + wanted / 4 && cap < kMaxWedges) cap *= 2;
            vkDeviceWaitIdle(ctx_->device);
            destroy(*ctx_, wedges_);
            wedge_cap_ = cap;
            wedges_ = ctx_->createBuffer(VkDeviceSize(cap) * 64, kSsbo, false);
            if (W_ > 0) write_descriptors();
        }
    }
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
    std::string why;
    if (!validate_settings(rs_in, cam, &why)) {
        error_ = "settings refused: " + why;
        return;
    }
    RenderSettings2 rs = rs_in;
    uint32_t nb = prepare(cam, rs);
    record_range(cam, rs, cmd, 0, nb, true, true);
}

bool Renderer2D::render_to_rgba8(const Camera2& cam, const RenderSettings2& rs_in, std::vector<uint8_t>& out) {
    Context& c = *ctx_;
    std::string why;
    if (!validate_settings(rs_in, cam, &why)) {
        error_ = "settings refused: " + why;
        return false;
    }
    RenderSettings2 rs = rs_in;
    const uint32_t nb = rs.method == Method::Wedge ? 1 : prepare(cam, rs), chunk = 4;  // a few batches per submit: no driver timeout
    if (rs.method == Method::Wedge) {
        // One frame; if the wedge buffer overflowed, prepare() grows it and we render again.
        const int attempts = 4;
        for (int attempt = 0; attempt < attempts; ++attempt) {
            prepare(cam, rs);
            VkCommandBuffer cmd = c.beginOneShot();
            record_range(cam, rs, cmd, 0, 1, true, true);
            c.endOneShot(cmd);
            vmaInvalidateAllocation(c.allocator, wanted_host_.alloc, 0, VK_WHOLE_SIZE);
            const uint32_t wanted = static_cast<const uint32_t*>(wanted_host_.mapped)[4];
            const uint32_t segs = static_cast<const uint32_t*>(wanted_host_.mapped)[19];
            if ((wanted <= wedge_cap_ || wedge_cap_ >= kMaxWedges) && (segs <= seg_cap_ || seg_cap_ >= (1u << 21))) break;
            if (attempt + 1 == attempts) break;  // keep what fitted
            frame_in_accum_ = 0;  // redo this frame from scratch
            rays_total_ = 0;
            have_last_ = false;
        }
        return readback_rgba8(out);
    }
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

Renderer2D::WedgeStats Renderer2D::wedge_stats() {
    WedgeStats st;
    st.pairs = n_pairs_;
    st.bvh_nodes = wnode_count_;
    st.bvh_prims = wprim_count_;
    if (!draw_args_.buffer) return st;
    Context& c = *ctx_;
    Buffer rb = make_readback(c, 2048);
    VkCommandBuffer cmd = c.beginOneShot();
    fullBarrier(cmd);
    VkBufferCopy region{0, 0, 2048};
    vkCmdCopyBuffer(cmd, draw_args_.buffer, rb.buffer, 1, &region);
    fullBarrier(cmd);
    c.endOneShot(cmd);
    vmaInvalidateAllocation(c.allocator, rb.alloc, 0, VK_WHOLE_SIZE);
    const uint32_t* a = static_cast<const uint32_t*>(rb.mapped);
    st.drawn = a[1];
    st.wanted = a[4];
    st.traces = a[5];
    st.unresolved = a[6];
    st.full_paths = a[7];
    for (uint32_t r = 0; r < refine_rounds_; ++r) st.intervals_per_round.push_back(a[200 + r]);
    c.destroyBuffer(rb);
    return st;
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
