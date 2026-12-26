#include "d3/graphics/renderer.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <future>

#include "spv/water_vert.h"
#include "spv/water_frag.h"
#include "spv/drop_vert.h"
#include "spv/drop_frag.h"
#include "spv/exposure_comp.h"
#include "spv/fullscreen_vert.h"
#include "spv/glass_back_frag.h"
#include "spv/glass_back_vert.h"
#include "spv/glass_far_frag.h"
#include "spv/glass_frag.h"
#include "spv/glass_refract_frag.h"
#include "spv/probe_frag.h"
#include "spv/probe_sky_frag.h"
#include "spv/probe_vert.h"
#include "spv/mesh_vert.h"
#include "spv/opaque_frag.h"
#include "spv/post_frag.h"
#include "spv/opaque_flux_frag.h"
#include "spv/water_cube_frag.h"
#include "spv/opaque_half_frag.h"
#include "spv/taa_half_frag.h"
#include "spv/bloomdown_half_frag.h"
#include "spv/bloomup_half_frag.h"
#include "spv/strand_flux_frag.h"
#include "spv/refl_flux_frag.h"
#include "spv/probe_flux_frag.h"
#include "spv/shadow_vert.h"
#include "spv/sky_frag.h"
#include "spv/skylut_frag.h"
#include "spv/ssao_frag.h"
#include "spv/rsm_vert.h"
#include "spv/rsm_frag.h"
#include "spv/gi_frag.h"
#include "spv/taa_frag.h"
#include "spv/strand_vert.h"
#include "spv/strand_frag.h"
#include "spv/lampshadow_vert.h"
#include "spv/masked_frag.h"
#include "spv/shadowmasked_vert.h"
#include "spv/refl_vert.h"
#include "spv/refl_frag.h"
#include "spv/bloomdown_frag.h"
#include "spv/bloomup_frag.h"
#include "spv/giblur_frag.h"
#include "spv/rt_shadow_rgen.h"
#include "spv/rt_trans_rgen.h"
#include "spv/rt_rmiss.h"
#include "spv/rt_shadow_rmiss.h"
#include "spv/rt_rchit.h"
#include "spv/rt_shadow_query_comp.h"
#include "spv/rt_trans_query_comp.h"

#include <map>
#include <tuple>

namespace d3::gfx {

namespace {

// Matches `Frame` in shaders/common.glsl (std140, vec4/mat4 only).
struct FrameUBO {
    mat4 viewProj, invViewProj, view, shadowViewProj;
    vec4 camPos, sunDir, sunIlluminance;
    vec4 ambientCube[6];
    vec4 windowMin, windowMax, windowRadiance, roomMin, roomMax, indirect;
    vec4 lampPos, lampIntensity;
    vec4 shadowParams, shadowExtra, screen, exposureCtl, post;
    vec4 atmo0, atmoRayleigh, atmoMie, atmoOzone, atmo1, nightSky;
    vec4 aoParams;
    mat4 prevViewProj, invShadowViewProj;
    vec4 taa, giParams, sunRadiance;
    mat4 lampViewProj;
    vec4 lampShadowParams, lampDir, ssr;
    mat4 reflViewProj;
    vec4 reflPlane;
    vec4 bloom;
    vec4 rt;  // x RT shadow mask on, y dispersion mode, z max interfaces, w water instance (-1 none)
    vec4 rtRect;  // RT glass/water pass: first pixel xy, size zw
    vec4 glassProbe;        // cube of the surroundings: centre, w valid
    vec4 probeOther;        // centre of the other cube: being drawn, or w > 0: share it still has in the picture
    mat4 probeViewProj[6];
    vec4 fluxLevel[5];
    vec4 fluxInfo;
};

// Matches `DrawInfo` in shaders/rt_core.glsl (std430).
struct RtDrawInfo {
    mat4 model;
    mat4 normalMat;
    uint32_t firstIndex;
    int32_t vertexOffset;
    uint32_t material;
    uint32_t kindFlags;  // kind | flags << 8 (bit 0 thin sheet, bit 1 two-sided)
};
static_assert(sizeof(RtDrawInfo) == 144, "RtDrawInfo layout");
constexpr uint32_t kRtKindWater = 3;
constexpr uint32_t kRtMaskOpaqueShadow = 0x01, kRtMaskTransmissive = 0x02, kRtMaskOpaqueNoShadow = 0x04;

constexpr uint32_t kMaxMarks = 48;  // timestamps per frame slot

VkDeviceAddress alignUp(VkDeviceAddress v, VkDeviceAddress a) { return (v + a - 1) / a * a; }

mat4 transposed(const mat4& m) {
    mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) r.at(i, j) = m.at(j, i);
    return r;
}

struct PushConstants {
    mat4 model;
    uint32_t material;
    uint32_t flags;
    uint32_t pad[2];
};

struct ExposureState {
    float ev100, exposure, avgLum, pad;
    float wb[4];
};

constexpr VkFormat kAoFormat = VK_FORMAT_R16G16_SFLOAT;  // AO and the depth it belongs to
constexpr uint32_t kSkyLutW = 192, kSkyLutH = 108;

// Matches `Water` in shaders/water.glsl (followed by nx * nz floats).
struct WaterGPU {
    mat4 toWorld;
    vec4 size;    // sizeX, sizeZ, nx, nz
    vec4 absorb;  // rgb 1/m, w unused
};

// Matches `Pile` in shaders/pile.glsl.
struct PileGPU {
    mat4 toWorld, toLocal;
    vec4 size, strand, uvU, uvV, info;
};
constexpr uint32_t kMaxPiles = 8;
constexpr float kPileCell = 0.03f;

// FNV-1a over raw bytes. Only fields without padding may go in.
template <class T>
void hashIn(uint64_t& h, const T& v) {
    unsigned char b[sizeof(T)];
    std::memcpy(b, &v, sizeof b);
    for (unsigned char c : b) h = (h ^ c) * 0x100000001b3ull;
}
constexpr uint64_t kHashStart = 0xcbf29ce484222325ull;

// The part of kImageStages inside a render pass
constexpr VkPipelineStageFlags kPassStages = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                             VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

VkRenderPass makePass(VkDevice dev, VkFormat color, VkImageLayout colorFinal, VkFormat depth, VkImageLayout depthFinal,
                      bool depthStore, bool colorLoad = false) {
    VkAttachmentDescription att[2]{};
    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthRef{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    uint32_t n = 0;
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    if (color != VK_FORMAT_UNDEFINED) {
        att[n].format = color;
        att[n].samples = VK_SAMPLE_COUNT_1_BIT;
        att[n].loadOp = colorLoad ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[n].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att[n].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[n].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[n].initialLayout = colorLoad ? colorFinal : VK_IMAGE_LAYOUT_UNDEFINED;
        att[n].finalLayout = colorFinal;
        colorRef.attachment = n++;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;
    }
    if (depth != VK_FORMAT_UNDEFINED) {
        att[n].format = depth;
        att[n].samples = VK_SAMPLE_COUNT_1_BIT;
        att[n].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        att[n].storeOp = depthStore ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[n].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[n].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[n].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att[n].finalLayout = depthFinal;
        depthRef.attachment = n++;
        sub.pDepthStencilAttachment = &depthRef;
    }
    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].dstSubpass = 0;
    deps[0].srcStageMask = kImageStages;
    deps[0].dstStageMask = kPassStages;
    deps[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    deps[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    deps[1] = deps[0];
    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = kPassStages;
    deps[1].dstStageMask = kImageStages;
    VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    ci.attachmentCount = n;
    ci.pAttachments = att;
    ci.subpassCount = 1;
    ci.pSubpasses = &sub;
    ci.dependencyCount = 2;
    ci.pDependencies = deps;
    VkRenderPass rp;
    D3_VK_CHECK(vkCreateRenderPass(dev, &ci, nullptr, &rp));
    return rp;
}

// HDR colour + depth that was written by the prepass: depth is loaded and used
// read-only so the same image can be sampled for AO up-sampling.
VkRenderPass makeMainPass(VkDevice dev, VkFormat color, VkFormat depth, bool colorLoad, bool storeOpNone) {
    VkAttachmentDescription att[2]{};
    att[0].format = color;
    att[0].samples = VK_SAMPLE_COUNT_1_BIT;
    att[0].loadOp = colorLoad ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att[0].initialLayout = colorLoad ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    att[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    att[1].format = depth;
    att[1].samples = VK_SAMPLE_COUNT_1_BIT;
    // Kept although the pass only reads it: DONT_CARE leaves the contents undefined after the pass, and the RT
    // glass/water pass and later passes sample this depth. NONE keeps it without writing the same values back.
    att[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    att[1].storeOp = storeOpNone ? VK_ATTACHMENT_STORE_OP_NONE_EXT : VK_ATTACHMENT_STORE_OP_STORE;
    att[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    att[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    VkAttachmentReference cref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference dref{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &cref;
    sub.pDepthStencilAttachment = &dref;
    VkSubpassDependency deps[2]{};
    deps[0] = {VK_SUBPASS_EXTERNAL, 0, kImageStages, kPassStages,
               VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, 0};
    deps[1] = {0, VK_SUBPASS_EXTERNAL, kPassStages, kImageStages,
               VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, 0};
    VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    ci.attachmentCount = 2;
    ci.pAttachments = att;
    ci.subpassCount = 1;
    ci.pSubpasses = &sub;
    ci.dependencyCount = 2;
    ci.pDependencies = deps;
    VkRenderPass rp;
    D3_VK_CHECK(vkCreateRenderPass(dev, &ci, nullptr, &rp));
    return rp;
}

VkRenderPass makeRsmPass(VkDevice dev, VkFormat flux, VkFormat normal, VkFormat depth) {
    VkAttachmentDescription att[3]{};
    VkFormat fmts[3] = {flux, normal, depth};
    for (int i = 0; i < 3; ++i) {
        att[i].format = fmts[i];
        att[i].samples = VK_SAMPLE_COUNT_1_BIT;
        att[i].loadOp = i == 2 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_CLEAR;
        att[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[i].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att[i].finalLayout = i == 2 ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkAttachmentReference cref[2] = {{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, {1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};
    VkAttachmentReference dref{2, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 2;
    sub.pColorAttachments = cref;
    sub.pDepthStencilAttachment = &dref;
    VkSubpassDependency deps[2]{};
    deps[0] = {VK_SUBPASS_EXTERNAL, 0, kImageStages, kPassStages,
               VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, 0};
    deps[1] = {0, VK_SUBPASS_EXTERNAL, kPassStages, kImageStages,
               VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, 0};
    VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    ci.attachmentCount = 3;
    ci.pAttachments = att;
    ci.subpassCount = 1;
    ci.pSubpasses = &sub;
    ci.dependencyCount = 2;
    ci.pDependencies = deps;
    VkRenderPass rp;
    D3_VK_CHECK(vkCreateRenderPass(dev, &ci, nullptr, &rp));
    return rp;
}

// Halton low-discrepancy sequence for sub-pixel jitter.
float halton(uint32_t i, uint32_t b) {
    float f = 1.0f, r = 0.0f;
    while (i > 0) {
        f /= float(b);
        r += f * float(i % b);
        i /= b;
    }
    return r;
}

struct PipeDesc {
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkRenderPass pass = VK_NULL_HANDLE;
    bool meshInput = false;
    bool positionOnly = false;
    bool depthTest = false, depthWrite = false;
    VkCompareOp depthOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkCullModeFlags cull = VK_CULL_MODE_BACK_BIT;
    bool depthBias = false;
    int blend = 0;  // 0 none, 1 glass (src*1 + dst*srcAlpha), 2 additive
    bool hasColor = true;
    uint32_t colorCount = 1;
    const VkSpecializationInfo* spec = nullptr;  // of the fragment shader
};

VkPipeline makePipeline(VkDevice dev, const PipeDesc& d) {
    VkPipelineShaderStageCreateInfo st[2]{};
    st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    st[0].module = d.vs;
    st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    st[1].module = d.fs;
    st[1].pName = "main";
    st[1].pSpecializationInfo = d.spec;

    VkVertexInputBindingDescription bind{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[3] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, px)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, nx)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, u)},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    if (d.meshInput) {
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &bind;
        vi.vertexAttributeDescriptionCount = d.positionOnly ? 1 : 3;
        vi.pVertexAttributeDescriptions = attrs;
    }
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = d.cull;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    rs.depthBiasEnable = d.depthBias;
    rs.depthBiasConstantFactor = 1.5f;
    rs.depthBiasSlopeFactor = 2.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = d.depthTest;
    ds.depthWriteEnable = d.depthWrite;
    ds.depthCompareOp = d.depthOp;
    VkPipelineColorBlendAttachmentState cbs2[2]{};
    VkPipelineColorBlendAttachmentState& cb = cbs2[0];
    cb.colorWriteMask = 0xF;
    cbs2[1].colorWriteMask = 0xF;
    if (d.blend == 1) {
        cb.blendEnable = VK_TRUE;
        cb.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        cb.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cb.colorBlendOp = VK_BLEND_OP_ADD;
        cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cb.alphaBlendOp = VK_BLEND_OP_ADD;
    } else if (d.blend == 2) {
        cb.blendEnable = VK_TRUE;
        cb.srcColorBlendFactor = cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        cb.srcAlphaBlendFactor = cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cb.colorBlendOp = cb.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = d.hasColor ? d.colorCount : 0;
    cbs.pAttachments = cbs2;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dyn;

    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    ci.stageCount = d.fs ? 2 : 1;
    ci.pStages = st;
    ci.pVertexInputState = &vi;
    ci.pInputAssemblyState = &ia;
    ci.pViewportState = &vp;
    ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms;
    ci.pDepthStencilState = &ds;
    ci.pColorBlendState = &cbs;
    ci.pDynamicState = &dy;
    ci.layout = d.layout;
    ci.renderPass = d.pass;
    VkPipeline p;
    D3_VK_CHECK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &ci, nullptr, &p));
    return p;
}

void setViewport(VkCommandBuffer cmd, uint32_t w, uint32_t h) {
    VkViewport v{0, 0, float(w), float(h), 0.0f, 1.0f};
    VkRect2D sc{{0, 0}, {w, h}};
    vkCmdSetViewport(cmd, 0, 1, &v);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

VkFramebuffer makeFb(VkDevice dev, VkRenderPass rp, std::initializer_list<VkImageView> views, uint32_t w, uint32_t h) {
    std::vector<VkImageView> v(views);
    VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    ci.renderPass = rp;
    ci.attachmentCount = uint32_t(v.size());
    ci.pAttachments = v.data();
    ci.width = w;
    ci.height = h;
    ci.layers = 1;
    VkFramebuffer fb;
    D3_VK_CHECK(vkCreateFramebuffer(dev, &ci, nullptr, &fb));
    return fb;
}

// Rebuilds the mips below level 0 of some layers with linear blits. All levels are and stay readable by shaders.
void buildMips(VkCommandBuffer cmd, const Image& im, uint32_t layer, uint32_t layers, VkPipelineStageFlags stages) {
    auto barrier = [&](uint32_t level, VkImageLayout from, VkImageLayout to) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = im.image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layer, layers};
        vkCmdPipelineBarrier(cmd, stages, stages, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    const VkImageLayout read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    for (uint32_t m = 1; m < im.mips; ++m) {
        barrier(m - 1, read, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        barrier(m, read, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageBlit bl{};
        bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, layer, layers};
        bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, layer, layers};
        bl.srcOffsets[1] = {int32_t(std::max(1u, im.width >> (m - 1))), int32_t(std::max(1u, im.height >> (m - 1))), 1};
        bl.dstOffsets[1] = {int32_t(std::max(1u, im.width >> m)), int32_t(std::max(1u, im.height >> m)), 1};
        vkCmdBlitImage(cmd, im.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
        barrier(m - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, read);
        barrier(m, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, read);
    }
}

uint16_t toHalf(float f) {
    uint32_t x;
    std::memcpy(&x, &f, 4);
    uint32_t sign = (x >> 16) & 0x8000u;
    int32_t e = int32_t((x >> 23) & 0xFF) - 127 + 15;
    uint32_t m = x & 0x7FFFFFu;
    if (e <= 0) {
        if (e < -10) return uint16_t(sign);
        m |= 0x800000u;
        return uint16_t(sign | (m >> (14 - e)));
    }
    if (e >= 31) return uint16_t(sign | 0x7C00u);
    return uint16_t(sign | (uint32_t(e) << 10) | (m >> 13));
}

// Fresnel transmittance of a thin glass slab (two surfaces, no absorption).
float slabTransmittance(float cosI, float n) {
    cosI = clampf(cosI, 1e-3f, 1.0f);
    float sinT2 = (1 - cosI * cosI) / (n * n);
    float cosT = std::sqrt(std::fmax(0.0f, 1 - sinT2));
    float rs = (cosI - n * cosT) / (cosI + n * cosT);
    float rp = (n * cosI - cosT) / (n * cosI + cosT);
    float R = 0.5f * (rs * rs + rp * rp);
    return (1 - R) * (1 - R) / (1 - R * R);
}

}  // namespace

bool Renderer::init(Context& ctx, const Scene& scene, VkFormat outputFormat, VkImageLayout outputFinalLayout) {
    ctx_ = &ctx;
    scene_ = &scene;
    outFormat_ = outputFormat;
    outFinalLayout_ = outputFinalLayout;
    depthFormat_ = VK_FORMAT_UNDEFINED;
    for (VkFormat f : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D16_UNORM})
        if (ctx.formatSupports(f, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) {
            depthFormat_ = f;
            break;
        }
    if (depthFormat_ == VK_FORMAT_UNDEFINED) fatal("no sampleable depth format");
    if (!ctx.formatSupports(hdrFormat_, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))
        fatal("RGBA16F render targets are not supported");
    const VkFormat compact = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    compactOk_ = ctx.formatSupports(compact, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
    compactMips_ = ctx.formatSupports(compact, VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT);
    msLut_ = new MultiScatterLUT();
    createStaticResources();
    createPipelines();
    createRt();
    if (ctx.timestamps) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = kMaxMarks * kFramesInFlight;
        if (vkCreateQueryPool(ctx.device, &qi, nullptr, &queryPool_) != VK_SUCCESS) queryPool_ = VK_NULL_HANDLE;
    }
    return true;
}

void Renderer::uploadScene() {
    const Scene& sc = *scene_;
    // Geometry
    const VkDeviceSize vb = sc.vertices.size() * sizeof(Vertex), ib = sc.indices.size() * sizeof(uint32_t);
    // With ray tracing the same buffers are BLAS build inputs and storage buffers for the
    // RT shaders (vertex fetch at hits).
    const VkBufferUsageFlags rtGeom = ctx_->rt.any() ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                                           VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR
                                                     : 0;
    vbo_ = ctx_->createBuffer(vb, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | rtGeom, false);
    ibo_ = ctx_->createBuffer(ib, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | rtGeom, false);
    ctx_->uploadBuffer(vbo_, sc.vertices.data(), vb);
    ctx_->uploadBuffer(ibo_, sc.indices.data(), ib);
    // Materials (host visible: the lamp material changes at runtime)
    materials_ = ctx_->createBuffer(std::max<size_t>(1, sc.materials.size()) * sizeof(MaterialGPU),
                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    for (size_t i = 0; i < sc.materials.size(); ++i) {
        MaterialGPU g = sc.materials[i].gpu();
        std::memcpy(static_cast<char*>(materials_.mapped) + i * sizeof(MaterialGPU), &g, sizeof g);
    }
}

void Renderer::rebuildScene() {
    vkDeviceWaitIdle(ctx_->device);
    sceneDirty_ = false;
    destroySizeDependent();
    destroyRt();
    shadowKey_ = 0;
    for (Buffer* b : {&vbo_, &ibo_, &materials_}) ctx_->destroyBuffer(*b);
    uploadScene();
    writeGlobalSets();
    createRt();
    for (GlassDraw& g : glassDraws_) g.known = false;
    sizeDirty_ = true;
}

void Renderer::createStaticResources() {
    VkDevice dev = ctx_->device;
    const Scene& sc = *scene_;
    uploadScene();
    for (auto& u : ubo_) u = ctx_->createBuffer(sizeof(FrameUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    for (auto& pb : pileBuf_) pb = ctx_->createBuffer(sizeof(PileGPU) * kMaxPiles, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    {
        // Water: header (WaterGPU) + nx * nz depths per frame in flight; grid mesh with a skirt.
        WaterBody wb = sc.waters.empty() ? WaterBody{} : sc.waters[0];
        if (sc.waters.empty()) wb.nx = wb.nz = 2;
        waterDepth_.assign(size_t(wb.nx) * wb.nz, wb.restDepth);
        for (auto& b : waterBuf_)
            b = ctx_->createBuffer(sizeof(WaterGPU) + (waterDepth_.size() + kMaxDroplets * 4) * sizeof(float),
                                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        if (!sc.waters.empty()) {
            std::vector<Vertex> vv;
            std::vector<uint32_t> ii;
            const uint32_t nx = wb.nx, nz = wb.nz;
            // top: px, pz = sample coordinates, py = 1 (on the surface)
            for (uint32_t j = 0; j < nz; ++j)
                for (uint32_t i = 0; i < nx; ++i) vv.push_back({float(i), 1.0f, float(j), 0, 1, 0, 0, 0});
            for (uint32_t j = 0; j + 1 < nz; ++j)
                for (uint32_t i = 0; i + 1 < nx; ++i) {
                    uint32_t a = j * nx + i, b = a + 1, c = a + nx, d = c + 1;
                    for (uint32_t k : {a, c, b, b, c, d}) ii.push_back(k);
                }
            // skirt: the four sides down to the bottom (py = 0), outward normals; u = 1 marks a side
            auto side = [&](uint32_t count, auto at, vec3 n) {
                uint32_t base = uint32_t(vv.size());
                for (uint32_t k = 0; k < count; ++k) {
                    vec2 p = at(k);
                    vv.push_back({p.x, 1.0f, p.y, n.x, n.y, n.z, 1, 0});
                    vv.push_back({p.x, 0.0f, p.y, n.x, n.y, n.z, 1, 0});
                }
                for (uint32_t k = 0; k + 1 < count; ++k) {
                    uint32_t a = base + k * 2;
                    for (uint32_t q : {a, a + 1, a + 2, a + 2, a + 1, a + 3}) ii.push_back(q);
                }
            };
            side(nx, [&](uint32_t k) { return vec2{float(k), 0.0f}; }, vec3(0, 0, -1));
            side(nx, [&](uint32_t k) { return vec2{float(k), float(nz - 1)}; }, vec3(0, 0, 1));
            side(nz, [&](uint32_t k) { return vec2{0.0f, float(k)}; }, vec3(-1, 0, 0));
            side(nz, [&](uint32_t k) { return vec2{float(nx - 1), float(k)}; }, vec3(1, 0, 0));
            waterIndexCount_ = uint32_t(ii.size());
            MeshBuilder ball;
            ball.sphere(vec3(0, 0, 0), 1.0f, 12, 7);
            dropIndexCount_ = uint32_t(ball.indices.size());
            dropVbo_ = ctx_->createBuffer(ball.vertices.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
            dropIbo_ = ctx_->createBuffer(ball.indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
            ctx_->uploadBuffer(dropVbo_, ball.vertices.data(), ball.vertices.size() * sizeof(Vertex));
            ctx_->uploadBuffer(dropIbo_, ball.indices.data(), ball.indices.size() * sizeof(uint32_t));
            waterVbo_ = ctx_->createBuffer(vv.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
            waterIbo_ = ctx_->createBuffer(ii.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
            ctx_->uploadBuffer(waterVbo_, vv.data(), vv.size() * sizeof(Vertex));
            ctx_->uploadBuffer(waterIbo_, ii.data(), ii.size() * sizeof(uint32_t));
        }
    }
    exposure_ = ctx_->createBuffer(sizeof(ExposureState), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
    ExposureState es{1000.0f, 1.0f / (1.2f * 1024.0f), 0, 0, {0.0f, 0.0f, 0.0f, 0.0f}};  // wb 0 = snap on the first frame
    ctx_->uploadBuffer(exposure_, &es, sizeof es);

    // Samplers
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 16.0f;
    D3_VK_CHECK(vkCreateSampler(dev, &si, nullptr, &linearClamp_));
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    D3_VK_CHECK(vkCreateSampler(dev, &si, nullptr, &trilinearClamp_));
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    D3_VK_CHECK(vkCreateSampler(dev, &si, nullptr, &nearestClamp_));

    // Sky LUTs. Sky-view LUT azimuth wraps: use clamp, the seam is one texel.
    skyLut_ = ctx_->createImage(kSkyLutW, kSkyLutH, hdrFormat_,
                                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    multiScatter_ = ctx_->createImage(MultiScatterLUT::kSizeMu, MultiScatterLUT::kSizeH, VK_FORMAT_R16G16B16A16_SFLOAT,
                                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    // Render passes
    shadowPass_ = makePass(dev, VK_FORMAT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED, VK_FORMAT_D16_UNORM,
                           VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, true);
    skyLutPass_ = makePass(dev, hdrFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_UNDEFINED,
                           VK_IMAGE_LAYOUT_UNDEFINED, false);
    prepass_ = makePass(dev, VK_FORMAT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED, depthFormat_,
                        VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, true);
    aoPass_ = makePass(dev, kAoFormat, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_UNDEFINED,
                       VK_IMAGE_LAYOUT_UNDEFINED, false);
    finalPass_ = makePass(dev, outFormat_, outFinalLayout_, VK_FORMAT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED, false);
    hiddenPass_ = makePass(dev, outFormat_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_FORMAT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED, false);
    skyLutFb_ = makeFb(dev, skyLutPass_, {skyLut_.view}, kSkyLutW, kSkyLutH);

    // Descriptor layouts
    VkDescriptorSetLayoutBinding g[12] = {
        {5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {11, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr},
        {6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {8, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {9, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    // The RT passes (compute or raygen) read the whole global set too.
    VkShaderStageFlags rtStages = 0;
    if (ctx_->rt.query) rtStages |= VK_SHADER_STAGE_COMPUTE_BIT;
    if (ctx_->rt.pipeline) rtStages |= VK_SHADER_STAGE_RAYGEN_BIT_KHR;
    for (auto& b : g)
        if (b.stageFlags != VK_SHADER_STAGE_ALL) b.stageFlags |= rtStages;
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = 12;
    lci.pBindings = g;
    D3_VK_CHECK(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &globalLayout_));
    // HDR set: 0 frame (or bloom source level), 1 bloom result
    VkDescriptorSetLayoutBinding h[2] = {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                          VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                                         {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    lci.bindingCount = 2;
    lci.pBindings = h;
    D3_VK_CHECK(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &hdrLayout_));

    // Screen set: 0 depth, 1 AO, 2 GI, 3 RSM flux, 4 RSM normal, 5 RSM depth, 6 previous colour,
    // 7 planar reflection, 8 RT sun shadow mask (a dummy when RT is unavailable)
    VkDescriptorSetLayoutBinding sb[9];
    for (uint32_t i = 0; i < 9; ++i) sb[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    lci.bindingCount = 9;
    lci.pBindings = sb;
    D3_VK_CHECK(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &screenLayout_));
    // TAA set: 0 current HDR, 1 history, 2 depth
    lci.bindingCount = 3;
    D3_VK_CHECK(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &taaLayout_));

    // Glass set: the numbers of the screen set where they mean the same (0 depth, 6 previous colour); 1, 2 back
    // faces of the layer (normal, depth), 3 depth of the nearest front faces, 4 cube of the surroundings, 5 the cube before
    // it. A set of its own keeps the pipeline within the 16 samplers per stage that Vulkan guarantees.
    for (uint32_t i = 0; i < 7; ++i) sb[i].binding = i;
    lci.bindingCount = 7;
    D3_VK_CHECK(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &glassLayout_));

    VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
    VkDescriptorSetLayout meshSets[2] = {globalLayout_, screenLayout_};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 2;
    plci.pSetLayouts = meshSets;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges = &pcr;
    D3_VK_CHECK(vkCreatePipelineLayout(dev, &plci, nullptr, &meshLayout_));
    meshSets[1] = glassLayout_;
    D3_VK_CHECK(vkCreatePipelineLayout(dev, &plci, nullptr, &glassPipeLayout_));
    VkDescriptorSetLayout both[2] = {globalLayout_, hdrLayout_};
    plci.setLayoutCount = 2;
    plci.pSetLayouts = both;
    plci.pushConstantRangeCount = 0;
    D3_VK_CHECK(vkCreatePipelineLayout(dev, &plci, nullptr, &postLayout_));
    VkDescriptorSetLayout taaSets[2] = {globalLayout_, taaLayout_};
    plci.pSetLayouts = taaSets;
    D3_VK_CHECK(vkCreatePipelineLayout(dev, &plci, nullptr, &taaPipeLayout_));

    VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8},
                                     {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 124 + 8 * 7 + 2 * 9},
                                     {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 16}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    dpci.maxSets = 28 + 8 + 2;
    dpci.poolSizeCount = 3;
    dpci.pPoolSizes = sizes;
    D3_VK_CHECK(vkCreateDescriptorPool(dev, &dpci, nullptr, &descPool_));
    VkDescriptorSetLayout layouts[kFramesInFlight];
    for (auto& l : layouts) l = globalLayout_;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = descPool_;
    ai.descriptorSetCount = kFramesInFlight;
    ai.pSetLayouts = layouts;
    D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, globalSet_.data()));
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &hdrLayout_;
    D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &hdrSet_));
    ai.pSetLayouts = &screenLayout_;
    D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &screenSet_));
    D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &screenSetB_));
    for (int i = 0; i < 2; ++i) {
        ai.pSetLayouts = &taaLayout_;
        D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &taaSets_[i]));
        ai.pSetLayouts = &hdrLayout_;
        D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &postSets_[i]));
    }
    ai.pSetLayouts = &screenLayout_;
    for (VkDescriptorSet& fs : fluxSets_) D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &fs));
    ai.pSetLayouts = &glassLayout_;
    for (auto& cube : glassSets_)
        for (auto& layer : cube)
            for (VkDescriptorSet& gs : layer) D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &gs));
    ai.pSetLayouts = &hdrLayout_;
    for (VkDescriptorSet& bs : bloomSets_) D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &bs));
    D3_VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &giBlurSet_));

    // Reflective shadow map (fixed size) and its pass
    rsmFlux_ = ctx_->createImage(kRsmRes, kRsmRes, hdrFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                 VK_IMAGE_ASPECT_COLOR_BIT);
    rsmNormal_ = ctx_->createImage(kRsmRes, kRsmRes, VK_FORMAT_R8G8B8A8_UNORM,
                                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    rsmDepth_ = ctx_->createImage(kRsmRes, kRsmRes, VK_FORMAT_D16_UNORM,
                                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    rsmPass_ = makeRsmPass(dev, hdrFormat_, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D16_UNORM);
    rsmFb_ = makeFb(dev, rsmPass_, {rsmFlux_.view, rsmNormal_.view, rsmDepth_.view}, kRsmRes, kRsmRes);
    giPass_ = makePass(dev, hdrFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED, false);
    taaPass_ = makePass(dev, hdrFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED, false);
    reflPass_ = makePass(dev, hdrFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, depthFormat_,
                         VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, false);
    {
        VkCommandBuffer cmd = ctx_->beginOneShot();
        imageBarrier(cmd, rsmFlux_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        imageBarrier(cmd, rsmNormal_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        imageBarrier(cmd, rsmDepth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        ctx_->endOneShot(cmd);
    }

    createTextureArrays();
    createShadowMap(2048);
    createLampShadow(1024);
    updateMultiScatter(10.0f);
}

void Renderer::createTextureArrays() {
    VkDevice dev = ctx_->device;
    const std::vector<Texture>& tex = scene_->textures;
    uint32_t layers = std::max<uint32_t>(1, uint32_t(tex.size()));
    uint32_t size = tex.empty() ? 4 : kTextureSize;
    uint32_t mips = 1;
    while ((size >> mips) > 0) ++mips;
    const VkFormat fmts[2] = {VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM};
    for (int a = 0; a < 2; ++a) {
        VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = fmts[a];
        ici.extent = {size, size, 1};
        ici.mipLevels = mips;
        ici.arrayLayers = layers;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        D3_VK_CHECK(vmaCreateImage(ctx_->allocator, &ici, &aci, &texArr_[a], &texAlloc_[a], nullptr));
        VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vci.image = texArr_[a];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        vci.format = fmts[a];
        vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
        D3_VK_CHECK(vkCreateImageView(dev, &vci, nullptr, &texView_[a]));

        // Upload level 0 of every layer, then build the mip chain with blits.
        VkDeviceSize layerBytes = VkDeviceSize(size) * size * 4;
        Buffer staging = ctx_->createBuffer(layerBytes * layers, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
        for (uint32_t l = 0; l < layers; ++l) {
            uint32_t* dst = reinterpret_cast<uint32_t*>(static_cast<char*>(staging.mapped) + layerBytes * l);
            const std::vector<uint32_t>* src = nullptr;
            if (l < tex.size()) src = a == 0 ? &tex[l].albedoRough : &tex[l].normal;
            if (src && src->size() == size_t(size) * size) std::memcpy(dst, src->data(), layerBytes);
            else std::fill(dst, dst + size_t(size) * size, a == 0 ? 0xFFFFFFFFu : 0xFFFF8080u);
        }
        vmaFlushAllocation(ctx_->allocator, staging.alloc, 0, VK_WHOLE_SIZE);
        VkCommandBuffer cmd = ctx_->beginOneShot();
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = texArr_[a];
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, layers};
        region.imageExtent = {size, size, 1};
        vkCmdCopyBufferToImage(cmd, staging.buffer, texArr_[a], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        for (uint32_t m = 1; m < mips; ++m) {
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 1, 0, layers};
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            VkImageBlit blit{};
            int32_t s0 = int32_t(std::max(1u, size >> (m - 1))), s1 = int32_t(std::max(1u, size >> m));
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, layers};
            blit.srcOffsets[1] = {s0, s0, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, layers};
            blit.dstOffsets[1] = {s1, s1, 1};
            vkCmdBlitImage(cmd, texArr_[a], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, texArr_[a], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &blit, VK_FILTER_LINEAR);
        }
        // All levels but the last are TRANSFER_SRC now; the last is TRANSFER_DST.
        VkImageMemoryBarrier f[2] = {b, b};
        f[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips - 1, 0, layers};
        f[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        f[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mips - 1, 1, 0, layers};
        f[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        for (auto& x : f) {
            x.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            x.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
            x.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        }
        uint32_t nb = mips > 1 ? 2 : 1;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                             nb, mips > 1 ? f : &f[1]);
        ctx_->endOneShot(cmd);
        ctx_->destroyBuffer(staging);
    }
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.maxLod = float(mips);
    VkPhysicalDeviceFeatures pf;
    vkGetPhysicalDeviceFeatures(ctx_->physical, &pf);
    if (pf.samplerAnisotropy) {
        si.anisotropyEnable = VK_TRUE;
        si.maxAnisotropy = std::min(8.0f, ctx_->props.limits.maxSamplerAnisotropy);
    }
    D3_VK_CHECK(vkCreateSampler(dev, &si, nullptr, &texSampler_));
}

void Renderer::createShadowMap(int res) {
    VkDevice dev = ctx_->device;
    if (shadowFb_) vkDestroyFramebuffer(dev, shadowFb_, nullptr);
    if (shadow_.image) ctx_->destroyImage(shadow_);
    shadow_ = ctx_->createImage(uint32_t(res), uint32_t(res), VK_FORMAT_D16_UNORM,
                                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                VK_IMAGE_ASPECT_DEPTH_BIT);
    shadowFb_ = makeFb(dev, shadowPass_, {shadow_.view}, uint32_t(res), uint32_t(res));
    shadowRes_ = res;
    shadowKey_ = 0;
    // The shadow map starts in UNDEFINED layout; the global sets reference it as read-only.
    VkCommandBuffer cmd = ctx_->beginOneShot();
    imageBarrier(cmd, shadow_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    ctx_->endOneShot(cmd);
    if (globalSet_[0] && shadow_.view && lampShadow_.view) writeGlobalSets();
}

void Renderer::createLampShadow(int res) {
    VkDevice dev = ctx_->device;
    if (lampShadowFb_) vkDestroyFramebuffer(dev, lampShadowFb_, nullptr);
    if (lampShadow_.image) ctx_->destroyImage(lampShadow_);
    lampShadow_ = ctx_->createImage(uint32_t(res), uint32_t(res), VK_FORMAT_D16_UNORM,
                                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    lampShadowFb_ = makeFb(dev, shadowPass_, {lampShadow_.view}, uint32_t(res), uint32_t(res));
    lampShadowRes_ = res;
    VkCommandBuffer cmd = ctx_->beginOneShot();
    imageBarrier(cmd, lampShadow_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    ctx_->endOneShot(cmd);
    if (globalSet_[0] && shadow_.view && lampShadow_.view) writeGlobalSets();
}

void Renderer::updateMultiScatter(float aerosol) {
    atmo_.aerosol = aerosol;
    computeMultiScatterLUT(atmo_, *msLut_);
    // fp16, scaled by 1000 (values are ~1e-4..1e-1 per lux of sun) - shader undoes it.
    std::vector<uint16_t> px(MultiScatterLUT::kSizeH * MultiScatterLUT::kSizeMu * 4);
    for (int i = 0; i < MultiScatterLUT::kSizeH * MultiScatterLUT::kSizeMu; ++i) {
        px[i * 4 + 0] = toHalf(msLut_->data[i].x * 1000.0f);
        px[i * 4 + 1] = toHalf(msLut_->data[i].y * 1000.0f);
        px[i * 4 + 2] = toHalf(msLut_->data[i].z * 1000.0f);
        px[i * 4 + 3] = toHalf(1.0f);
    }
    vkDeviceWaitIdle(ctx_->device);
    ctx_->uploadImage(multiScatter_, px.data(), px.size() * sizeof(uint16_t), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    msAerosol_ = aerosol;
    skyKey_ = 0;
    cachedAerosol_ = -1;  // force sky lighting refresh
}

void Renderer::writeGlobalSets() {
    for (int f = 0; f < kFramesInFlight; ++f) {
        VkDescriptorBufferInfo ub{ubo_[f].buffer, 0, sizeof(FrameUBO)};
        VkDescriptorBufferInfo mb{materials_.buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo eb{exposure_.buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo sh{nearestClamp_, shadow_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo sl{linearClamp_, skyLut_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo ms{linearClamp_, multiScatter_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo ta{texSampler_, texView_[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo tn{texSampler_, texView_[1], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorBufferInfo pbi{pileBuf_[f].buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo lsi{nearestClamp_, lampShadow_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        VkDescriptorBufferInfo wbi{waterBuf_[f].buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet w[11]{};
        for (auto& x : w) {
            x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            x.dstSet = globalSet_[f];
            x.descriptorCount = 1;
        }
        w[0].dstBinding = 0; w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w[0].pBufferInfo = &ub;
        w[1].dstBinding = 1; w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[1].pImageInfo = &sh;
        w[2].dstBinding = 2; w[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[2].pImageInfo = &sl;
        w[3].dstBinding = 3; w[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[3].pBufferInfo = &mb;
        w[4].dstBinding = 4; w[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[4].pBufferInfo = &eb;
        w[5].dstBinding = 6; w[5].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[5].pImageInfo = &ms;
        w[6].dstBinding = 7; w[6].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[6].pImageInfo = &ta;
        w[7].dstBinding = 8; w[7].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[7].pImageInfo = &tn;
        w[8].dstBinding = 9; w[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[8].pBufferInfo = &pbi;
        w[9].dstBinding = 10; w[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[9].pImageInfo = &lsi;
        w[10].dstBinding = 5; w[10].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[10].pBufferInfo = &wbi;
        vkUpdateDescriptorSets(ctx_->device, 11, w, 0, nullptr);
    }
}

void Renderer::createPipelines() {
    VkDevice dev = ctx_->device;
    auto mod = [&](const uint32_t* code, size_t bytes) { return ctx_->shaderModule(code, bytes); };
    VkShaderModule meshVs = mod(mesh_vert, sizeof mesh_vert), shadowVs = mod(shadow_vert, sizeof shadow_vert),
                   fullVs = mod(fullscreen_vert, sizeof fullscreen_vert),
                   skyLutFs = mod(skylut_frag, sizeof skylut_frag), postFs = mod(post_frag, sizeof post_frag),
                   expCs = mod(exposure_comp, sizeof exposure_comp), aoFs = mod(ssao_frag, sizeof ssao_frag),
                   rsmVs = mod(rsm_vert, sizeof rsm_vert), rsmFs = mod(rsm_frag, sizeof rsm_frag),
                   giFs = mod(gi_frag, sizeof gi_frag), taaFs = mod(taa_frag, sizeof taa_frag),
                   strandVs = mod(strand_vert, sizeof strand_vert),
                   lampVs = mod(lampshadow_vert, sizeof lampshadow_vert), maskedFs = mod(masked_frag, sizeof masked_frag),
                   shadowMaskedVs = mod(shadowmasked_vert, sizeof shadowmasked_vert),
                   reflVs = mod(refl_vert, sizeof refl_vert), reflFs = mod(refl_frag, sizeof refl_frag),
                   giBlurFs = mod(giblur_frag, sizeof giblur_frag);

    PipeDesc d;
    d.layout = meshLayout_;
    // Shadow: depth only, forward Z (LESS), slope bias. No culling so thin walls cast.
    d.vs = shadowVs; d.fs = VK_NULL_HANDLE; d.pass = shadowPass_; d.meshInput = true; d.positionOnly = true;
    d.depthTest = true; d.depthWrite = true; d.depthOp = VK_COMPARE_OP_LESS_OR_EQUAL; d.cull = VK_CULL_MODE_NONE;
    d.depthBias = true; d.hasColor = false;
    shadowPipe_ = makePipeline(dev, d);
    d.vs = lampVs;
    lampShadowPipe_ = makePipeline(dev, d);
    // Alpha-masked geometry in shadow maps (sun and lamp share it, push flag selects)
    d.vs = shadowMaskedVs; d.fs = maskedFs; d.positionOnly = false;
    shadowMaskedPipe_ = makePipeline(dev, d);
    d.fs = VK_NULL_HANDLE; d.positionOnly = true;
    // Depth prepass (same vertex shader as the opaque pass, invariant position)
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = meshVs; d.fs = VK_NULL_HANDLE; d.pass = prepass_; d.meshInput = true;
    d.depthTest = true; d.depthWrite = true; d.hasColor = false;
    prepassPipe_ = makePipeline(dev, d);
    d.cull = VK_CULL_MODE_NONE;
    prepass2Pipe_ = makePipeline(dev, d);
    d.fs = maskedFs;
    prepassMaskedPipe_ = makePipeline(dev, d);
    d.fs = VK_NULL_HANDLE;
    // Sky LUT
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = fullVs; d.fs = skyLutFs; d.pass = skyLutPass_; d.cull = VK_CULL_MODE_NONE;
    skyLutPipe_ = makePipeline(dev, d);
    // SSAO (half resolution)
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = fullVs; d.fs = aoFs; d.pass = aoPass_; d.cull = VK_CULL_MODE_NONE;
    aoPipe_ = makePipeline(dev, d);
    // Pile strands: procedural vertices (no vertex input), both faces
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = strandVs; d.fs = VK_NULL_HANDLE; d.pass = prepass_; d.cull = VK_CULL_MODE_NONE;
    d.depthTest = true; d.depthWrite = true; d.hasColor = false;
    strandPrepassPipe_ = makePipeline(dev, d);
    // Planar reflection: mirrored camera, reverse-Z, both faces (mirroring flips winding)
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = reflVs; d.fs = reflFs; d.pass = reflPass_; d.meshInput = true;
    d.depthTest = true; d.depthWrite = true; d.depthOp = VK_COMPARE_OP_GREATER_OR_EQUAL; d.cull = VK_CULL_MODE_NONE;
    reflPipe_ = makePipeline(dev, d);
    const VkShaderModule reflFluxFs = mod(refl_flux_frag, sizeof refl_flux_frag);
    d.fs = reflFluxFs;
    reflFluxPipe_ = makePipeline(dev, d);
    // RSM: forward Z like the shadow map, two colour targets
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = rsmVs; d.fs = rsmFs; d.pass = rsmPass_; d.meshInput = true;
    d.depthTest = true; d.depthWrite = true; d.depthOp = VK_COMPARE_OP_LESS_OR_EQUAL; d.cull = VK_CULL_MODE_NONE;
    d.colorCount = 2;
    rsmPipe_ = makePipeline(dev, d);
    // One-bounce gather (half resolution)
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = fullVs; d.fs = giFs; d.pass = giPass_; d.cull = VK_CULL_MODE_NONE;
    giPipe_ = makePipeline(dev, d);
    d.layout = postLayout_; d.fs = giBlurFs;
    giBlurPipe_ = makePipeline(dev, d);
    // TAA resolve
    d = PipeDesc{};
    d.layout = taaPipeLayout_; d.vs = fullVs; d.fs = taaFs; d.pass = taaPass_; d.cull = VK_CULL_MODE_NONE;
    taaPipe_ = makePipeline(dev, d);
    if (ctx_->float16) {
        const VkShaderModule taaHalfFs = mod(taa_half_frag, sizeof taa_half_frag);
        d.fs = taaHalfFs;
        taaHalfPipe_ = makePipeline(dev, d);
        vkDestroyShaderModule(dev, taaHalfFs, nullptr);
    }
    // Post
    d = PipeDesc{};
    d.layout = postLayout_; d.vs = fullVs; d.fs = postFs; d.pass = finalPass_; d.cull = VK_CULL_MODE_NONE;
    postPipe_ = makePipeline(dev, d);
    // Exposure compute
    VkComputePipelineCreateInfo cci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = expCs;
    cci.stage.pName = "main";
    cci.layout = postLayout_;
    D3_VK_CHECK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cci, nullptr, &exposurePipe_));

    for (VkShaderModule m : {meshVs, shadowVs, fullVs, skyLutFs, postFs, expCs, aoFs, rsmVs, rsmFs, giFs, taaFs, strandVs, lampVs, maskedFs, shadowMaskedVs, reflVs, reflFs, reflFluxFs, giBlurFs})
        vkDestroyShaderModule(dev, m, nullptr);
    writeGlobalSets();
}

// Passes and pipelines that draw into the lit frame, for the format it has now.
void Renderer::createScenePipelines() {
    VkDevice dev = ctx_->device;
    mainPass_ = makeMainPass(dev, sceneFormat_, depthFormat_, false, ctx_->storeOpNone);
    transPass_ = makeMainPass(dev, sceneFormat_, depthFormat_, true, ctx_->storeOpNone);
    bloomDownPass_ = makePass(dev, sceneFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_UNDEFINED,
                              VK_IMAGE_LAYOUT_UNDEFINED, false);
    bloomUpPass_ = makePass(dev, sceneFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_FORMAT_UNDEFINED,
                            VK_IMAGE_LAYOUT_UNDEFINED, false, true);
    auto mod = [&](const uint32_t* code, size_t bytes) { return ctx_->shaderModule(code, bytes); };
    VkShaderModule meshVs = mod(mesh_vert, sizeof mesh_vert), opaqueFs = mod(opaque_frag, sizeof opaque_frag),
                   glassFs = mod(glass_frag, sizeof glass_frag), fullVs = mod(fullscreen_vert, sizeof fullscreen_vert),
                   skyFs = mod(sky_frag, sizeof sky_frag), strandVs = mod(strand_vert, sizeof strand_vert),
                   strandFs = mod(strand_frag, sizeof strand_frag), waterVs = mod(water_vert, sizeof water_vert),
                   waterFs = mod(water_frag, sizeof water_frag), dropVs = mod(drop_vert, sizeof drop_vert),
                   dropFs = mod(drop_frag, sizeof drop_frag), farFs = mod(glass_far_frag, sizeof glass_far_frag),
                   bloomDownFs = mod(bloomdown_frag, sizeof bloomdown_frag), bloomUpFs = mod(bloomup_frag, sizeof bloomup_frag);
    PipeDesc d;
    // Opaque: depth already known, shade only the visible surface
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = meshVs; d.fs = opaqueFs; d.pass = mainPass_; d.meshInput = true;
    d.depthTest = true; d.depthWrite = false; d.depthOp = VK_COMPARE_OP_EQUAL;
    opaquePipe_ = makePipeline(dev, d);
    d.cull = VK_CULL_MODE_NONE;
    opaque2Pipe_ = makePipeline(dev, d);
    VkShaderModule opaqueFluxFs = ctx_->shaderModule(opaque_flux_frag, sizeof opaque_flux_frag), strandFluxFs = ctx_->shaderModule(strand_flux_frag, sizeof strand_flux_frag);
    d.fs = opaqueFluxFs;
    opaque2FluxPipe_ = makePipeline(dev, d);
    d.cull = VK_CULL_MODE_BACK_BIT;
    opaqueFluxPipe_ = makePipeline(dev, d);
    d.cull = VK_CULL_MODE_BACK_BIT;
    d.depthOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    // Glass: both faces, blended, no depth write
    d.fs = glassFs; d.depthWrite = false; d.cull = VK_CULL_MODE_NONE; d.blend = 1;
    glassPipe_ = makePipeline(dev, d);
    d.cull = VK_CULL_MODE_BACK_BIT;
    glassOuterPipe_ = makePipeline(dev, d);
    // Water: refracts the copied scene itself, so no blending; both faces (seen from below too)
    d.vs = waterVs; d.fs = waterFs; d.blend = 0; d.cull = VK_CULL_MODE_NONE;
    waterPipe_ = makePipeline(dev, d);
    const VkShaderModule waterCubeFs = mod(water_cube_frag, sizeof water_cube_frag);
    d.fs = waterCubeFs; d.layout = glassPipeLayout_;
    waterCubePipe_ = makePipeline(dev, d);
    vkDestroyShaderModule(dev, waterCubeFs, nullptr);
    d.layout = meshLayout_;
    d.vs = dropVs; d.fs = dropFs; d.cull = VK_CULL_MODE_BACK_BIT;
    dropPipe_ = makePipeline(dev, d);
    // Sky: fullscreen at depth 0 where nothing was drawn
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = fullVs; d.fs = skyFs; d.pass = mainPass_; d.cull = VK_CULL_MODE_NONE;
    d.depthTest = true; d.depthWrite = false; d.depthOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    skyPipe_ = makePipeline(dev, d);
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = strandVs; d.fs = strandFs; d.pass = mainPass_; d.cull = VK_CULL_MODE_NONE;
    d.depthTest = true; d.depthWrite = false; d.depthOp = VK_COMPARE_OP_EQUAL;
    strandPipe_ = makePipeline(dev, d);
    d.fs = strandFluxFs;
    strandFluxPipe_ = makePipeline(dev, d);
    // Bloom
    d = PipeDesc{};
    d.layout = postLayout_; d.vs = fullVs; d.fs = bloomDownFs; d.pass = bloomDownPass_; d.cull = VK_CULL_MODE_NONE;
    bloomDownPipe_ = makePipeline(dev, d);
    d.fs = bloomUpFs; d.pass = bloomUpPass_; d.blend = 2;
    bloomUpPipe_ = makePipeline(dev, d);
    if (ctx_->float16) {
        const VkShaderModule downFs = mod(bloomdown_half_frag, sizeof bloomdown_half_frag), upFs = mod(bloomup_half_frag, sizeof bloomup_half_frag);
        d.fs = upFs;
        bloomUpHalfPipe_ = makePipeline(dev, d);
        d.fs = downFs; d.pass = bloomDownPass_; d.blend = 0;
        bloomDownHalfPipe_ = makePipeline(dev, d);
        vkDestroyShaderModule(dev, downFs, nullptr);
        vkDestroyShaderModule(dev, upFs, nullptr);
    }
    // Glass behind the nearest glass, below ultra
    d = PipeDesc{};
    d.layout = glassPipeLayout_; d.vs = meshVs; d.fs = farFs; d.pass = mainPass_; d.meshInput = true;
    d.depthTest = true; d.depthWrite = false; d.blend = 1;
    glassFarPipe_ = makePipeline(dev, d);
    for (VkShaderModule m : {meshVs, opaqueFs, glassFs, fullVs, skyFs, strandVs, strandFs, waterVs, waterFs, dropVs, dropFs, farFs, bloomDownFs, bloomUpFs, opaqueFluxFs, strandFluxFs})
        vkDestroyShaderModule(dev, m, nullptr);
}

bool Renderer::halfAvailable() const { return ctx_ && ctx_->float16; }

// Bits of the key: 0-7 the switches 1-8 of lighting.glsl, 8 Flux, 9 compact frame format, 10 16 bit arithmetic (not with Flux).
Renderer::OpaqueSet Renderer::makeOpaque(uint32_t key, VkRenderPass pass) const {
    int32_t values[8];
    VkSpecializationMapEntry entries[8];
    for (uint32_t i = 0; i < 8; ++i) {
        values[i] = int32_t(key >> i & 1u);
        entries[i] = {i + 1, i * uint32_t(sizeof(int32_t)), sizeof(int32_t)};
    }
    const VkSpecializationInfo si{8, entries, sizeof values, values};
    VkShaderModule vs = ctx_->shaderModule(mesh_vert, sizeof mesh_vert),
                   fs = key >> 8 & 1u    ? ctx_->shaderModule(opaque_flux_frag, sizeof opaque_flux_frag)
                        : key >> 10 & 1u ? ctx_->shaderModule(opaque_half_frag, sizeof opaque_half_frag)
                                         : ctx_->shaderModule(opaque_frag, sizeof opaque_frag);
    PipeDesc d;
    d.layout = meshLayout_; d.vs = vs; d.fs = fs; d.pass = pass; d.meshInput = true; d.spec = &si;
    d.depthTest = true; d.depthWrite = false; d.depthOp = VK_COMPARE_OP_EQUAL;
    OpaqueSet out;
    out.key = key;
    out.pipe[0] = makePipeline(ctx_->device, d);
    d.cull = VK_CULL_MODE_NONE;
    out.pipe[1] = makePipeline(ctx_->device, d);
    vkDestroyShaderModule(ctx_->device, vs, nullptr);
    vkDestroyShaderModule(ctx_->device, fs, nullptr);
    return out;
}

const VkPipeline* Renderer::opaqueFor(uint32_t key) {
    for (int tries = 0; tries < 3; ++tries) {
        if (opaqueComing_.valid() && (waitForPipelines_ || opaqueComing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready))
            opaqueSets_.push_back(opaqueComing_.get());
        for (const OpaqueSet& s : opaqueSets_)
            if (s.key == key) return s.pipe;
        if (opaqueComing_.valid()) return nullptr;
        opaqueComing_ = std::async(std::launch::async, [this, key, pass = mainPass_] { return makeOpaque(key, pass); });
    }
    return nullptr;
}

void Renderer::swapScenePipelines() {
    VkRenderPass* passes[] = {&mainPass_, &transPass_, &bloomDownPass_, &bloomUpPass_};
    VkPipeline* pipes[] = {&opaquePipe_, &opaque2Pipe_, &opaqueFluxPipe_, &opaque2FluxPipe_, &glassPipe_, &glassOuterPipe_, &waterPipe_, &waterCubePipe_, &dropPipe_, &skyPipe_,
                           &strandPipe_, &strandFluxPipe_, &bloomDownPipe_, &bloomUpPipe_, &bloomDownHalfPipe_, &bloomUpHalfPipe_, &glassFarPipe_, &glassRefractPipe_[1], &glassRefractPipe_[2], &glassRefractPipe_[3]};
    static_assert(sizeof passes / sizeof passes[0] == sizeof otherPasses_ / sizeof otherPasses_[0]);
    static_assert(sizeof pipes / sizeof pipes[0] == sizeof otherPipes_ / sizeof otherPipes_[0]);
    for (size_t i = 0; i < sizeof passes / sizeof passes[0]; ++i) std::swap(*passes[i], otherPasses_[i]);
    for (size_t i = 0; i < sizeof pipes / sizeof pipes[0]; ++i) std::swap(*pipes[i], otherPipes_[i]);
}

void Renderer::resize(uint32_t width, uint32_t height, float renderScale, bool aoFullRes) {
    uint32_t rw = std::max(1u, uint32_t(width * clampf(renderScale, 0.25f, 1.0f) + 0.5f));
    uint32_t rh = std::max(1u, uint32_t(height * clampf(renderScale, 0.25f, 1.0f) + 0.5f));
    if (width == logicalW_ && height == logicalH_ && rw == renderW_ && rh == renderH_ && aoFullRes == aoFull_) return;
    aoFull_ = aoFullRes;
    logicalW_ = width;
    logicalH_ = height;
    renderW_ = rw;
    renderH_ = rh;
    sizeDirty_ = true;  // the images follow in record(), which knows their format
}

void Renderer::createSizeDependent() {
    VkDevice dev = ctx_->device;
    hdr_ = ctx_->createImage(renderW_, renderH_, sceneFormat_,
                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                 (hdrStorage_ ? VK_IMAGE_USAGE_STORAGE_BIT : 0),
                             VK_IMAGE_ASPECT_COLOR_BIT);
    if (rtReady_) {
        rtShadow_ = ctx_->createImage(renderW_, renderH_, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                      VK_IMAGE_ASPECT_COLOR_BIT);
        VkCommandBuffer cmd = ctx_->beginOneShot();
        imageBarrier(cmd, rtShadow_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        ctx_->endOneShot(cmd);
    }
    classifyGlass();
    ImageDesc scd;
    scd.width = renderW_;
    scd.height = renderH_;
    scd.format = sceneFormat_;
    scd.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (glassRough_)
        while (scd.mips < 8 && (std::max(renderW_, renderH_) >> scd.mips) > 0) ++scd.mips;
    sceneColor_ = ctx_->createImage(scd);
    depth_ = ctx_->createImage(renderW_, renderH_, depthFormat_,
                               VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                   (depthCapture_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0),
                               VK_IMAGE_ASPECT_DEPTH_BIT);
    aoW_ = std::max(1u, aoFull_ ? renderW_ : renderW_ / 2);
    aoH_ = std::max(1u, aoFull_ ? renderH_ : renderH_ / 2);
    ao_ = ctx_->createImage(aoW_, aoH_, kAoFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT);
    mainFb_ = makeFb(dev, mainPass_, {hdr_.view, depth_.view}, renderW_, renderH_);
    prepassFb_ = makeFb(dev, prepass_, {depth_.view}, renderW_, renderH_);
    aoFb_ = makeFb(dev, aoPass_, {ao_.view}, aoW_, aoH_);
    giW_ = std::max(1u, renderW_ / 4);
    giH_ = std::max(1u, renderH_ / 4);
    gi_ = ctx_->createImage(giW_, giH_, hdrFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT);
    giFb_ = makeFb(dev, giPass_, {gi_.view}, giW_, giH_);
    giRaw_ = ctx_->createImage(giW_, giH_, hdrFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                               VK_IMAGE_ASPECT_COLOR_BIT);
    giRawFb_ = makeFb(dev, giPass_, {giRaw_.view}, giW_, giH_);
    reflW_ = std::max(1u, renderW_ / 2);
    reflH_ = std::max(1u, renderH_ / 2);
    refl_ = ctx_->createImage(reflW_, reflH_, hdrFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                              VK_IMAGE_ASPECT_COLOR_BIT);
    reflDepth_ = ctx_->createImage(reflW_, reflH_, depthFormat_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    reflFb_ = makeFb(dev, reflPass_, {refl_.view, reflDepth_.view}, reflW_, reflH_);
    for (int i = 0; i < 2; ++i) {
        taa_[i] = ctx_->createImage(renderW_, renderH_, hdrFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                    VK_IMAGE_ASPECT_COLOR_BIT);
        taaFb_[i] = makeFb(dev, taaPass_, {taa_[i].view}, renderW_, renderH_);
    }
    for (int i = 0; i < kBloomLevels; ++i) {
        bloomW_[i] = std::max(1u, renderW_ >> (i + 1));
        bloomH_[i] = std::max(1u, renderH_ >> (i + 1));
        bloom_[i] = ctx_->createImage(bloomW_[i], bloomH_[i], sceneFormat_,
                                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        bloomFb_[i] = makeFb(dev, bloomDownPass_, {bloom_[i].view}, bloomW_[i], bloomH_[i]);
    }
    {
        // Everything sampled starts readable (first frame, disabled features).
        VkCommandBuffer cmd = ctx_->beginOneShot();
        for (Image* im : {&sceneColor_, &ao_, &gi_, &giRaw_, &taa_[0], &taa_[1], &hdr_, &refl_, &bloom_[0], &bloom_[1], &bloom_[2], &bloom_[3], &bloom_[4]})
            imageBarrier(cmd, im->image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        ctx_->endOneShot(cmd);
    }
    historyValid_ = false;
    giZeroed_ = false;
    aoOnes_ = false;
    {
        VkDescriptorImageInfo di[6] = {{nearestClamp_, depth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
                                       {linearClamp_, ao_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                       {linearClamp_, gi_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                       {nearestClamp_, rsmFlux_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                       {nearestClamp_, rsmNormal_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                       {nearestClamp_, rsmDepth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}};
        for (int k = 0; k < 2; ++k) {
            VkDescriptorImageInfo prev{linearClamp_, taa_[k].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo rfl{linearClamp_, refl_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo rts = rtShadow_.view ? VkDescriptorImageInfo{nearestClamp_, rtShadow_.view, VK_IMAGE_LAYOUT_GENERAL}
                                                       : VkDescriptorImageInfo{nearestClamp_, ao_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet sw[9]{};
            for (int i = 0; i < 9; ++i) {
                sw[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                sw[i].dstSet = k ? screenSetB_ : screenSet_;
                sw[i].dstBinding = uint32_t(i);
                sw[i].descriptorCount = 1;
                sw[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                sw[i].pImageInfo = i < 6 ? &di[i] : (i == 6 ? &prev : (i == 7 ? &rfl : &rts));
            }
            vkUpdateDescriptorSets(dev, 9, sw, 0, nullptr);
        }
        writeFluxSets();
        // TAA sets: write into taa_[i], history taa_[1-i]; post set i reads taa_[i].
        for (int i = 0; i < 2; ++i) {
            VkDescriptorImageInfo ti[3] = {{linearClamp_, hdr_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                           {linearClamp_, taa_[1 - i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                           {nearestClamp_, depth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}};
            VkWriteDescriptorSet tw[4]{};
            for (int k = 0; k < 3; ++k) {
                tw[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                tw[k].dstSet = taaSets_[i];
                tw[k].dstBinding = uint32_t(k);
                tw[k].descriptorCount = 1;
                tw[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                tw[k].pImageInfo = &ti[k];
            }
            VkDescriptorImageInfo pi{linearClamp_, taa_[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            tw[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            tw[3].dstSet = postSets_[i];
            tw[3].dstBinding = 0;
            tw[3].descriptorCount = 1;
            tw[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            tw[3].pImageInfo = &pi;
            vkUpdateDescriptorSets(dev, 4, tw, 0, nullptr);
        }
    }
    VkDescriptorImageInfo hi{linearClamp_, hdr_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    {
        VkDescriptorImageInfo sci{trilinearClamp_, sceneColor_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        w.dstBinding = 11;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &sci;
        for (VkDescriptorSet gs : globalSet_) {
            w.dstSet = gs;
            vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
        }
    }
    w.dstSet = hdrSet_;
    w.dstBinding = 0;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &hi;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    // Bloom: binding 1 of every set the tonemapper uses; each level readable for the next pass.
    VkDescriptorImageInfo b0{linearClamp_, bloom_[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    for (VkDescriptorSet set : {hdrSet_, postSets_[0], postSets_[1]}) {
        w.dstSet = set;
        w.dstBinding = 1;
        w.pImageInfo = &b0;
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    }
    for (int i = 0; i < kBloomLevels; ++i) {
        VkDescriptorImageInfo bi{linearClamp_, bloom_[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        w.dstSet = bloomSets_[i];
        w.dstBinding = 0;
        w.pImageInfo = &bi;
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
        w.dstBinding = 1;
        w.pImageInfo = &b0;  // unused by the bloom shaders; keeps every binding valid
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    }
    VkDescriptorImageInfo gri{linearClamp_, giRaw_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    w.dstSet = giBlurSet_;
    w.dstBinding = 0;
    w.pImageInfo = &gri;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    w.dstBinding = 1;
    w.pImageInfo = &b0;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    if (rtReady_) writeRtSizeSets();
}

void Renderer::destroySizeDependent() {
    VkDevice dev = ctx_->device;
    destroyGlassTargets();
    for (VkFramebuffer* fb : {&mainFb_, &prepassFb_, &aoFb_, &giFb_, &taaFb_[0], &taaFb_[1], &reflFb_, &giRawFb_, &bloomFb_[0], &bloomFb_[1],
                              &bloomFb_[2], &bloomFb_[3], &bloomFb_[4]}) {
        if (*fb) vkDestroyFramebuffer(dev, *fb, nullptr);
        *fb = VK_NULL_HANDLE;
    }
    ctx_->destroyImage(hdr_);
    ctx_->destroyImage(sceneColor_);
    ctx_->destroyImage(depth_);
    ctx_->destroyImage(ao_);
    ctx_->destroyImage(gi_);
    ctx_->destroyImage(giRaw_);
    ctx_->destroyImage(taa_[0]);
    ctx_->destroyImage(taa_[1]);
    ctx_->destroyImage(refl_);
    ctx_->destroyImage(reflDepth_);
    for (Image& im : bloom_) ctx_->destroyImage(im);
    ctx_->destroyImage(rtShadow_);
}

void Renderer::setOutputs(const std::vector<VkImageView>& views, uint32_t physW, uint32_t physH, int transform, int hidden) {
    VkDevice dev = ctx_->device;
    vkDeviceWaitIdle(dev);
    for (VkFramebuffer fb : finalFbs_) vkDestroyFramebuffer(dev, fb, nullptr);
    finalFbs_.clear();
    for (VkImageView v : views) finalFbs_.push_back(makeFb(dev, finalPass_, {v}, physW, physH));
    physW_ = physW;
    physH_ = physH;
    transform_ = transform;
    hiddenOutput_ = hidden;
}

void Renderer::updateSkyLighting(vec3 sunDir) {
    // Recompute only when the sun moved noticeably or the air changed.
    if (dot(sunDir, cachedSun_) > 0.999999f && cachedAerosol_ == atmo_.aerosol) return;
    cachedSun_ = sunDir;
    cachedAerosol_ = atmo_.aerosol;
    const float h = 10.0f;
    sunGround_ = sunIlluminanceGround(atmo_, h, sunDir);
    // Exterior irradiance on the six axis directions (ambient cube) from sky + ground.
    const int nT = 8, nP = 16;
    vec3 Eaxis[6];
    const vec3 axes[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (auto& e : Eaxis) e = vec3(0.0f);
    // Sample the full sphere once, accumulate into all six.
    for (int i = 0; i < nT * 2; ++i) {
        float th = (i + 0.5f) / (nT * 2) * kPi;
        for (int j = 0; j < nP; ++j) {
            float ph = (j + 0.5f) / nP * 2 * kPi;
            vec3 d(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            vec3 L = skyRadiance(atmo_, h, d, sunDir, 12, 6, msLut_);
            float dw = std::sin(th) * (kPi / (nT * 2)) * (2 * kPi / nP);
            for (int a = 0; a < 6; ++a) Eaxis[a] += L * (std::fmax(0.0f, dot(d, axes[a])) * dw);
        }
    }
    for (int a = 0; a < 6; ++a) ambientCube_[a] = vec4(Eaxis[a], 0.0f);
    // Window: mean radiance through the opening seen from the room centre, and the
    // illuminance on the window plane (for the split-flux interreflection estimate).
    const RoomInfo& r = scene_->room;
    vec3 c = (r.interiorMin + r.interiorMax) * 0.5f;
    vec3 sum(0.0f);
    int cnt = 0;
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 6; ++j) {
            vec3 p(lerpf(r.windowMin.x, r.windowMax.x, (i + 0.5f) / 6), lerpf(r.windowMin.y, r.windowMax.y, (j + 0.5f) / 6),
                   r.windowMin.z);
            vec3 d = normalize(p - c);
            sum += skyRadiance(atmo_, h, d, sunDir, 12, 6, msLut_);
            ++cnt;
        }
    windowRadiance_ = sum / float(cnt);
    skyVerticalRgb_ = Eaxis[4];  // facing +Z, the window's outward normal
    skyVerticalOnWindow_ = luminance(skyVerticalRgb_);
    // The same sky in three colours for the volume of indirect light: zenith, horizon, ground, in between by the
    // height of the direction. Scaled so that the window wall gets exactly the light computed above.
    skyGround_ = Eaxis[3] / kPi;
    skyZenith_ = skyRadiance(atmo_, h, vec3(0, 1, 0), sunDir, 12, 6, msLut_);
    skyHorizon_ = vec3(0.0f);
    for (int j = 0; j < 8; ++j) {
        const float ph = (j + 0.5f) / 8 * 2 * kPi;
        skyHorizon_ += skyRadiance(atmo_, h, normalize(vec3(std::cos(ph), 0.05f, std::sin(ph))), sunDir, 12, 6, msLut_) * 0.125f;
    }
    for (int k = 0; k < 3; ++k) {
        const float have = kPi / 2 * skyHorizon_[k] + 2.0f / 3 * (skyZenith_[k] - skyHorizon_[k]);
        const float f = std::fmax(0.0f, skyVerticalRgb_[k] - kPi / 2 * skyGround_[k]) / std::fmax(have, 1e-9f);
        skyZenith_[k] *= f;
        skyHorizon_[k] *= f;
    }
}

float Renderer::lastEV100() const { return stats_.ev100; }

void Renderer::record(VkCommandBuffer cmd, uint32_t frameSlot, uint32_t outputIndex, const Camera& cam,
                      const RenderSettings& s, float dt, const std::function<void(VkCommandBuffer)>& ui) {
    const RoomInfo& room = scene_->room;
    // Before anything is recorded: these wait for the GPU and make new targets.
    if (sceneDirty_) rebuildScene();
    classifyGlass();
    // Only the ray traced pass writes the lit frame as a storage image. Without that use the driver may keep it compressed.
    const bool rays = rtReady_ && chooseRtBackend(s) != 0;
    const VkFormat want = s.compactFrame && compactOk_ && (compactMips_ || !glassRough_) && !rays ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : hdrFormat_;
    const bool firstFrosted = glassRough_ && sceneColor_.mips == 1 && std::max(renderW_, renderH_) > 1;
    if (sizeDirty_ || want != sceneFormat_ || rays != hdrStorage_ || firstFrosted) {
        vkDeviceWaitIdle(ctx_->device);
        destroySizeDependent();
        hdrStorage_ = rays;
        if (want != sceneFormat_) swapScenePipelines();  // those of the other format are kept: the choice may come back
        sceneFormat_ = want;
        if (!mainPass_) createScenePipelines();
        createSizeDependent();
        sizeDirty_ = false;
    }
    if (s.shadowResolution != shadowRes_) {
        vkDeviceWaitIdle(ctx_->device);
        createShadowMap(s.shadowResolution);
    }
    if (s.aerosol != msAerosol_) updateMultiScatter(s.aerosol);
    if (s.lampShadowResolution != lampShadowRes_) {
        vkDeviceWaitIdle(ctx_->device);
        createLampShadow(s.lampShadowResolution);
    }

    // ---- CPU: sun, sky lighting, room light balance ----
    // Sun in world compass frame (+X east, +Z south), rotated into room space where +Z
    // is the direction the window faces: angle = facing - 180 deg.
    vec3 sunWorld = sunDirection(s.latitude, s.dayOfYear, float(s.timeOfDayHours));
    vec3 sunDir = normalize(transformPoint(rotateY((s.windowFacingDeg - 180.0f) * kDegToRad), sunWorld));
    updateSkyLighting(sunDir);
    float sunElev = std::asin(sunDir.y) / kDegToRad;
    const bool fluxOn = s.flux && volume_ != nullptr;
    bool lampOn = s.lampMode == 1 || (s.lampMode == 0 && sunElev < 3.0f);

    // Glass transmittance for the sun through the window (normal +Z) and diffuse light.
    float cosWin = std::fmax(0.0f, dot(sunDir, room.windowOutward));
    float Tsun = slabTransmittance(cosWin, 1.52f) * 0.97f;
    float Tdiff = 0.80f;
    // Split-flux interreflection (CIBSE / Hopkinson): E = Phi * rho / (A * (1 - rho)).
    vec3 ext = room.interiorMax - room.interiorMin;
    float area = 2.0f * (ext.x * ext.y + ext.x * ext.z + ext.y * ext.z);
    float winArea = (room.windowMax.x - room.windowMin.x) * (room.windowMax.y - room.windowMin.y);
    vec3 phiSun = sunGround_ * (cosWin * Tsun * winArea) * (sunDir.y > 0 ? 1.0f : 0.0f);
    vec3 phiSky = skyVerticalRgb_ * (Tdiff * winArea);
    vec3 lampRgb = room.lampColor / luminance(room.lampColor);
    vec3 phiLamp = lampOn ? lampRgb * room.lampLumens : vec3(0.0f);
    float rho = room.averageReflectance;
    // With the RSM gather the sun's first bounce is explicit (and local); the uniform
    // term then carries only its higher orders: multiply that flux by rho once more.
    if (s.gi && !fluxOn) phiSun *= rho;
    vec3 indirect = (phiSun + phiSky + phiLamp) * (rho / (area * (1 - rho)));

    // Volume of indirect light: told what shines, then asked for the mean at the camera, which stands in for the
    // uniform estimate where a shader has no room for the volume (water, thin panes) or lies outside it.
    stats_.fluxActive = fluxOn;
    if (fluxOn) {
        const auto t0 = std::chrono::steady_clock::now();
        IndirectLights l;
        l.camera = cam.pos;
        l.toSun = sunDir;
        l.sunLux = sunDir.y > -0.01f ? sunGround_ : vec3(0.0f);
        l.skyZenith = skyZenith_; l.skyHorizon = skyHorizon_; l.skyGround = skyGround_;
        l.lampOn = lampOn;
        l.lampPos = room.lampPos - vec3(0.0f, room.lampDisk ? 0.05f : 0.0f, 0.0f);
        l.lampCandela = lampRgb * (room.lampLumens / (room.lampDisk ? kPi : 4 * kPi));
        l.lampDisk = room.lampDisk;
        volume_->update(l);
        indirect = volume_->meanAt(cam.pos);
        uploadFlux(cmd, frameSlot);
        stats_.fluxCpuMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }

    // Lamp material emission: luminance of a diffusing sphere = Phi / (4 pi^2 r^2).
    {
        MaterialGPU g = scene_->materials[room.lampMaterial].gpu();
        float Lsurf = room.lampLumens / (4 * kPi * kPi * room.lampRadius * room.lampRadius);
        g.emission = vec4(lampOn ? lampRgb * Lsurf : vec3(0.02f), 0.0f);
        std::memcpy(static_cast<char*>(materials_.mapped) + room.lampMaterial * sizeof(MaterialGPU), &g, sizeof g);
    }

    // ---- Matrices ----
    float aspect = float(renderW_) / float(renderH_);
    mat4 view = lookDir(cam.pos, cam.forward(), cam.up);
    mat4 proj = perspectiveRevZ(cam.fovY, aspect, 0.03f);
    mat4 vpUnjittered = proj * view;
    float jx = 0.0f, jy = 0.0f;
    if (s.taa) {
        uint32_t k = (frameIndex_ % 8u) + 1u;
        jx = halton(k, 2) - 0.5f;
        jy = halton(k, 3) - 0.5f;
        proj.at(0, 2) -= 2.0f * jx / float(renderW_);
        proj.at(1, 2) -= 2.0f * jy / float(renderH_);
    }
    mat4 vp = proj * view;
    bool reset = !historyValid_ || !s.taa;

    float R = scene_->shadowRadius;
    vec3 up = std::fabs(sunDir.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    float depthRange = 4.0f * R;
    mat4 sview = lookDir(scene_->shadowCenter + sunDir * (2.0f * R), -sunDir, up);
    mat4 sproj = orthoVk(-R, R, -R, R, 0.0f, depthRange);
    mat4 svp = sproj * sview;
    float texel = 2.0f * R / float(shadowRes_);

    // Ray tracing this frame? Otherwise everything below is the plain raster frame.
    int rtBackend = chooseRtBackend(s);
    // The structures belong to the draws they were made for (moving is fine): after a change, raster until sceneChanged().
    if (rtBackend != 0) {
        bool same = rtDraws_.size() == scene_->draws.size();
        for (size_t i = 0; same && i < rtDraws_.size(); ++i) same = sameThing(rtDraws_[i], scene_->draws[i]);
        if (!same) {
            if (!rtCapacityLogged_) logf("RT: the draws of the scene changed; rendering raster until Renderer::sceneChanged() is called");
            rtCapacityLogged_ = true;
            rtBackend = 0;
        }
    }
    const bool rtOn = rtBackend != 0;
    const bool rtShadowOn = rtOn && s.rtShadows && sunDir.y > -0.02f;
    const bool hasWaterBody = waterIndexCount_ > 0;
    rtActiveBackend_ = rtBackend;
    stats_.rtActive = rtOn;

    // Screen box of everything transmissive (the RT glass/water pass covers only that).
    uint32_t rtX0 = 0, rtY0 = 0, rtX1 = 0, rtY1 = 0;
    if (rtOn) {
        const mat4 vpJ = proj * view;
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        bool full = false;
        auto addBox = [&](const mat4& m, vec3 mn, vec3 mx) {
            if (mx.x < mn.x) return;
            for (int k = 0; k < 8; ++k) {
                vec3 p((k & 1) ? mx.x : mn.x, (k & 2) ? mx.y : mn.y, (k & 4) ? mx.z : mn.z);
                vec4 c = vpJ * (m * vec4(p, 1.0f));
                if (c.w <= 1e-3f) { full = true; return; }
                float sx = (c.x / c.w * 0.5f + 0.5f) * float(renderW_), sy = (c.y / c.w * 0.5f + 0.5f) * float(renderH_);
                x0 = std::fmin(x0, sx); x1 = std::fmax(x1, sx);
                y0 = std::fmin(y0, sy); y1 = std::fmax(y1, sy);
            }
        };
        for (size_t i = 0; i < scene_->draws.size() && i < rtBounds_.size(); ++i)
            addBox(scene_->draws[i].model, rtBounds_[i].first, rtBounds_[i].second);
        if (hasWaterBody && waterBlas_.as) {
            const WaterBody& wb = scene_->waters[0];
            float hmax = 0.0f;
            for (float h : waterDepth_) hmax = std::fmax(hmax, h);
            addBox(wb.placement, vec3(-wb.sizeX * 0.5f, 0.0f, -wb.sizeZ * 0.5f), vec3(wb.sizeX * 0.5f, hmax + 0.01f, wb.sizeZ * 0.5f));
        }
        if (full) { x0 = 0; y0 = 0; x1 = float(renderW_); y1 = float(renderH_); }
        rtX0 = uint32_t(clampf(std::floor(x0) - 2.0f, 0.0f, float(renderW_)));
        rtY0 = uint32_t(clampf(std::floor(y0) - 2.0f, 0.0f, float(renderH_)));
        rtX1 = uint32_t(clampf(std::ceil(x1) + 2.0f, 0.0f, float(renderW_)));
        rtY1 = uint32_t(clampf(std::ceil(y1) + 2.0f, 0.0f, float(renderH_)));
        if (rtX1 < rtX0) rtX1 = rtX0;
        if (rtY1 < rtY0) rtY1 = rtY0;
    }
    const bool rtTransOn = rtOn && rtX1 > rtX0 && rtY1 > rtY0;

    // Solid glass without ray tracing: its screen box, how it is drawn, and the cube of its surroundings.
    int glassQ = rtOn ? 0 : std::clamp(s.glassQuality, 0, 3);
    VkRect2D glassBox{{0, 0}, {0, 0}};
    bool glassOuterLeft = false;  // flat blended outer shells, whatever the water
    std::vector<uint8_t> thinInFront;
    int probeFaces = 0;  // faces of the cube to draw in this frame
    if (glassQ > 0) {
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, nearest = 1e30f, probeDist = 1e30f, keptDist = 1e30f;
        vec3 probeAt(0.0f), keptAt(0.0f);
        int probeDraw = -1;
        for (size_t i = 0; i < scene_->draws.size(); ++i) {
            const GlassDraw& g = glassDraws_[i];
            if (!g.solid) continue;
            const mat4& m = scene_->draws[i].model;
            vec3 wmn(1e30f), wmx(-1e30f);
            float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
            int behind = 0;
            for (int k = 0; k < 8; ++k) {
                vec4 w = m * vec4(vec3((k & 1) ? g.mx.x : g.mn.x, (k & 2) ? g.mx.y : g.mn.y, (k & 4) ? g.mx.z : g.mn.z), 1.0f);
                wmn = vec3(std::fmin(wmn.x, w.x), std::fmin(wmn.y, w.y), std::fmin(wmn.z, w.z));
                wmx = vec3(std::fmax(wmx.x, w.x), std::fmax(wmx.y, w.y), std::fmax(wmx.z, w.z));
                vec4 c = vp * w;
                if (c.w <= 0.03f) { ++behind; continue; }
                float sx = (c.x / c.w * 0.5f + 0.5f) * float(renderW_), sy = (c.y / c.w * 0.5f + 0.5f) * float(renderH_);
                bx0 = std::fmin(bx0, sx); bx1 = std::fmax(bx1, sx);
                by0 = std::fmin(by0, sy); by1 = std::fmax(by1, sy);
            }
            if (behind == 8) continue;
            if (behind) { bx0 = by0 = 0; bx1 = float(renderW_); by1 = float(renderH_); }
            if (bx1 < 0 || by1 < 0 || bx0 > float(renderW_) || by0 > float(renderH_)) continue;
            x0 = std::fmin(x0, bx0); y0 = std::fmin(y0, by0);
            x1 = std::fmax(x1, bx1); y1 = std::fmax(y1, by1);
            vec3 cl(clampf(cam.pos.x, wmn.x, wmx.x), clampf(cam.pos.y, wmn.y, wmx.y), clampf(cam.pos.z, wmn.z, wmx.z));
            nearest = std::fmin(nearest, length(cl - cam.pos));
            // The cube stands in the glass nearest to the eye; it moves only for a clearly nearer one.
            vec3 mid = (wmn + wmx) * 0.5f;
            float dm = length(mid - cam.pos);
            if (dm < probeDist) { probeDist = dm; probeAt = mid; probeDraw = int(i); }
            if (int(i) == probeDraw_) { keptDist = dm; keptAt = mid; }
        }
        x0 = clampf(std::floor(x0) - 2.0f, 0.0f, float(renderW_)); x1 = clampf(std::ceil(x1) + 2.0f, 0.0f, float(renderW_));
        y0 = clampf(std::floor(y0) - 2.0f, 0.0f, float(renderH_)); y1 = clampf(std::ceil(y1) + 2.0f, 0.0f, float(renderH_));
        if (x1 > x0 && y1 > y0) {
            glassBox = {{int32_t(x0), int32_t(y0)}, {uint32_t(x1 - x0), uint32_t(y1 - y0)}};
            ensureGlass(glassQ, std::clamp(s.glassProbeSize, 32, 512));
            if (!probeValid_ || probeDist < 0.6f * keptDist) { probeDraw_ = probeDraw; keptAt = probeAt; }
            // The first cube, or one that stands far off: all six faces at once and no blending. Else one face now and
            // then, and the full cube takes over within some frames.
            if (!probeValid_ || length(keptAt - probeCenter_[probeShown_]) > 3.0f) {
                probeNext_ = 0;
                probeFaces = 6;
                probeFade_ = 0;
                probeShown_ ^= 1;
                probeCenter_[probeShown_] = keptAt;
            } else {
                if (probeNext_ == 6) {
                    probeNext_ = 0;
                    probeShown_ ^= 1;
                    probeFade_ = kProbeFadeFrames;
                }
                if (probeFade_ > 0) --probeFade_;  // the old cube is still read
                else if (probeTick_++ % uint32_t(std::max(1, s.glassProbeInterval)) == 0) probeFaces = 1;
                if (probeNext_ == 0 && probeFaces > 0) probeCenter_[probeShown_ ^ 1] = keptAt;
            }
            // Thin panes are blended before the frame is copied; those nearer than all solid glass, after it.
            thinInFront.assign(scene_->draws.size(), 0);
            for (size_t i = 0; i < scene_->draws.size(); ++i) {
                const GlassDraw& g = glassDraws_[i];
                if (!g.thin) continue;
                mat4 inv = inverse(scene_->draws[i].model);
                vec3 lp = transformPoint(inv, cam.pos);
                vec3 cl(clampf(lp.x, g.mn.x, g.mx.x), clampf(lp.y, g.mn.y, g.mx.y), clampf(lp.z, g.mn.z, g.mx.z));
                thinInFront[i] = length(transformPoint(scene_->draws[i].model, cl) - cam.pos) < nearest;
            }
        } else {
            glassQ = 0;  // nothing in view: thin panes only, blended
        }
    }
    glassShown_ = glassQ > 0;
    if (glassQ > 0) glassCleared_ = glassBox;
    if (!rtOn && glassQ == 0)
        for (const DrawItem& d : scene_->draws) glassOuterLeft = glassOuterLeft || d.kind == DrawKind::GlassOuter;

    FrameUBO u{};
    if (glassQ > 0) {
        const vec3 drawn = probeCenter_[probeFaces == 6 ? probeShown_ : probeShown_ ^ 1];
        u.glassProbe = vec4(probeCenter_[probeShown_], 1.0f);
        u.probeOther = vec4(drawn, float(probeFade_) / float(kProbeFadeFrames));
        // Face axes of a Vulkan cube map: right and down of the picture, forward.
        const vec3 ax[6][3] = {{{0, 0, -1}, {0, -1, 0}, {1, 0, 0}}, {{0, 0, 1}, {0, -1, 0}, {-1, 0, 0}}, {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
                               {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}}, {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}}, {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1}}};
        for (int f = 0; f < 6; ++f) {
            mat4& m = u.probeViewProj[f];
            m = mat4::identity();
            for (int r = 0; r < 3; ++r) {
                const vec3& a = ax[f][r];
                const int row = r == 2 ? 3 : r;  // clip w = distance along the forward axis
                m.at(row, 0) = a.x; m.at(row, 1) = a.y; m.at(row, 2) = a.z; m.at(row, 3) = -dot(a, drawn);
            }
            m.at(2, 0) = m.at(2, 1) = m.at(2, 2) = 0.0f;
            m.at(2, 3) = 0.01f;  // near plane, reverse-Z infinite
        }
    }
    u.rtRect = vec4(float(rtX0), float(rtY0), float(rtX1 - rtX0), float(rtY1 - rtY0));
    if (glassQ > 0) u.rtRect = vec4(float(glassBox.offset.x), float(glassBox.offset.y), float(glassBox.extent.width), float(glassBox.extent.height));
    u.rt = rtOn ? vec4(rtShadowOn ? 1.0f : 0.0f, float(std::clamp(s.rtDispersion, 0, 2)), float(std::clamp(s.rtMaxBounces, 1, 32)),
                       hasWaterBody ? float(scene_->draws.size()) : -1.0f)
                : vec4(0.0f, 0.0f, 0.0f, -1.0f);
    u.viewProj = vp;
    u.invViewProj = inverse(vp);
    u.view = view;
    u.shadowViewProj = svp;
    u.camPos = vec4(cam.pos, 0.0f);
    u.sunDir = vec4(sunDir, atmo_.sunAngularRadius);
    u.sunIlluminance = vec4(sunDir.y > -0.01f ? sunGround_ : vec3(0.0f), 0.0f);
    for (int i = 0; i < 6; ++i) u.ambientCube[i] = ambientCube_[i];
    u.windowMin = vec4(room.windowMin, Tsun);
    u.windowMax = vec4(room.windowMax, Tdiff);
    u.windowRadiance = vec4(windowRadiance_, fluxOn ? 0.0f : 1.0f);  // the volume holds the light of the sky already
    if (fluxOn) {
        for (int i = 0; i < fluxShown_.levels; ++i) u.fluxLevel[i] = vec4(fluxShown_.level[i].corner, fluxShown_.level[i].cell);
        u.fluxInfo = vec4(float(fluxShown_.cells), float(fluxShown_.levels), fluxShown_.luxPerUnit, s.glassQuality < 2 ? 0.35f : 0.6f);
    }
    u.roomMin = vec4(room.interiorMin, 0.0f);
    u.roomMax = vec4(room.interiorMax, 0.0f);
    u.indirect = vec4(indirect, 0.0f);
    u.lampPos = vec4(room.lampPos, room.lampRadius);
    // Isotropic sphere: I = Phi / (4 pi). Lambertian disk facing down: I(theta) = I0 cos theta,
    // I0 = Phi / pi.
    u.lampIntensity = vec4(lampRgb * (room.lampLumens / (room.lampDisk ? kPi : 4 * kPi)), lampOn ? 1.0f : 0.0f);
    u.lampDir = vec4(0.0f, -1.0f, 0.0f, room.lampDisk ? 1.0f : 0.0f);
    const float lampFov = 150.0f * kDegToRad, lampNear = 0.05f, lampFar = 8.0f;
    u.lampViewProj = perspectiveVk(lampFov, 1.0f, lampNear, lampFar) *
                     lookDir(room.lampPos - vec3(0, 0.02f, 0), vec3(0, -1, 0), vec3(0, 0, 1));
    bool lampShadowOn = lampOn && s.lampShadows;
    // SSR needs last frame's resolved image: only with TAA and a valid history.
    u.ssr = vec4(s.ssr && s.taa && historyValid_ ? 1.0f : 0.0f, float(std::clamp(s.ssrSteps, 8, 64)), 5.0f, 0.03f);
    bool reflOn = s.planarReflection && room.windowGlassZ != 0.0f;
    if (reflOn) {
        float zg = room.windowGlassZ;
        mat4 mirror = mat4::identity();
        mirror.c[2] = {0, 0, -1, 0};
        mirror.c[3] = {0, 0, 2.0f * zg, 1};
        u.reflViewProj = proj * view * mirror;
        u.reflPlane = vec4(0.0f, 0.0f, -1.0f, zg);
    }
    u.lampShadowParams = vec4(lampNear, lampFar, std::tan(lampFov * 0.5f), lampShadowOn ? 1.0f : 0.0f);
    // Blocker search radius: penumbra for blockers up to 6 m away.
    float searchTex = std::fmax(2.0f, 6.0f * 2.0f * std::tan(atmo_.sunAngularRadius) / texel);
    u.shadowParams = vec4(texel, depthRange, std::fmin(searchTex, 24.0f), float(std::clamp(s.shadowSamples, 4, 16)));
    u.shadowExtra = vec4(1.5f, 0.0004f, s.shadows && sunDir.y > -0.01f ? 1.0f : 0.0f, sceneFormat_ == hdrFormat_ ? 0.0f : 1.0f / 90.0f);
    u.screen = vec4(float(renderW_), float(renderH_), 1.0f / renderW_, 1.0f / renderH_);
    u.exposureCtl = vec4(s.manualEV100, float(s.exposureMode), s.evCompensation, std::fmin(dt, 0.25f));
    u.post = vec4(s.saturation, s.contrast, s.dither, float(transform_));
    u.bloom = vec4(s.bloom ? s.bloomStrength : 0.0f, 1.0f / kBloomLevels, scene_ ? scene_->room.windowGlassZ : 0.0f,
                   s.autoWhiteBalance ? s.whiteBalanceStrength : 0.0f);
    u.atmo0 = vec4(atmo_.groundRadius, atmo_.topRadius, atmo_.rayleighScaleHeight, atmo_.mieScaleHeight);
    u.atmoRayleigh = vec4(atmo_.rayleighScattering, atmo_.mieG);
    u.atmoMie = vec4(atmo_.mieScattering, atmo_.mieExtinction, atmo_.aerosol, atmo_.sunIlluminanceTOA);
    u.atmoOzone = vec4(atmo_.ozoneAbsorption, atmo_.ozoneCenter);
    u.atmo1 = vec4(atmo_.ozoneHalfWidth, atmo_.groundAlbedo, 10.0f, 0.0f);
    u.nightSky = vec4(0.6e-4f, 0.8e-4f, 1.4e-4f, 0.0f);
    u.aoParams = vec4(s.aoRadius, s.aoPower, s.ao ? 1.0f : 0.0f, float(std::clamp(s.aoSamples, 4, 16)));
    u.prevViewProj = reset ? vpUnjittered : prevViewProj_;
    u.invShadowViewProj = inverse(svp);
    u.taa = vec4(jx, jy, float(frameIndex_ % 1024u), reset ? 1.0f : 0.0f);
    bool giOn = s.gi && !fluxOn && sunDir.y > -0.01f;
    u.giParams = vec4(s.giRadius, float(std::clamp(s.giSamples, 4, 64)), giOn ? 1.0f : 0.0f, s.giStrength);
    u.sunRadiance = vec4(sunDir.y > -0.01f ? sunGround_ : vec3(0.0f), 2.0f * R);
    prevViewProj_ = vpUnjittered;
    ++frameIndex_;
    // Pile surfaces (strands near the camera)
    uint32_t pileCount = 0;
    uint32_t pileGrid = 0, pileStrands = 0;
    if (s.pileDetail && !scene_->piles.empty()) {
        float R = clampf(s.pileRadius, 0.2f, 3.0f);
        pileGrid = uint32_t(std::ceil(2.0f * R / kPileCell)) + 1;
        PileGPU pg[kMaxPiles];
        for (const PileSurface& ps : scene_->piles) {
            if (pileCount >= kMaxPiles) break;
            PileGPU& g = pg[pileCount++];
            g.toWorld = ps.placement;
            g.toLocal = inverse(ps.placement);
            uint32_t k = uint32_t(std::clamp(ps.density * s.pileDensity * kPileCell * kPileCell, 1.0f, 96.0f));
            pileStrands = std::max(pileStrands, k);
            g.size = vec4(ps.sizeX, ps.sizeZ, kPileCell, float(k));
            g.strand = vec4(ps.height, ps.strandWidth, R, ps.lean);
            g.uvU = vec4(ps.uvU, 0.0f);
            g.uvV = vec4(ps.uvV, 0.0f);
            g.info = vec4(float(ps.material), float(pileGrid), ps.rootDarkening, 0.0f);
        }
        std::memcpy(pileBuf_[frameSlot].mapped, pg, sizeof(PileGPU) * pileCount);
        vmaFlushAllocation(ctx_->allocator, pileBuf_[frameSlot].alloc, 0, VK_WHOLE_SIZE);
    }
    auto drawPiles = [&](VkPipeline pipe) {
        if (!pileCount) return;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        for (uint32_t i = 0; i < pileCount; ++i) {
            PushConstants pc{mat4::identity(), 0, i, {0, 0}};
            vkCmdPushConstants(cmd, meshLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd, pileStrands * 6, pileGrid * pileGrid, 0, 0);
        }
    };
    std::memcpy(ubo_[frameSlot].mapped, &u, sizeof u);
    vmaFlushAllocation(ctx_->allocator, ubo_[frameSlot].alloc, 0, VK_WHOLE_SIZE);
    vmaFlushAllocation(ctx_->allocator, materials_.alloc, 0, VK_WHOLE_SIZE);

    stats_.sunDir = sunDir;
    stats_.sunElevationDeg = sunElev;
    stats_.interiorIndirectLux = luminance(indirect);
    stats_.lampOn = lampOn;

    const bool hasWater = s.water && waterIndexCount_ > 0;
    {
        WaterGPU wg{};
        if (hasWater) {
            const WaterBody& wb = scene_->waters[0];
            wg.toWorld = wb.placement;
            wg.size = vec4(wb.sizeX, wb.sizeZ, float(wb.nx), float(wb.nz));
            wg.absorb = vec4(wb.absorption, 0.0f);
        }
        char* dst = static_cast<char*>(waterBuf_[frameSlot].mapped);
        std::memcpy(dst, &wg, sizeof wg);
        std::memcpy(dst + sizeof wg, waterDepth_.data(), waterDepth_.size() * sizeof(float));
        if (!droplets_.empty())
            std::memcpy(dst + sizeof wg + waterDepth_.size() * sizeof(float), droplets_.data(), droplets_.size() * sizeof(float));
        vmaFlushAllocation(ctx_->allocator, waterBuf_[frameSlot].alloc, 0, VK_WHOLE_SIZE);
    }

    // Ray tracing inputs for this frame slot: draw table, TLAS instances, water mesh.
    if (rtOn) {
        const auto& draws = scene_->draws;
        RtDrawInfo* di = static_cast<RtDrawInfo*>(rtDrawInfo_[frameSlot].mapped);
        auto* inst = static_cast<VkAccelerationStructureInstanceKHR*>(rtInstances_[frameSlot].mapped);
        uint32_t ni = 0;
        auto addInstance = [&](const mat4& m, uint32_t index, uint32_t mask, VkDeviceAddress blas) {
            VkAccelerationStructureInstanceKHR& in = inst[ni++];
            in = VkAccelerationStructureInstanceKHR{};
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) in.transform.matrix[r][c] = m.at(r, c);
            in.instanceCustomIndex = index;
            in.mask = mask;
            in.instanceShaderBindingTableRecordOffset = 0;
            in.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
            in.accelerationStructureReference = blas;
        };
        for (size_t i = 0; i < draws.size(); ++i) {
            const DrawItem& d = draws[i];
            uint32_t kind = d.kind == DrawKind::Opaque ? 0u : (d.kind == DrawKind::Glass ? 1u : 2u);
            // Thin sheet: Material::thinGlass is the only source (no geometry guessing: a
            // one-quad solid must not turn into a slab). Mirrored here so the shader can
            // test the draw flags without a material fetch.
            const bool thin = kind != 0 && d.material < scene_->materials.size() && scene_->materials[d.material].thinGlass;
            uint32_t flags = (thin ? 1u : 0u) | (d.twoSided ? 2u : 0u);
            di[i] = RtDrawInfo{d.model, transposed(inverse(d.model)), d.firstIndex, d.vertexOffset, d.material, kind | (flags << 8)};
            if (i < drawBlas_.size() && drawBlas_[i] >= 0 && ni < rtMaxInstances_) {
                uint32_t mask = kind != 0 ? kRtMaskTransmissive : (d.castsShadow ? kRtMaskOpaqueShadow : kRtMaskOpaqueNoShadow);
                addInstance(d.model, uint32_t(i), mask, blasAddr_[size_t(drawBlas_[i])]);
            }
        }
        if (hasWaterBody && waterBlas_.as) {
            const mat4& pm = scene_->waters[0].placement;
            di[draws.size()] = RtDrawInfo{pm, transposed(inverse(pm)), 0, 0, 0, kRtKindWater};
            fillRtWaterMesh(frameSlot);
            if (ni < rtMaxInstances_) addInstance(pm, uint32_t(draws.size()), kRtMaskTransmissive, waterBlas_.addr);
        }
        rtInstanceCount_ = ni;
        vmaFlushAllocation(ctx_->allocator, rtDrawInfo_[frameSlot].alloc, 0, VK_WHOLE_SIZE);
        vmaFlushAllocation(ctx_->allocator, rtInstances_[frameSlot].alloc, 0, VK_WHOLE_SIZE);
    }

    // GPU time of the last frame recorded in this slot (complete by now: the caller waited
    // for this slot's fence).
    auto stamp = [&](GpuPass p) {
        uint32_t& n = markCount_[frameSlot];
        if (!queryPool_ || n >= kMaxMarks) return;
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queryPool_, frameSlot * kMaxMarks + n);
        markPass_[frameSlot][n++] = uint8_t(p);
    };
    // The end of a pass. Never inside a render pass: tile renderers draw it as a whole later.
    auto mark = [&](GpuPass p) { if (s.passTimes) stamp(p); };
    if (queryPool_) {
        const uint32_t n = markCount_[frameSlot];
        uint64_t t[kMaxMarks] = {};
        if (n >= 2 && vkGetQueryPoolResults(ctx_->device, queryPool_, frameSlot * kMaxMarks, n, sizeof t, t, sizeof(uint64_t),
                                            VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            auto ms = [&](uint64_t from, uint64_t to) { return to > from ? float(double(to - from) * ctx_->timestampPeriod * 1e-6) : 0.0f; };
            std::fill(std::begin(stats_.passMs), std::end(stats_.passMs), 0.0f);
            for (uint32_t i = 1; i < n; ++i) stats_.passMs[markPass_[frameSlot][i]] += ms(t[i - 1], t[i]);
            stats_.gpuMs = std::fmax(ms(t[0], t[n - 1]) - stats_.passMs[int(GpuPass::ImageWait)], 0.0f);
            auto pass = [&](GpuPass p) { return stats_.passMs[int(p)]; };
            stats_.rtAsMs = pass(GpuPass::RtBuild);
            stats_.rtShadowMs = pass(GpuPass::RtShadow);
            stats_.rtTransMs = pass(GpuPass::RtGlass);
            stats_.glassFacesMs = pass(GpuPass::GlassFaces);
            stats_.glassProbeMs = pass(GpuPass::GlassCube);
            stats_.glassDrawMs = pass(GpuPass::SceneCopy) + pass(GpuPass::Glass) + pass(GpuPass::Water);
            stats_.rtMs = stats_.rtAsMs + stats_.rtShadowMs + stats_.rtTransMs;
        }
        vkCmdResetQueryPool(cmd, queryPool_, frameSlot * kMaxMarks, kMaxMarks);
        markCount_[frameSlot] = 0;
    }

    // ---- GPU ----
    const VkPipelineStageFlags stages = rtOn ? VkPipelineStageFlags(VK_PIPELINE_STAGE_ALL_COMMANDS_BIT) : kImageStages;
    fullBarrier(cmd, stages);
    stamp(GpuPass::Rest);
    if (rtOn) {
        // Water BLAS: refit from this frame's height field (full rebuild every 64 frames),
        // then the TLAS over every instance, rebuilt from scratch each frame.
        if (hasWaterBody && waterBlas_.as) {
            VkAccelerationStructureGeometryKHR geo{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
            geo.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
            geo.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
            auto& tri = geo.geometry.triangles;
            tri.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
            tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
            tri.vertexData.deviceAddress = ctx_->bufferAddress(rtWaterVbo_[frameSlot]);
            tri.vertexStride = sizeof(Vertex);
            tri.maxVertex = rtWaterVerts_ - 1;
            tri.indexType = VK_INDEX_TYPE_UINT32;
            tri.indexData.deviceAddress = ctx_->bufferAddress(rtWaterIbo_);
            bool update = waterBlasValid_ && waterBlasAge_ < 64;
            VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
            bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
            bi.mode = update ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
            bi.srcAccelerationStructure = update ? waterBlas_.as : VK_NULL_HANDLE;
            bi.dstAccelerationStructure = waterBlas_.as;
            bi.geometryCount = 1;
            bi.pGeometries = &geo;
            bi.scratchData.deviceAddress = waterScratchAddr_;
            VkAccelerationStructureBuildRangeInfoKHR range{rtWaterTris_, 0, 0, 0};
            const VkAccelerationStructureBuildRangeInfoKHR* pr = &range;
            ctx_->rtfn.cmdBuildAccelerationStructures(cmd, 1, &bi, &pr);
            waterBlasAge_ = update ? waterBlasAge_ + 1 : 0;
            waterBlasValid_ = true;
            fullBarrier(cmd, stages);
        }
        VkAccelerationStructureGeometryKHR geo{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geo.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        geo.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        geo.geometry.instances.arrayOfPointers = VK_FALSE;
        geo.geometry.instances.data.deviceAddress = ctx_->bufferAddress(rtInstances_[frameSlot]);
        VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.dstAccelerationStructure = tlas_.as;
        bi.geometryCount = 1;
        bi.pGeometries = &geo;
        bi.scratchData.deviceAddress = tlasScratchAddr_;
        VkAccelerationStructureBuildRangeInfoKHR range{rtInstanceCount_, 0, 0, 0};
        const VkAccelerationStructureBuildRangeInfoKHR* pr = &range;
        ctx_->rtfn.cmdBuildAccelerationStructures(cmd, 1, &bi, &pr);
        fullBarrier(cmd, stages);
        mark(GpuPass::RtBuild);
    }
    VkDescriptorSet gset = globalSet_[frameSlot];
    // RT pass: compute (ray query) or trace rays (pipeline) over the render target.
    auto rtDispatch = [&](int which) {  // 0 sun shadow mask, 1 glass and water
        VkDescriptorSet sets[2] = {gset, rtSets_[frameSlot]};
        if (rtBackend == 1) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, which ? rtTransComp_ : rtShadowComp_);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, rtPipeLayout_, 0, 2, sets, 0, nullptr);
            uint32_t w = which ? rtX1 - rtX0 : renderW_, h = which ? rtY1 - rtY0 : renderH_;
            vkCmdDispatch(cmd, (w + 7) / 8, (h + 7) / 8, 1);
        } else {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, which ? rtTransPipe_ : rtShadowPipe_);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, rtPipeLayout_, 0, 2, sets, 0, nullptr);
            const VkStridedDeviceAddressRegionKHR* r = sbtRegion_[which];
            uint32_t w = which ? rtX1 - rtX0 : renderW_, h = which ? rtY1 - rtY0 : renderH_;
            ctx_->rtfn.cmdTraceRays(cmd, &r[0], &r[1], &r[2], &r[3], w, h, 1);
        }
    };
    // Previous resolved frame for SSR: TAA wrote taa_[taaCur_ ^ 1] last frame.
    VkDescriptorSet meshSets[2] = {gset, fluxOn ? fluxSets_[taaCur_ ^ 1] : ((taaCur_ ^ 1) ? screenSetB_ : screenSet_)};
    VkDeviceSize zero = 0;
    // sided: 0 = one-sided only, 1 = two-sided only, 2 = all
    // mask: 0 = not alpha-masked only, 1 = masked only, 2 = all
    auto isMasked = [&](const DrawItem& d) { return scene_->materials[d.material].alphaMask; };
    auto drawMeshesSided = [&](VkPipeline pipe, DrawKind kind, bool shadowPass, int sided, int mask = 2, uint32_t flags = 0) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
        vkCmdBindVertexBuffers(cmd, 0, 1, &vbo_.buffer, &zero);
        vkCmdBindIndexBuffer(cmd, ibo_.buffer, 0, VK_INDEX_TYPE_UINT32);
        for (const DrawItem& d : scene_->draws) {
            if (d.kind != kind) continue;
            if (shadowPass && !d.castsShadow) continue;
            if (sided != 2 && int(d.twoSided) != sided) continue;
            if (mask != 2 && int(isMasked(d)) != mask) continue;
            PushConstants pc{d.model, d.material, flags, {0, 0}};
            vkCmdPushConstants(cmd, meshLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDrawIndexed(cmd, d.indexCount, 1, d.firstIndex, d.vertexOffset, 0);
        }
    };
    auto drawMeshes = [&](VkPipeline pipe, DrawKind kind, bool shadowPass) { drawMeshesSided(pipe, kind, shadowPass, 2); };

    // Shadow map: only after the sun, a shadow caster or the map itself has changed
    uint64_t shadowKey = kHashStart;
    hashIn(shadowKey, svp);
    hashIn(shadowKey, u.shadowExtra.z);
    for (const DrawItem& d : scene_->draws) {
        if (d.kind != DrawKind::Opaque || !d.castsShadow) continue;
        hashIn(shadowKey, d.model);
        hashIn(shadowKey, d.firstIndex);
        hashIn(shadowKey, d.indexCount);
        hashIn(shadowKey, d.vertexOffset);
        hashIn(shadowKey, d.material);
        hashIn(shadowKey, isMasked(d));
    }
    if (shadowKey != shadowKey_) {
        shadowKey_ = shadowKey;
        VkClearValue cv{};
        cv.depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = shadowPass_;
        bi.framebuffer = shadowFb_;
        bi.renderArea = {{0, 0}, {uint32_t(shadowRes_), uint32_t(shadowRes_)}};
        bi.clearValueCount = 1;
        bi.pClearValues = &cv;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, uint32_t(shadowRes_), uint32_t(shadowRes_));
        if (u.shadowExtra.z > 0.5f) {
            drawMeshesSided(shadowPipe_, DrawKind::Opaque, true, 2, 0);
            drawMeshesSided(shadowMaskedPipe_, DrawKind::Opaque, true, 2, 1, 0);
        }
        vkCmdEndRenderPass(cmd);
    }
    mark(GpuPass::SunShadow);
    // Ceiling lamp shadow map
    if (lampShadowOn) {
        VkClearValue cv{};
        cv.depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = shadowPass_;
        bi.framebuffer = lampShadowFb_;
        bi.renderArea = {{0, 0}, {uint32_t(lampShadowRes_), uint32_t(lampShadowRes_)}};
        bi.clearValueCount = 1;
        bi.pClearValues = &cv;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, uint32_t(lampShadowRes_), uint32_t(lampShadowRes_));
        drawMeshesSided(lampShadowPipe_, DrawKind::Opaque, true, 2, 0);
        drawMeshesSided(shadowMaskedPipe_, DrawKind::Opaque, true, 2, 1, 1);
        vkCmdEndRenderPass(cmd);
    }
    // Reflective shadow map
    if (giOn) {
        VkClearValue cv[3]{};
        cv[2].depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = rsmPass_;
        bi.framebuffer = rsmFb_;
        bi.renderArea = {{0, 0}, {kRsmRes, kRsmRes}};
        bi.clearValueCount = 3;
        bi.pClearValues = cv;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, kRsmRes, kRsmRes);
        drawMeshes(rsmPipe_, DrawKind::Opaque, true);
        vkCmdEndRenderPass(cmd);
    }
    mark(GpuPass::OtherMaps);
    // Sky LUT: of the sun and the air alone
    uint64_t skyKey = kHashStart;
    for (const vec4& v : {u.sunDir, u.atmo0, u.atmoRayleigh, u.atmoMie, u.atmoOzone, u.atmo1}) hashIn(skyKey, v);
    if (skyKey != skyKey_) {
        skyKey_ = skyKey;
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = skyLutPass_;
        bi.framebuffer = skyLutFb_;
        bi.renderArea = {{0, 0}, {kSkyLutW, kSkyLutH}};
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, kSkyLutW, kSkyLutH);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyLutPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }
    mark(GpuPass::SkyTable);
    // Depth prepass
    {
        VkClearValue cv{};
        cv.depthStencil = {0.0f, 0};  // reverse-Z: far = 0
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = prepass_;
        bi.framebuffer = prepassFb_;
        bi.renderArea = {{0, 0}, {renderW_, renderH_}};
        bi.clearValueCount = 1;
        bi.pClearValues = &cv;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, renderW_, renderH_);
        drawMeshesSided(prepassPipe_, DrawKind::Opaque, false, 0, 0);
        drawMeshesSided(prepass2Pipe_, DrawKind::Opaque, false, 1, 0);
        drawMeshesSided(prepassMaskedPipe_, DrawKind::Opaque, false, 2, 1);
        drawPiles(strandPrepassPipe_);
        vkCmdEndRenderPass(cmd);
    }
    fullBarrier(cmd, stages);
    mark(GpuPass::Depth);
    // Solid glass draws of one kind of pass: `want` filters by draw index.
    const VkDescriptorSet glassPrev[2] = {glassSets_[probeShown_][0][taaCur_ ^ 1], glassSets_[probeShown_][1][taaCur_ ^ 1]};
    auto drawGlass = [&](VkPipeline pipe, VkPipelineLayout layout, VkDescriptorSet set1, uint32_t flags, auto want) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        VkDescriptorSet sets[2] = {gset, set1};
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
        vkCmdBindVertexBuffers(cmd, 0, 1, &vbo_.buffer, &zero);
        vkCmdBindIndexBuffer(cmd, ibo_.buffer, 0, VK_INDEX_TYPE_UINT32);
        for (size_t i = 0; i < scene_->draws.size(); ++i) {
            if (!want(i)) continue;
            const DrawItem& d = scene_->draws[i];
            PushConstants pc{d.model, d.material, flags, {0, 0}};
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDrawIndexed(cmd, d.indexCount, 1, d.firstIndex, d.vertexOffset, 0);
        }
    };
    auto isSolid = [&](size_t i) { return glassDraws_[i].solid; };
    const int glassLayers = glassQ >= 3 ? 2 : 1;  // 1: what lies behind the nearest glass is blended in with the opaque pass
    if (glassQ > 0) {
        // Depth of the nearest front faces, then normals and depth of the back faces, one layer after the other.
        VkClearValue cv[2]{};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = prepass_;
        bi.framebuffer = glassFrontFb_;
        bi.renderArea = glassBox;
        bi.clearValueCount = 1;
        bi.pClearValues = cv;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, renderW_, renderH_);
        vkCmdSetScissor(cmd, 0, 1, &glassBox);
        drawGlass(glassFrontPipe_, meshLayout_, meshSets[1], 0, isSolid);
        vkCmdEndRenderPass(cmd);
        for (int l = 0; l < glassLayers; ++l) {
            bi.renderPass = glassBackPass_;
            bi.framebuffer = glassBackFb_[l];
            bi.clearValueCount = 2;
            vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
            setViewport(cmd, renderW_, renderH_);
            vkCmdSetScissor(cmd, 0, 1, &glassBox);
            // The set of the other layer: never the depth that is being written.
            drawGlass(glassBackPipe_, glassPipeLayout_, glassPrev[l ^ 1], uint32_t(l), isSolid);
            vkCmdEndRenderPass(cmd);
        }
        fullBarrier(cmd, stages);
        mark(GpuPass::GlassFaces);

        if (probeFaces > 0) {
            const int first = probeNext_, count = probeFaces;
            const int cube = count == 6 ? probeShown_ : probeShown_ ^ 1;
            probeNext_ = count == 6 ? 0 : first + 1;
            const uint32_t size = probe_[cube].width;
            for (int f = first; f < first + count; ++f) {
                VkClearValue pcv[2]{};
                VkRenderPassBeginInfo pb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
                pb.renderPass = probePass_;
                pb.framebuffer = probeFb_[cube][f];
                pb.renderArea = {{0, 0}, {size, size}};
                pb.clearValueCount = 2;
                pb.pClearValues = pcv;
                vkCmdBeginRenderPass(cmd, &pb, VK_SUBPASS_CONTENTS_INLINE);
                setViewport(cmd, size, size);
                const mat4& fm = u.probeViewProj[f];
                auto seen = [&](size_t i) {  // opaque, and not wholly outside one side of the face's pyramid
                    const DrawItem& d = scene_->draws[i];
                    const GlassDraw& g = glassDraws_[i];
                    if (d.kind != DrawKind::Opaque || g.mx.x < g.mn.x) return false;
                    int out[5] = {};
                    for (int k = 0; k < 8; ++k) {
                        vec4 c = fm * (d.model * vec4(vec3((k & 1) ? g.mx.x : g.mn.x, (k & 2) ? g.mx.y : g.mn.y, (k & 4) ? g.mx.z : g.mn.z), 1.0f));
                        out[0] += c.x < -c.w; out[1] += c.x > c.w; out[2] += c.y < -c.w; out[3] += c.y > c.w; out[4] += c.w < 0.01f;
                    }
                    for (int o : out) if (o == 8) return false;
                    return true;
                };
                drawGlass(fluxOn ? probeFluxPipe_ : probePipe_, meshLayout_, meshSets[1], uint32_t(f), seen);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, probeSkyPipe_);
                PushConstants pc{mat4::identity(), 0, uint32_t(f), {0, 0}};
                vkCmdPushConstants(cmd, meshLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                vkCmdDraw(cmd, 3, 1, 0, 0);
                vkCmdEndRenderPass(cmd);
            }
            buildMips(cmd, probe_[cube], uint32_t(first), uint32_t(count), stages);
            probeValid_ = true;
            mark(GpuPass::GlassCube);
        }
    }
    // RT sun shadows: one ray per pixel to the sun disk from the prepass depth.
    if (rtShadowOn) {
        rtDispatch(0);
        fullBarrier(cmd, stages);
        mark(GpuPass::RtShadow);
    }
    // SSAO. When off it runs once more to leave ones in the target, which the strands read, then it is skipped.
    if (s.ao) aoOnes_ = false;
    if (!aoOnes_) {
        if (!s.ao) aoOnes_ = true;
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = aoPass_;
        bi.framebuffer = aoFb_;
        bi.renderArea = {{0, 0}, {aoW_, aoH_}};
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, aoW_, aoH_);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, aoPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }
    mark(GpuPass::Ao);
    // One-bounce sunlight gather. When disabled it runs once more to leave zeros in the
    // target (the main pass always reads it), then both passes are skipped.
    if (giOn) giZeroed_ = false;
    if (!giZeroed_) {
        if (!giOn) giZeroed_ = true;
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = giPass_;
        bi.framebuffer = giRawFb_;
        bi.renderArea = {{0, 0}, {giW_, giH_}};
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, giW_, giH_);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, giPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
        fullBarrier(cmd, stages);
        // Edge-aware blur into the GI target the main pass reads
        bi.framebuffer = giFb_;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        VkDescriptorSet bs[2] = {gset, giBlurSet_};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, giBlurPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout_, 0, 2, bs, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }
    // Planar reflection of the room in the window glass
    if (reflOn) {
        VkClearValue cv[2]{};
        cv[1].depthStencil = {0.0f, 0};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = reflPass_;
        bi.framebuffer = reflFb_;
        bi.renderArea = {{0, 0}, {reflW_, reflH_}};
        bi.clearValueCount = 2;
        bi.pClearValues = cv;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, reflW_, reflH_);
        drawMeshes(fluxOn ? reflFluxPipe_ : reflPipe_, DrawKind::Opaque, false);
        vkCmdEndRenderPass(cmd);
    }
    fullBarrier(cmd, stages);
    mark(GpuPass::OtherMaps);
    // Main HDR pass
    const bool half = s.half && ctx_->float16;
    uint32_t opaqueKey = (fluxOn ? 256u : 0u) | (sceneFormat_ != hdrFormat_ ? 512u : 0u) | (half && !fluxOn ? 1024u : 0u);
    {
        const float has[8] = {u.shadowExtra.z, u.rt.x, u.ssr.x, u.windowRadiance.w, u.lampIntensity.w, u.lampShadowParams.w, u.aoParams.z, u.giParams.z};
        for (uint32_t i = 0; i < 8; ++i) opaqueKey |= has[i] > 0.5f ? 1u << i : 0u;
    }
    {
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = mainPass_;
        bi.framebuffer = mainFb_;
        bi.renderArea = {{0, 0}, {renderW_, renderH_}};
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, renderW_, renderH_);
        const VkPipeline* special = opaqueFor(opaqueKey);
        drawMeshesSided(special ? special[0] : fluxOn ? opaqueFluxPipe_ : opaquePipe_, DrawKind::Opaque, false, 0);
        drawMeshesSided(special ? special[1] : fluxOn ? opaque2FluxPipe_ : opaque2Pipe_, DrawKind::Opaque, false, 1);
        drawPiles(fluxOn ? strandFluxPipe_ : strandPipe_);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        if (glassQ > 0) {
            // Solid glass bends the picture and comes after it; here only what is blended: thin panes behind
            // the solid glass and, below ultra, the glass behind the nearest glass.
            drawGlass(glassPipe_, meshLayout_, meshSets[1], 0, [&](size_t i) { return glassDraws_[i].thin && !thinInFront[i]; });
            if (glassLayers == 1) {
                drawGlass(glassFarPipe_, glassPipeLayout_, glassPrev[0], 1, isSolid);
            }
        } else if (!rtOn) {
            drawMeshes(glassPipe_, DrawKind::Glass, false);
        } else {
            // RT draws glass below, but only what is in the BLAS set: glass draws left out of it
            // (alpha-masked material, invalid ranges) are still rasterised here so they do not
            // vanish. They end up in the copied opaque frame, i.e. RT sees them as background.
            for (int pass = 0; pass < 2; ++pass) {
                const DrawKind kind = pass == 0 ? DrawKind::Glass : DrawKind::GlassOuter;
                bool bound = false;
                for (size_t i = 0; i < scene_->draws.size(); ++i) {
                    const DrawItem& d = scene_->draws[i];
                    if (d.kind != kind || (i < drawBlas_.size() && drawBlas_[i] >= 0)) continue;
                    if (!bound) {
                        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pass == 0 ? glassPipe_ : glassOuterPipe_);
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
                        vkCmdBindVertexBuffers(cmd, 0, 1, &vbo_.buffer, &zero);
                        vkCmdBindIndexBuffer(cmd, ibo_.buffer, 0, VK_INDEX_TYPE_UINT32);
                        bound = true;
                    }
                    PushConstants pc{d.model, d.material, 0, {0, 0}};
                    vkCmdPushConstants(cmd, meshLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                    vkCmdDrawIndexed(cmd, d.indexCount, 1, d.firstIndex, d.vertexOffset, 0);
                }
            }
        }
        vkCmdEndRenderPass(cmd);
    }
    mark(GpuPass::Opaque);
    // Copies the lit frame (all of it or a box) to where refraction reads it, and rebuilds the mips that frosted
    // glass needs.
    auto copyScene = [&](VkRect2D r) {
        imageBarrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stages);
        imageBarrier(cmd, sceneColor_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, stages);
        VkImageCopy rg{};
        rg.srcSubresource = rg.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        rg.srcOffset = rg.dstOffset = {r.offset.x, r.offset.y, 0};
        rg.extent = {r.extent.width, r.extent.height, 1};
        vkCmdCopyImage(cmd, hdr_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sceneColor_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
        imageBarrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, stages);
        imageBarrier(cmd, sceneColor_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, stages);
        if (glassQ > 0 && sceneColor_.mips > 1) buildMips(cmd, sceneColor_, 0, 1, stages);
        mark(GpuPass::SceneCopy);
    };
    const VkRect2D wholeFrame{{0, 0}, {renderW_, renderH_}};
    if (hasWater || rtTransOn || glassQ > 0) {
        // The water and the glass refract what is behind them. With RT the copy is what the ray traced
        // glass and water reuse where a path ends on a visible opaque surface.
        copyScene(wholeFrame);
    }
    // Pixels that a box can cover, two more on each side; the whole frame when it reaches behind the eye.
    auto screenBox = [&](const mat4& m, vec3 mn, vec3 mx) {
        const float w = float(renderW_), h = float(renderH_);
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (int k = 0; k < 8; ++k) {
            const vec4 c = m * vec4((k & 1) ? mx.x : mn.x, (k & 2) ? mx.y : mn.y, (k & 4) ? mx.z : mn.z, 1.0f);
            if (c.w <= 0.03f) return wholeFrame;
            x0 = std::fmin(x0, c.x / c.w); x1 = std::fmax(x1, c.x / c.w);
            y0 = std::fmin(y0, c.y / c.w); y1 = std::fmax(y1, c.y / c.w);
        }
        auto pixel = [](float ndc, float size, float by) { return clampf(std::floor((ndc * 0.5f + 0.5f) * size) + by, 0.0f, size); };
        const float ax = std::fmin(pixel(x0, w, -2.0f), w - 1.0f), ay = std::fmin(pixel(y0, h, -2.0f), h - 1.0f);
        const float bx = std::fmax(pixel(x1, w, 3.0f), ax + 1.0f), by = std::fmax(pixel(y1, h, 3.0f), ay + 1.0f);
        return VkRect2D{{int32_t(ax), int32_t(ay)}, {uint32_t(bx - ax), uint32_t(by - ay)}};
    };
    // A pass over the lit frame for transparent things, depth read-only.
    auto beginTrans = [&](VkRect2D area) {
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = transPass_;
        bi.framebuffer = mainFb_;
        bi.renderArea = area;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, renderW_, renderH_);
        vkCmdSetScissor(cmd, 0, 1, &area);
    };
    if (glassLayers == 2 && glassQ > 0) {  // glass behind the nearest glass, and glass under water
        beginTrans(glassBox);
        drawGlass(glassRefractPipe_[glassQ], glassPipeLayout_, glassPrev[1], 1, isSolid);
        vkCmdEndRenderPass(cmd);
        mark(GpuPass::Glass);
        if (hasWater) copyScene(glassBox);
    }
    if (rtTransOn) {
        // Ray traced glass and water written straight into the HDR target.
        imageBarrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, stages);
        rtDispatch(1);
        imageBarrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, stages);
        mark(GpuPass::RtGlass);
    }
    if ((hasWater && (!rtOn || !droplets_.empty())) || glassOuterLeft) {
        // Only the box of the water and its drops is loaded and stored, unless blended shells of glass come along.
        VkRect2D area = wholeFrame;
        if (hasWater && !(!rtOn && glassQ == 0)) {
            const WaterBody& wb = scene_->waters[0];
            vec3 mn(-wb.sizeX * 0.5f, 0.0f, -wb.sizeZ * 0.5f), mx(wb.sizeX * 0.5f, 0.0f, wb.sizeZ * 0.5f);
            for (float h : waterDepth_) mx.y = std::fmax(mx.y, h);
            for (size_t k = 0; k + 3 < droplets_.size(); k += 4) {
                const vec3 p(droplets_[k], droplets_[k + 1], droplets_[k + 2]), r(droplets_[k + 3]);
                mn = vec3(std::fmin(mn.x, p.x - r.x), std::fmin(mn.y, p.y - r.x), std::fmin(mn.z, p.z - r.x));
                mx = vec3(std::fmax(mx.x, p.x + r.x), std::fmax(mx.y, p.y + r.x), std::fmax(mx.z, p.z + r.x));
            }
            area = screenBox(vp * wb.placement, mn, mx);
        }
        beginTrans(area);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
        if (hasWater && !rtOn) {
            const bool cube = glassQ > 0;
            const VkPipelineLayout layout = cube ? glassPipeLayout_ : meshLayout_;
            if (cube) vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &glassPrev[0], 0, nullptr);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, cube ? waterCubePipe_ : waterPipe_);
            vkCmdBindVertexBuffers(cmd, 0, 1, &waterVbo_.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, waterIbo_.buffer, 0, VK_INDEX_TYPE_UINT32);
            PushConstants pc{scene_->waters[0].placement, 0, 0, {0, 0}};
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDrawIndexed(cmd, waterIndexCount_, 1, 0, 0, 0);
            if (cube) vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 2, meshSets, 0, nullptr);
        }
        if (hasWater && !droplets_.empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dropPipe_);
            vkCmdBindVertexBuffers(cmd, 0, 1, &dropVbo_.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, dropIbo_.buffer, 0, VK_INDEX_TYPE_UINT32);
            PushConstants dp{scene_->waters[0].placement, 0, uint32_t(waterDepth_.size()), {0, 0}};
            vkCmdPushConstants(cmd, meshLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof dp, &dp);
            vkCmdDrawIndexed(cmd, dropIndexCount_, uint32_t(droplets_.size() / 4), 0, 0, 0);
        }
        // Flat blended glass: the outer shell of a container after its water (or without any water).
        if (!rtOn && glassQ == 0) drawMeshes(glassOuterPipe_, DrawKind::GlassOuter, false);
        vkCmdEndRenderPass(cmd);
        mark(GpuPass::Water);
    }
    if (glassQ > 0) {  // the nearest glass, over everything behind it
        if (hasWater || glassLayers == 2) copyScene(glassBox);
        const bool anyThin = std::find(thinInFront.begin(), thinInFront.end(), uint8_t(1)) != thinInFront.end();
        beginTrans(glassBox);
        drawGlass(glassRefractPipe_[glassQ], glassPipeLayout_, glassPrev[0], 0, isSolid);
        vkCmdEndRenderPass(cmd);
        if (anyThin) {
            beginTrans(wholeFrame);
            drawGlass(glassPipe_, meshLayout_, meshSets[1], 0, [&](size_t i) { return thinInFront[i] != 0; });
            vkCmdEndRenderPass(cmd);
        }
        mark(GpuPass::Glass);
    }
    fullBarrier(cmd, stages);
    // TAA resolve into taa_[taaCur_] (history = the other one)
    VkDescriptorSet finalHdrSet = hdrSet_;
    if (s.taa) {
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = taaPass_;
        bi.framebuffer = taaFb_[taaCur_];
        bi.renderArea = {{0, 0}, {renderW_, renderH_}};
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, renderW_, renderH_);
        VkDescriptorSet sets[2] = {gset, taaSets_[taaCur_]};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, half ? taaHalfPipe_ : taaPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, taaPipeLayout_, 0, 2, sets, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
        finalHdrSet = postSets_[taaCur_];
        taaCur_ ^= 1;
        historyValid_ = true;
        fullBarrier(cmd, stages);
        mark(GpuPass::Taa);
    } else {
        historyValid_ = false;
    }
    // Exposure (reads HDR, writes the exposure buffer used next frame)
    {
        VkDescriptorSet sets[2] = {gset, finalHdrSet};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, exposurePipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, postLayout_, 0, 2, sets, 0, nullptr);
        vkCmdDispatch(cmd, 1, 1, 1);
    }
    fullBarrier(cmd, stages);
    mark(GpuPass::Exposure);
    // Bloom: downsample chain from the resolved frame, then tent-upsample and add back up.
    if (s.bloom) {
        auto pass = [&](VkRenderPass rp, VkPipeline pipe, int dst, VkDescriptorSet src) {
            VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            bi.renderPass = rp;
            bi.framebuffer = bloomFb_[dst];
            bi.renderArea = {{0, 0}, {bloomW_[dst], bloomH_[dst]}};
            vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
            setViewport(cmd, bloomW_[dst], bloomH_[dst]);
            VkDescriptorSet sets[2] = {gset, src};
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout_, 0, 2, sets, 0, nullptr);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRenderPass(cmd);  // its dependencies make the next one wait
        };
        for (int i = 0; i < kBloomLevels; ++i) pass(bloomDownPass_, half ? bloomDownHalfPipe_ : bloomDownPipe_, i, i == 0 ? finalHdrSet : bloomSets_[i - 1]);
        for (int i = kBloomLevels - 2; i >= 0; --i) pass(bloomUpPass_, half ? bloomUpHalfPipe_ : bloomUpPipe_, i, bloomSets_[i + 1]);
        mark(GpuPass::Bloom);
    }
    if (outputCmd_) {
        stamp(GpuPass::Rest);
        cmd = outputCmd_;  // from here on, the stamps too
        stamp(GpuPass::ImageWait);
    }
    // Final: tonemap + UI
    {
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = int(outputIndex) == hiddenOutput_ ? hiddenPass_ : finalPass_;
        bi.framebuffer = finalFbs_[outputIndex];
        bi.renderArea = {{0, 0}, {physW_, physH_}};
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, physW_, physH_);
        VkDescriptorSet sets[2] = {gset, finalHdrSet};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout_, 0, 2, sets, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        if (ui) ui(cmd);
        vkCmdEndRenderPass(cmd);
    }
    stamp(s.passTimes ? GpuPass::Post : GpuPass::Rest);
}

// ---- Volume of indirect light -----------------------------------------------------------------

void Renderer::setIndirectVolume(IndirectVolume* v) {
    if (v) {
        // A phone need not take more than 256 texels along an axis: such a volume is refused, the scene keeps its other light.
        const IndirectVolume::Info info = v->info();
        const int most = int(ctx_->props.limits.maxImageDimension3D);
        if (3 * info.cells > most || info.cells * (info.levels + 1) > most) {
            std::fprintf(stderr, "[d3] indirect light: %d cells and %d levels need more than the %d texels this device allows\n", info.cells, info.levels, most);
            v = nullptr;
        }
    }
    if (v == volume_) return;
    vkDeviceWaitIdle(ctx_->device);
    destroyFluxTexture();
    volume_ = v;
}

void Renderer::destroyFluxTexture() {
    ctx_->destroyImage(fluxTex_);
    for (Buffer& b : fluxStaging_) ctx_->destroyBuffer(b);
    fluxShown_ = {};
    fluxFilled_ = false;
}

void Renderer::writeFluxSets() {
    if (!fluxTex_.image) return;
    for (int k = 0; k < 2; ++k) {
        VkCopyDescriptorSet c[9]{};
        for (uint32_t i = 0; i < 9; ++i) {
            c[i].sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
            c[i].srcSet = k ? screenSetB_ : screenSet_;
            c[i].dstSet = fluxSets_[k];
            c[i].srcBinding = c[i].dstBinding = i;
            c[i].descriptorCount = 1;
        }
        vkUpdateDescriptorSets(ctx_->device, 0, nullptr, 9, c);
        const VkDescriptorImageInfo vol{linearClamp_, fluxTex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = fluxSets_[k];
        w.dstBinding = 2;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &vol;
        vkUpdateDescriptorSets(ctx_->device, 1, &w, 0, nullptr);
    }
}

void Renderer::createFluxTexture(const IndirectVolume::Info& info) {
    vkDeviceWaitIdle(ctx_->device);
    destroyFluxTexture();
    ImageDesc d;
    d.width = uint32_t(3 * info.cells);
    d.height = uint32_t(2 * info.cells);
    d.depth = uint32_t(info.cells * (info.levels + 1));
    d.format = VK_FORMAT_E5B9G9R9_UFLOAT_PACK32;
    d.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    fluxTex_ = ctx_->createImage(d);
    for (Buffer& b : fluxStaging_)
        b = ctx_->createBuffer(VkDeviceSize(d.width) * d.height * d.depth * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    fluxShown_ = info;
    writeFluxSets();
}

void Renderer::uploadFlux(VkCommandBuffer cmd, uint32_t frameSlot) {
    const IndirectVolume::Info info = volume_->info();
    if (!fluxTex_.image || info.cells != fluxShown_.cells || info.levels != fluxShown_.levels) createFluxTexture(info);
    const bool all = !fluxFilled_;
    const VkDeviceSize slices = VkDeviceSize(fluxTex_.width) * fluxTex_.height * uint32_t(info.cells) * 4;
    VkBufferImageCopy copy[10]{};
    uint32_t n = 0;
    for (int i = 0; i < info.levels && (all || n == 0); ++i) {
        const int l = (fluxNext_ + i) % info.levels;
        if (!all && volume_->version(l) == fluxVersion_[l]) continue;
        // Each frame slot has a buffer of its own: the graphics card has finished with this one.
        volume_->fill(l, static_cast<uint32_t*>(fluxStaging_[frameSlot].mapped));
        fluxVersion_[l] = volume_->version(l);
        fluxShown_.level[l] = info.level[l];  // place and content change together
        copy[n].bufferOffset = slices * uint32_t(l);
        copy[n].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy[n].imageOffset = {0, 0, l * info.cells};
        copy[n].imageExtent = {fluxTex_.width, fluxTex_.height, uint32_t(info.cells)};
        ++n;
        // Which cells see each other: a block of the last slices.
        const uint32_t cells = uint32_t(info.cells), bx = uint32_t(l % 3) * cells, by = uint32_t(l / 3) * cells;
        copy[n].bufferOffset = slices * uint32_t(info.levels) + (VkDeviceSize(by) * fluxTex_.width + bx) * 4;
        copy[n].bufferRowLength = fluxTex_.width;
        copy[n].bufferImageHeight = fluxTex_.height;
        copy[n].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy[n].imageOffset = {int32_t(bx), int32_t(by), info.levels * info.cells};
        copy[n].imageExtent = {cells, cells, cells};
        ++n;
        if (!all) fluxNext_ = (l + 1) % info.levels;
    }
    if (n == 0) return;
    vmaFlushAllocation(ctx_->allocator, fluxStaging_[frameSlot].alloc, 0, VK_WHOLE_SIZE);
    imageBarrier(cmd, fluxTex_.image, VK_IMAGE_ASPECT_COLOR_BIT, all ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    vkCmdCopyBufferToImage(cmd, fluxStaging_[frameSlot].buffer, fluxTex_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, n, copy);
    imageBarrier(cmd, fluxTex_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    fluxFilled_ = true;
}

// ---- Solid glass in screen space --------------------------------------------------------------

void Renderer::classifyGlass() {
    const Scene& sc = *scene_;
    // The glass that the cube stands in is gone or has another place in the list: the nearest one takes over.
    if (probeDraw_ >= 0 && (size_t(probeDraw_) >= sc.draws.size() || size_t(probeDraw_) >= glassDraws_.size() ||
                            !sameThing(glassDraws_[size_t(probeDraw_)].of, sc.draws[size_t(probeDraw_)])))
        probeDraw_ = -1;
    glassDraws_.resize(sc.draws.size());
    for (size_t i = 0; i < sc.draws.size(); ++i) {
        const DrawItem& d = sc.draws[i];
        if (glassDraws_[i].known && sameThing(glassDraws_[i].of, d)) continue;
        GlassDraw g;
        g.of = d;
        g.known = true;
        if (d.material < sc.materials.size() && size_t(d.firstIndex) + d.indexCount <= sc.indices.size()) {
            for (uint32_t k = 0; k < d.indexCount; ++k) {
                const Vertex& v = sc.vertices[size_t(int64_t(sc.indices[d.firstIndex + k]) + d.vertexOffset)];
                if (k == 0) g.mn = g.mx = vec3(v.px, v.py, v.pz);
                g.mn = vec3(std::fmin(g.mn.x, v.px), std::fmin(g.mn.y, v.py), std::fmin(g.mn.z, v.pz));
                g.mx = vec3(std::fmax(g.mx.x, v.px), std::fmax(g.mx.y, v.py), std::fmax(g.mx.z, v.pz));
            }
            if (d.kind != DrawKind::Opaque && d.indexCount > 0) {
                g.thin = sc.materials[d.material].thinGlass;
                g.solid = !g.thin;
                if (g.solid && sc.materials[d.material].roughness > 0.05f) glassRough_ = true;
            }
        }
        glassDraws_[i] = g;
    }
}

void Renderer::createGlassPipelines() {
    VkDevice dev = ctx_->device;
    glassBackPass_ = makePass(dev, VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, depthFormat_,
                              VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, true);
    probePass_ = makePass(dev, hdrFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, depthFormat_,
                          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, false);
    VkShaderModule meshVs = ctx_->shaderModule(mesh_vert, sizeof mesh_vert), backVs = ctx_->shaderModule(glass_back_vert, sizeof glass_back_vert), backFs = ctx_->shaderModule(glass_back_frag, sizeof glass_back_frag),
                   probeVs = ctx_->shaderModule(probe_vert, sizeof probe_vert),
                   probeFs = ctx_->shaderModule(probe_frag, sizeof probe_frag), probeFluxFs = ctx_->shaderModule(probe_flux_frag, sizeof probe_flux_frag), skyFs = ctx_->shaderModule(probe_sky_frag, sizeof probe_sky_frag),
                   fullVs = ctx_->shaderModule(fullscreen_vert, sizeof fullscreen_vert);
    PipeDesc d;
    d.layout = meshLayout_; d.vs = meshVs; d.pass = prepass_; d.meshInput = true;
    d.depthTest = true; d.depthWrite = true; d.hasColor = false;
    glassFrontPipe_ = makePipeline(dev, d);
    d.layout = glassPipeLayout_; d.vs = backVs; d.fs = backFs; d.pass = glassBackPass_; d.hasColor = true; d.cull = VK_CULL_MODE_FRONT_BIT;
    glassBackPipe_ = makePipeline(dev, d);
    // Cube faces: cube maps mirror the winding, so no culling.
    d = PipeDesc{};
    d.layout = meshLayout_; d.vs = probeVs; d.fs = probeFs; d.pass = probePass_; d.meshInput = true;
    d.depthTest = true; d.depthWrite = true; d.cull = VK_CULL_MODE_NONE;
    probePipe_ = makePipeline(dev, d);
    d.fs = probeFluxFs;
    probeFluxPipe_ = makePipeline(dev, d);
    d.vs = fullVs; d.fs = skyFs; d.meshInput = false; d.depthWrite = false;  // at depth 0, where nothing was drawn
    probeSkyPipe_ = makePipeline(dev, d);
    for (VkShaderModule m : {meshVs, backVs, backFs, probeVs, probeFs, probeFluxFs, skyFs, fullVs}) vkDestroyShaderModule(dev, m, nullptr);
}

void Renderer::ensureGlass(int quality, int probeSize) {
    VkDevice dev = ctx_->device;
    if (!glassFrontPipe_) createGlassPipelines();
    if (!glassRefractPipe_[quality]) {
        VkShaderModule vs = ctx_->shaderModule(mesh_vert, sizeof mesh_vert), fs = ctx_->shaderModule(glass_refract_frag, sizeof glass_refract_frag);
        const VkSpecializationMapEntry me{0, 0, sizeof(int32_t)};
        const int32_t q = quality;
        const VkSpecializationInfo si{1, &me, sizeof q, &q};
        PipeDesc d;
        d.layout = glassPipeLayout_; d.vs = vs; d.fs = fs; d.pass = mainPass_; d.meshInput = true;
        d.depthTest = true; d.depthWrite = false; d.spec = &si;
        glassRefractPipe_[quality] = makePipeline(dev, d);
        vkDestroyShaderModule(dev, vs, nullptr);
        vkDestroyShaderModule(dev, fs, nullptr);
    }
    const int layers = quality >= 3 ? 2 : 1;  // as many as record() draws
    const bool newTargets = glassLayers_ < layers, newProbe = !probe_[0].image || probe_[0].width != uint32_t(probeSize);
    if (!newTargets && !newProbe) return;
    vkDeviceWaitIdle(dev);
    const VkImageUsageFlags depthUse = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                       (depthCapture_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
    if (newTargets) {
        destroyGlassTargets();
        glassLayers_ = layers;
        glassFrontD_ = ctx_->createImage(renderW_, renderH_, depthFormat_, depthUse, VK_IMAGE_ASPECT_DEPTH_BIT);
        glassFrontFb_ = makeFb(dev, prepass_, {glassFrontD_.view}, renderW_, renderH_);
        for (int l = 0; l < layers; ++l) {
            glassBackN_[l] = ctx_->createImage(renderW_, renderH_, VK_FORMAT_R16G16_SFLOAT,
                                               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
            glassBackD_[l] = ctx_->createImage(renderW_, renderH_, depthFormat_, depthUse, VK_IMAGE_ASPECT_DEPTH_BIT);
            glassBackFb_[l] = makeFb(dev, glassBackPass_, {glassBackN_[l].view, glassBackD_[l].view}, renderW_, renderH_);
        }
        VkCommandBuffer cmd = ctx_->beginOneShot();
        imageBarrier(cmd, glassFrontD_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        for (int l = 0; l < layers; ++l) {
            imageBarrier(cmd, glassBackN_[l].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            imageBarrier(cmd, glassBackD_[l].image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        }
        ctx_->endOneShot(cmd);
    }
    if (newProbe) {
        destroyProbe();
        ImageDesc pd;
        pd.width = pd.height = uint32_t(probeSize);
        pd.format = hdrFormat_;
        pd.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        pd.cube = true;
        while ((probeSize >> pd.mips) >= 2) ++pd.mips;
        probeDepth_ = ctx_->createImage(pd.width, pd.height, depthFormat_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        VkCommandBuffer cmd = ctx_->beginOneShot();
        for (int c = 0; c < 2; ++c) {
            probe_[c] = ctx_->createImage(pd);
            for (uint32_t f = 0; f < 6; ++f) {
                VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                vci.image = probe_[c].image;
                vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
                vci.format = hdrFormat_;
                vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, f, 1};
                D3_VK_CHECK(vkCreateImageView(dev, &vci, nullptr, &probeFaceView_[c][f]));
                probeFb_[c][f] = makeFb(dev, probePass_, {probeFaceView_[c][f], probeDepth_.view}, pd.width, pd.height);
            }
            imageBarrier(cmd, probe_[c].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        ctx_->endOneShot(cmd);
        probeNext_ = 0;
        probeValid_ = false;
    }
    writeGlassSets();
}

void Renderer::captureDepth(VkCommandBuffer cmd, VkBuffer dst) {
    if (!depthCapture_) return;
    const VkDeviceSize bytes = VkDeviceSize(renderW_) * renderH_ * 4;
    vkCmdFillBuffer(cmd, dst, 0, bytes * 2, 0);
    fullBarrier(cmd);
    const Image* src[2] = {&depth_, glassShown_ ? &glassFrontD_ : nullptr};
    for (int i = 0; i < 2; ++i) {
        if (!src[i]) continue;
        // The glass depth is only cleared inside the box that was drawn.
        const VkRect2D r = i == 0 ? VkRect2D{{0, 0}, {renderW_, renderH_}} : glassCleared_;
        VkBufferImageCopy c{};
        c.bufferOffset = bytes * VkDeviceSize(i) + (VkDeviceSize(r.offset.y) * renderW_ + VkDeviceSize(r.offset.x)) * 4;
        c.bufferRowLength = renderW_;
        c.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        c.imageOffset = {r.offset.x, r.offset.y, 0};
        c.imageExtent = {r.extent.width, r.extent.height, 1};
        imageBarrier(cmd, src[i]->image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        vkCmdCopyImageToBuffer(cmd, src[i]->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &c);
        imageBarrier(cmd, src[i]->image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    }
}

void Renderer::writeGlassSets() {
    for (int n = 0; n < 8; ++n) {
        const int c = n >> 2, l = (n >> 1) & 1, k = n & 1;
        // A layer that does not exist reads the scene depth in its place: valid, and never used.
        const bool have = l < glassLayers_;
        const VkDescriptorImageInfo info[7] = {
            {nearestClamp_, depth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
            {linearClamp_, have ? glassBackN_[l].view : ao_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {nearestClamp_, have ? glassBackD_[l].view : depth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
            {nearestClamp_, glassFrontD_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
            {trilinearClamp_, probe_[c].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {trilinearClamp_, probe_[c ^ 1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp_, taa_[k].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkWriteDescriptorSet w[7]{};
        for (int i = 0; i < 7; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = glassSets_[c][l][k];
            w[i].dstBinding = uint32_t(i);
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w[i].pImageInfo = &info[i];
        }
        vkUpdateDescriptorSets(ctx_->device, 7, w, 0, nullptr);
    }
}

void Renderer::destroyGlassTargets() {
    VkDevice dev = ctx_->device;
    for (VkFramebuffer* fb : {&glassFrontFb_, &glassBackFb_[0], &glassBackFb_[1]}) {
        if (*fb) vkDestroyFramebuffer(dev, *fb, nullptr);
        *fb = VK_NULL_HANDLE;
    }
    ctx_->destroyImage(glassFrontD_);
    for (int l = 0; l < 2; ++l) {
        ctx_->destroyImage(glassBackN_[l]);
        ctx_->destroyImage(glassBackD_[l]);
    }
    glassLayers_ = 0;
}

void Renderer::destroyProbe() {
    VkDevice dev = ctx_->device;
    for (int c = 0; c < 2; ++c) {
        for (int f = 0; f < 6; ++f) {
            if (probeFb_[c][f]) vkDestroyFramebuffer(dev, probeFb_[c][f], nullptr);
            if (probeFaceView_[c][f]) vkDestroyImageView(dev, probeFaceView_[c][f], nullptr);
            probeFb_[c][f] = VK_NULL_HANDLE;
            probeFaceView_[c][f] = VK_NULL_HANDLE;
        }
        ctx_->destroyImage(probe_[c]);
    }
    ctx_->destroyImage(probeDepth_);
    probeValid_ = false;
}

// ---- Ray tracing ---------------------------------------------------------------------------

const char* Renderer::rtBackendName() const {
    return rtActiveBackend_ == 1 ? "query" : (rtActiveBackend_ == 2 ? "pipeline" : "off");
}

int Renderer::chooseRtBackend(const RenderSettings& s) {
    if (!s.rayTracing) return 0;
    const int req = std::clamp(s.rtBackend, 0, 3);
    int got = 0;
    if (rtReady_) {
        switch (req) {
            case 1: got = rtQueryOk_ ? 1 : (rtPipeOk_ ? 2 : 0); break;
            case 2: got = rtPipeOk_ ? 2 : (rtQueryOk_ ? 1 : 0); break;
            case 3: got = 0; break;
            default: got = rtQueryOk_ ? 1 : (rtPipeOk_ ? 2 : 0); break;
        }
    }
    if (req != rtLoggedReq_ || got != rtLoggedGot_) {
        static const char* names[4] = {"auto", "query", "pipeline", "none"};
        static const char* gotNames[3] = {"raster (RT off)", "query", "pipeline"};
        if (!rtReady_) logf("RT: requested but unavailable (%s); rendering raster", rtReason_.c_str());
        else if (req == 1 && !rtQueryOk_)
            logf("RT: ray query backend requested but VK_KHR_ray_query is unavailable on this device; falling back to %s", gotNames[got]);
        else if (req == 2 && !rtPipeOk_)
            logf("RT: pipeline backend requested but VK_KHR_ray_tracing_pipeline is unavailable; falling back to %s", gotNames[got]);
        logf("RT: backend %s (requested %s), %zu BLAS, %u TLAS instances max, water BLAS %s", gotNames[got], names[req], blas_.size(),
             rtMaxInstances_, waterBlas_.as ? "refit per frame" : "none");
        rtLoggedReq_ = req;
        rtLoggedGot_ = got;
    }
    return got;
}

void Renderer::fillRtWaterMesh(uint32_t slot) {
    if (!rtWaterVbo_[slot].mapped || scene_->waters.empty()) return;
    const WaterBody& wb = scene_->waters[0];
    const int nx = int(wb.nx), nz = int(wb.nz);
    if (nx < 2 || nz < 2 || waterDepth_.size() < size_t(nx) * size_t(nz)) return;
    const float cx = wb.sizeX / float(nx - 1), cz = wb.sizeZ / float(nz - 1);
    auto H = [&](int i, int j) {
        i = std::clamp(i, 0, nx - 1);
        j = std::clamp(j, 0, nz - 1);
        return waterDepth_[size_t(j) * nx + i];
    };
    auto X = [&](int i) { return (float(i) / float(nx - 1) - 0.5f) * wb.sizeX; };
    auto Z = [&](int j) { return (float(j) / float(nz - 1) - 0.5f) * wb.sizeZ; };
    Vertex* v = static_cast<Vertex*>(rtWaterVbo_[slot].mapped);
    uint32_t k = 0;
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            vec3 n = normalize(vec3(-(H(i + 1, j) - H(i - 1, j)) / (2.0f * cx), 1.0f, -(H(i, j + 1) - H(i, j - 1)) / (2.0f * cz)));
            v[k++] = Vertex{X(i), H(i, j), Z(j), n.x, n.y, n.z, 0.0f, 0.0f};
        }
    vmaFlushAllocation(ctx_->allocator, rtWaterVbo_[slot].alloc, 0, VK_WHOLE_SIZE);
}

void Renderer::createRt() {
    rtReady_ = rtQueryOk_ = rtPipeOk_ = false;
    const RtCaps& caps = ctx_->rt;
    if (!caps.any()) {
        rtReason_ = caps.reason.empty() ? "no ray tracing support" : caps.reason;
        logf("RT: unavailable (%s); raster only", rtReason_.c_str());
        return;
    }
    if (!ctx_->formatSupports(hdrFormat_, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) ||
        !ctx_->formatSupports(VK_FORMAT_R8_UNORM, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)) {
        rtReason_ = "RGBA16F / R8 storage images unsupported";
        logf("RT: unavailable (%s); raster only", rtReason_.c_str());
        return;
    }
    // RT is optional: any allocation / object creation failure (out of memory, driver
    // refusal) releases what was made and leaves the renderer raster-only, never aborts.
    std::string why;
    if (!createRtResources(why)) {
        destroyRt();
        rtQueryOk_ = rtPipeOk_ = false;
        drawBlas_.assign(scene_->draws.size(), -1);
        rtMaxInstances_ = 0;
        rtDrawCapacity_ = 0;
        rtReason_ = "RT setup failed: " + why;
        logf("RT: %s; raster only", rtReason_.c_str());
        return;
    }
    rtReady_ = rtQueryOk_ || rtPipeOk_;
    rtReason_ = rtReady_ ? "" : "RT pipelines could not be created";
    logf("RT: ready=%s (query %s, pipeline %s), %zu BLAS, water %s", rtReady_ ? "yes" : "no", rtQueryOk_ ? "yes" : "no",
         rtPipeOk_ ? "yes" : "no", blas_.size(), waterBlas_.as ? "yes" : "no");
}

bool Renderer::createRtResources(std::string& why) {
    const RtCaps& caps = ctx_->rt;
    auto fail = [&](const char* what, VkResult r) {
        char buf[160];
        std::snprintf(buf, sizeof buf, "%s (VkResult %d)", what, int(r));
        why = buf;
        return false;
    };
    VkResult r = VK_SUCCESS;
    VkDevice dev = ctx_->device;
    const Scene& sc = *scene_;
    const RtFunctions& fn = ctx_->rtfn;
    const VkDeviceSize scratchAlign = caps.scratchAlignment;
    const VkBufferUsageFlags asStorage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    const VkBufferUsageFlags asInput = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                                       VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkBufferUsageFlags scratchUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    auto createAs = [&](VkAccelerationStructureTypeKHR type, VkBuffer buf, VkDeviceSize off, VkDeviceSize size,
                        VkAccelerationStructureKHR& as, VkDeviceAddress& addr) {
        VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        ci.buffer = buf;
        ci.offset = off;
        ci.size = size;
        ci.type = type;
        r = fn.createAccelerationStructure(dev, &ci, nullptr, &as);
        if (r != VK_SUCCESS) {
            as = VK_NULL_HANDLE;
            return false;
        }
        VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
        ai.accelerationStructure = as;
        addr = fn.getAccelerationStructureDeviceAddress(dev, &ai);
        return true;
    };

    // ---- Static BLAS: one per distinct draw range (opaque, glass, glass outer). Alpha-masked
    // draws are left out (v1: no stochastic alpha in RT; they cast no RT shadow).
    struct In {
        uint32_t firstIndex, indexCount;
        int32_t vertexOffset;
        uint32_t maxVertex;
    };
    std::vector<In> ins;
    std::map<std::tuple<uint32_t, uint32_t, int32_t>, int> seen;
    drawBlas_.assign(sc.draws.size(), -1);
    rtDraws_ = sc.draws;
    rtCapacityLogged_ = false;
    uint32_t instances = 0;
    for (size_t i = 0; i < sc.draws.size(); ++i) {
        const DrawItem& d = sc.draws[i];
        if (d.indexCount < 3 || d.vertexOffset < 0 || d.material >= sc.materials.size() || sc.materials[d.material].alphaMask) continue;
        if (size_t(d.firstIndex) + d.indexCount > sc.indices.size()) continue;
        auto key = std::make_tuple(d.firstIndex, d.indexCount, d.vertexOffset);
        auto it = seen.find(key);
        if (it == seen.end()) {
            uint32_t mv = 0;
            for (uint32_t k = 0; k < d.indexCount; ++k) mv = std::max(mv, sc.indices[d.firstIndex + k]);
            if (size_t(d.vertexOffset) + mv >= sc.vertices.size()) continue;
            it = seen.emplace(key, int(ins.size())).first;
            ins.push_back({d.firstIndex, d.indexCount, d.vertexOffset, mv});
        }
        drawBlas_[i] = it->second;
        ++instances;
    }
    // Local bounds of the transmissive draws: the glass/water pass only covers their
    // screen box.
    rtBounds_.assign(sc.draws.size(), {vec3(0.0f), vec3(-1.0f)});
    for (size_t i = 0; i < sc.draws.size(); ++i) {
        const DrawItem& d = sc.draws[i];
        if (d.kind == DrawKind::Opaque || drawBlas_[i] < 0) continue;
        vec3 mn(1e30f), mx(-1e30f);
        for (uint32_t k = 0; k < d.indexCount; ++k) {
            const Vertex& v = sc.vertices[size_t(d.vertexOffset) + sc.indices[d.firstIndex + k]];
            mn = vmin(mn, vec3(v.px, v.py, v.pz));
            mx = vmax(mx, vec3(v.px, v.py, v.pz));
        }
        rtBounds_[i] = {mn, mx};
    }
    const size_t n = ins.size();
    const VkDeviceAddress vAddr = ctx_->bufferAddress(vbo_), iAddr = ctx_->bufferAddress(ibo_);
    std::vector<VkAccelerationStructureGeometryKHR> geos(n);
    std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos(n);
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges(n);
    std::vector<VkDeviceSize> asOff(n), asSize(n), scOff(n);
    VkDeviceSize asTotal = 0, scTotal = 0;
    for (size_t j = 0; j < n; ++j) {
        VkAccelerationStructureGeometryKHR& g = geos[j];
        g = VkAccelerationStructureGeometryKHR{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& t = g.geometry.triangles;
        t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        t.vertexData.deviceAddress = vAddr + VkDeviceAddress(ins[j].vertexOffset) * sizeof(Vertex);
        t.vertexStride = sizeof(Vertex);
        t.maxVertex = ins[j].maxVertex;
        t.indexType = VK_INDEX_TYPE_UINT32;
        t.indexData.deviceAddress = iAddr + VkDeviceAddress(ins[j].firstIndex) * sizeof(uint32_t);
        VkAccelerationStructureBuildGeometryInfoKHR& bi = infos[j];
        bi = VkAccelerationStructureBuildGeometryInfoKHR{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.geometryCount = 1;
        bi.pGeometries = &g;
        uint32_t prims = ins[j].indexCount / 3;
        VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        fn.getAccelerationStructureBuildSizes(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &prims, &sz);
        asOff[j] = asTotal;
        asSize[j] = sz.accelerationStructureSize;
        asTotal = alignUp(asTotal + sz.accelerationStructureSize, 256);
        scOff[j] = scTotal;
        scTotal = alignUp(scTotal + sz.buildScratchSize, scratchAlign);
        ranges[j] = VkAccelerationStructureBuildRangeInfoKHR{prims, 0, 0, 0};
    }
    if (n > 0) {
        if ((r = ctx_->tryCreateBuffer(asTotal, asStorage, false, blasStore_)) != VK_SUCCESS) return fail("BLAS storage", r);
        blas_.assign(n, VK_NULL_HANDLE);
        blasAddr_.assign(n, 0);
        for (size_t j = 0; j < n; ++j) {
            if (!createAs(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, blasStore_.buffer, asOff[j], asSize[j], blas_[j], blasAddr_[j]))
                return fail("BLAS object", r);
            infos[j].dstAccelerationStructure = blas_[j];
        }
        Buffer scratch;
        if ((r = ctx_->tryCreateBuffer(scTotal + scratchAlign, scratchUsage, false, scratch)) != VK_SUCCESS) return fail("BLAS scratch", r);
        VkDeviceAddress sBase = alignUp(ctx_->bufferAddress(scratch), scratchAlign);
        for (size_t j = 0; j < n; ++j) infos[j].scratchData.deviceAddress = sBase + scOff[j];
        VkCommandBuffer cmd = ctx_->beginOneShot();
        for (size_t j = 0; j < n; j += 64) {
            uint32_t cnt = uint32_t(std::min<size_t>(64, n - j));
            std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> pr(cnt);
            for (uint32_t k = 0; k < cnt; ++k) pr[k] = &ranges[j + k];
            fn.cmdBuildAccelerationStructures(cmd, cnt, &infos[j], pr.data());
        }
        ctx_->endOneShot(cmd);
        ctx_->destroyBuffer(scratch);
    }

    // ---- Water: the free surface, refitted every frame. The sides and the bottom of the
    // volume are the container's faces (WaterBody: water in an open container); water faces
    // coinciding with them would z-fight, so whether a point is in the water is decided from
    // the height field (rtInsideWater) wherever a glass face is crossed.
    VkDeviceSize waterScratch = 0;
    // A height field needs at least 2 x 2 samples to have a triangle.
    if (!sc.waters.empty() && waterIndexCount_ > 0 && sc.waters[0].nx >= 2 && sc.waters[0].nz >= 2) {
        const WaterBody& wb = sc.waters[0];
        const uint32_t nx = wb.nx, nz = wb.nz;
        std::vector<uint32_t> ii;
        for (uint32_t j = 0; j + 1 < nz; ++j)
            for (uint32_t i = 0; i + 1 < nx; ++i) {
                uint32_t a = j * nx + i, b = a + 1, c = a + nx, d = c + 1;
                for (uint32_t q : {a, c, b, b, c, d}) ii.push_back(q);
            }
        rtWaterVerts_ = nx * nz;
        rtWaterTris_ = uint32_t(ii.size() / 3);
        // Host-visible: written once here, no staging upload that could abort on failure.
        if ((r = ctx_->tryCreateBuffer(ii.size() * sizeof(uint32_t), asInput, true, rtWaterIbo_)) != VK_SUCCESS)
            return fail("water index buffer", r);
        std::memcpy(rtWaterIbo_.mapped, ii.data(), ii.size() * sizeof(uint32_t));
        vmaFlushAllocation(ctx_->allocator, rtWaterIbo_.alloc, 0, VK_WHOLE_SIZE);
        for (uint32_t s = 0; s < kFramesInFlight; ++s) {
            if ((r = ctx_->tryCreateBuffer(VkDeviceSize(rtWaterVerts_) * sizeof(Vertex), asInput, true, rtWaterVbo_[s])) != VK_SUCCESS)
                return fail("water vertex buffer", r);
            fillRtWaterMesh(s);
        }
        VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& t = g.geometry.triangles;
        t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        t.vertexStride = sizeof(Vertex);
        t.maxVertex = rtWaterVerts_ - 1;
        t.indexType = VK_INDEX_TYPE_UINT32;
        VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.geometryCount = 1;
        bi.pGeometries = &g;
        VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        fn.getAccelerationStructureBuildSizes(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &rtWaterTris_, &sz);
        if ((r = ctx_->tryCreateBuffer(sz.accelerationStructureSize, asStorage, false, waterBlas_.buf)) != VK_SUCCESS)
            return fail("water BLAS storage", r);
        if (!createAs(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, waterBlas_.buf.buffer, 0, sz.accelerationStructureSize, waterBlas_.as,
                      waterBlas_.addr))
            return fail("water BLAS object", r);
        waterScratch = alignUp(std::max(sz.buildScratchSize, sz.updateScratchSize), scratchAlign);
        ++instances;
    }

    // ---- TLAS (rebuilt every frame) ----
    rtMaxInstances_ = std::max(1u, instances);
    for (uint32_t s = 0; s < kFramesInFlight; ++s) {
        if ((r = ctx_->tryCreateBuffer(VkDeviceSize(rtMaxInstances_) * sizeof(VkAccelerationStructureInstanceKHR),
                                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                       true, rtInstances_[s])) != VK_SUCCESS)
            return fail("TLAS instance buffer", r);
        if ((r = ctx_->tryCreateBuffer((sc.draws.size() + 1) * sizeof(RtDrawInfo), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true, rtDrawInfo_[s])) !=
            VK_SUCCESS)
            return fail("RT draw table", r);
        std::memset(rtDrawInfo_[s].mapped, 0, (sc.draws.size() + 1) * sizeof(RtDrawInfo));
    }
    rtDrawCapacity_ = uint32_t(sc.draws.size() + 1);  // entries: draws + the water
    {
        VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        g.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.geometryCount = 1;
        bi.pGeometries = &g;
        VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        fn.getAccelerationStructureBuildSizes(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &rtMaxInstances_, &sz);
        if ((r = ctx_->tryCreateBuffer(sz.accelerationStructureSize, asStorage, false, tlas_.buf)) != VK_SUCCESS) return fail("TLAS storage", r);
        if (!createAs(VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, tlas_.buf.buffer, 0, sz.accelerationStructureSize, tlas_.as, tlas_.addr))
            return fail("TLAS object", r);
        VkDeviceSize tlasScratch = alignUp(sz.buildScratchSize, scratchAlign);
        if ((r = ctx_->tryCreateBuffer(waterScratch + tlasScratch + scratchAlign, scratchUsage, false, rtScratch_)) != VK_SUCCESS)
            return fail("TLAS / water scratch", r);
        VkDeviceAddress sBase = alignUp(ctx_->bufferAddress(rtScratch_), scratchAlign);
        waterScratchAddr_ = sBase;
        tlasScratchAddr_ = sBase + waterScratch;
    }

    // ---- Descriptors (set 1 of the RT passes) ----
    VkShaderStageFlags stages = (caps.query ? VK_SHADER_STAGE_COMPUTE_BIT : 0) | (caps.pipeline ? VK_SHADER_STAGE_RAYGEN_BIT_KHR : 0);
    VkDescriptorSetLayoutBinding b[10] = {
        {0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, stages, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages, nullptr},
        {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, stages, nullptr},
        {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, stages, nullptr},
        {6, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, stages, nullptr},
        {7, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, stages, nullptr},
        {8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages, nullptr},
        {9, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = 10;
    lci.pBindings = b;
    if ((r = vkCreateDescriptorSetLayout(dev, &lci, nullptr, &rtLayout_)) != VK_SUCCESS) return fail("RT set layout", r);
    VkDescriptorSetLayout setLayouts[2] = {globalLayout_, rtLayout_};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 2;
    plci.pSetLayouts = setLayouts;
    if ((r = vkCreatePipelineLayout(dev, &plci, nullptr, &rtPipeLayout_)) != VK_SUCCESS) return fail("RT pipeline layout", r);
    VkDescriptorPoolSize ps[4] = {{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, kFramesInFlight},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 5 * kFramesInFlight},
                                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * kFramesInFlight},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * kFramesInFlight}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = kFramesInFlight;
    dpci.poolSizeCount = 4;
    dpci.pPoolSizes = ps;
    if ((r = vkCreateDescriptorPool(dev, &dpci, nullptr, &rtPool_)) != VK_SUCCESS) return fail("RT descriptor pool", r);
    VkDescriptorSetLayout ls[kFramesInFlight];
    for (auto& l : ls) l = rtLayout_;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = rtPool_;
    ai.descriptorSetCount = kFramesInFlight;
    ai.pSetLayouts = ls;
    if ((r = vkAllocateDescriptorSets(dev, &ai, rtSets_.data())) != VK_SUCCESS) return fail("RT descriptor sets", r);
    for (uint32_t s = 0; s < kFramesInFlight; ++s) {
        VkWriteDescriptorSetAccelerationStructureKHR wa{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
        wa.accelerationStructureCount = 1;
        wa.pAccelerationStructures = &tlas_.as;
        const bool w = rtWaterVbo_[s].buffer != VK_NULL_HANDLE;
        VkDescriptorBufferInfo bufs[5] = {{vbo_.buffer, 0, VK_WHOLE_SIZE},
                                          {ibo_.buffer, 0, VK_WHOLE_SIZE},
                                          {rtDrawInfo_[s].buffer, 0, VK_WHOLE_SIZE},
                                          {w ? rtWaterVbo_[s].buffer : vbo_.buffer, 0, VK_WHOLE_SIZE},
                                          {w ? rtWaterIbo_.buffer : ibo_.buffer, 0, VK_WHOLE_SIZE}};
        const uint32_t bufBinding[5] = {1, 2, 3, 8, 9};
        VkWriteDescriptorSet wr[6]{};
        for (auto& x : wr) {
            x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            x.dstSet = rtSets_[s];
            x.descriptorCount = 1;
        }
        wr[0].pNext = &wa;
        wr[0].dstBinding = 0;
        wr[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        for (int k = 0; k < 5; ++k) {
            wr[k + 1].dstBinding = bufBinding[k];
            wr[k + 1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            wr[k + 1].pBufferInfo = &bufs[k];
        }
        vkUpdateDescriptorSets(dev, 6, wr, 0, nullptr);
    }

    // ---- Pipelines of the available backends ----
    if (caps.query) {
        VkShaderModule cs[2] = {ctx_->shaderModule(rt_shadow_query_comp, sizeof rt_shadow_query_comp),
                                ctx_->shaderModule(rt_trans_query_comp, sizeof rt_trans_query_comp)};
        VkPipeline* out[2] = {&rtShadowComp_, &rtTransComp_};
        bool ok = true;
        for (int k = 0; k < 2; ++k) {
            VkComputePipelineCreateInfo cci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            cci.stage.module = cs[k];
            cci.stage.pName = "main";
            cci.layout = rtPipeLayout_;
            if (vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cci, nullptr, out[k]) != VK_SUCCESS) {
                *out[k] = VK_NULL_HANDLE;
                ok = false;
            }
        }
        for (VkShaderModule m : cs) vkDestroyShaderModule(dev, m, nullptr);
        rtQueryOk_ = ok;
        if (!ok) logf("RT: ray query pipelines failed to compile");
    }
    if (caps.pipeline) {
        VkShaderModule rgen[2] = {ctx_->shaderModule(rt_shadow_rgen, sizeof rt_shadow_rgen), ctx_->shaderModule(rt_trans_rgen, sizeof rt_trans_rgen)};
        VkShaderModule miss = ctx_->shaderModule(rt_rmiss, sizeof rt_rmiss), missShadow = ctx_->shaderModule(rt_shadow_rmiss, sizeof rt_shadow_rmiss),
                       chit = ctx_->shaderModule(rt_rchit, sizeof rt_rchit);
        VkPipeline* out[2] = {&rtShadowPipe_, &rtTransPipe_};
        bool ok = true;
        const uint32_t hs = caps.handleSize, ha = caps.handleAlignment, ba = caps.baseAlignment;
        const VkDeviceSize hStride = alignUp(hs, ha);
        const VkDeviceSize rgenSize = alignUp(hs, ba), missSize = alignUp(2 * hStride, ba), hitSize = alignUp(hStride, ba);
        for (int k = 0; k < 2 && ok; ++k) {
            VkPipelineShaderStageCreateInfo st[4]{};
            const VkShaderStageFlagBits stage[4] = {VK_SHADER_STAGE_RAYGEN_BIT_KHR, VK_SHADER_STAGE_MISS_BIT_KHR, VK_SHADER_STAGE_MISS_BIT_KHR,
                                                    VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR};
            const VkShaderModule mods[4] = {rgen[k], miss, missShadow, chit};
            for (int i = 0; i < 4; ++i) {
                st[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                st[i].stage = stage[i];
                st[i].module = mods[i];
                st[i].pName = "main";
            }
            VkRayTracingShaderGroupCreateInfoKHR gr[4]{};
            for (int i = 0; i < 4; ++i) {
                gr[i].sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
                gr[i].type = i < 3 ? VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR : VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR;
                gr[i].generalShader = i < 3 ? uint32_t(i) : VK_SHADER_UNUSED_KHR;
                gr[i].closestHitShader = i == 3 ? 3u : VK_SHADER_UNUSED_KHR;
                gr[i].anyHitShader = VK_SHADER_UNUSED_KHR;
                gr[i].intersectionShader = VK_SHADER_UNUSED_KHR;
            }
            VkRayTracingPipelineCreateInfoKHR ci{VK_STRUCTURE_TYPE_RAY_TRACING_PIPELINE_CREATE_INFO_KHR};
            ci.stageCount = 4;
            ci.pStages = st;
            ci.groupCount = 4;
            ci.pGroups = gr;
            ci.maxPipelineRayRecursionDepth = 1;
            ci.layout = rtPipeLayout_;
            if (fn.createRayTracingPipelines(dev, VK_NULL_HANDLE, VK_NULL_HANDLE, 1, &ci, nullptr, out[k]) != VK_SUCCESS) {
                *out[k] = VK_NULL_HANDLE;
                ok = false;
                break;
            }
            // Shader binding table: raygen | miss, shadow miss | hit group
            std::vector<uint8_t> handles(size_t(hs) * 4);
            if (fn.getRayTracingShaderGroupHandles(dev, *out[k], 0, 4, handles.size(), handles.data()) != VK_SUCCESS) {
                ok = false;
                break;
            }
            const VkDeviceSize total = rgenSize + missSize + hitSize;
            if (ctx_->tryCreateBuffer(total + ba, VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true,
                                      sbt_[k]) != VK_SUCCESS) {
                ok = false;
                break;
            }
            VkDeviceAddress raw = ctx_->bufferAddress(sbt_[k]), base = alignUp(raw, ba);
            uint8_t* dst = static_cast<uint8_t*>(sbt_[k].mapped) + (base - raw);
            std::memset(dst, 0, size_t(total));
            std::memcpy(dst, handles.data(), hs);
            std::memcpy(dst + rgenSize, handles.data() + hs, hs);
            std::memcpy(dst + rgenSize + hStride, handles.data() + 2 * hs, hs);
            std::memcpy(dst + rgenSize + missSize, handles.data() + 3 * hs, hs);
            vmaFlushAllocation(ctx_->allocator, sbt_[k].alloc, 0, VK_WHOLE_SIZE);
            sbtRegion_[k][0] = {base, rgenSize, rgenSize};
            sbtRegion_[k][1] = {base + rgenSize, hStride, missSize};
            sbtRegion_[k][2] = {base + rgenSize + missSize, hStride, hitSize};
            sbtRegion_[k][3] = {0, 0, 0};
        }
        for (VkShaderModule m : {rgen[0], rgen[1], miss, missShadow, chit}) vkDestroyShaderModule(dev, m, nullptr);
        rtPipeOk_ = ok;
        if (!ok) logf("RT: ray tracing pipelines failed to build");
    }
    logf("RT: %zu BLAS for %u instances", blas_.size(), instances);
    return true;
}

void Renderer::writeRtSizeSets() {
    for (uint32_t s = 0; s < kFramesInFlight; ++s) {
        VkDescriptorImageInfo im[4] = {{nearestClamp_, depth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
                                       {nearestClamp_, sceneColor_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                       {VK_NULL_HANDLE, hdr_.view, VK_IMAGE_LAYOUT_GENERAL},
                                       {VK_NULL_HANDLE, rtShadow_.view, VK_IMAGE_LAYOUT_GENERAL}};
        VkWriteDescriptorSet w[4]{};
        for (uint32_t k = 0; k < 4; ++k) {  // the lit frame (2) comes last and only when it is a storage image
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[k].dstSet = rtSets_[s];
            w[k].dstBinding = 4 + k;
            w[k].descriptorCount = 1;
            w[k].descriptorType = k < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            w[k].pImageInfo = &im[k];
        }
        if (!hdrStorage_) std::swap(w[2], w[3]);
        vkUpdateDescriptorSets(ctx_->device, hdrStorage_ ? 4 : 3, w, 0, nullptr);
    }
}

void Renderer::destroyRt() {
    VkDevice dev = ctx_->device;
    const RtFunctions& fn = ctx_->rtfn;
    for (VkPipeline p : {rtShadowComp_, rtTransComp_, rtShadowPipe_, rtTransPipe_})
        if (p) vkDestroyPipeline(dev, p, nullptr);
    rtShadowComp_ = rtTransComp_ = rtShadowPipe_ = rtTransPipe_ = VK_NULL_HANDLE;
    if (rtPool_) vkDestroyDescriptorPool(dev, rtPool_, nullptr);
    if (rtPipeLayout_) vkDestroyPipelineLayout(dev, rtPipeLayout_, nullptr);
    if (rtLayout_) vkDestroyDescriptorSetLayout(dev, rtLayout_, nullptr);
    rtPool_ = VK_NULL_HANDLE;
    rtPipeLayout_ = VK_NULL_HANDLE;
    rtLayout_ = VK_NULL_HANDLE;
    if (fn.destroyAccelerationStructure) {
        for (VkAccelerationStructureKHR a : blas_) fn.destroyAccelerationStructure(dev, a, nullptr);
        if (waterBlas_.as) fn.destroyAccelerationStructure(dev, waterBlas_.as, nullptr);
        if (tlas_.as) fn.destroyAccelerationStructure(dev, tlas_.as, nullptr);
    }
    blas_.clear();
    blasAddr_.clear();
    for (Buffer* b : {&blasStore_, &waterBlas_.buf, &tlas_.buf, &rtScratch_, &rtWaterIbo_, &sbt_[0], &sbt_[1]})
        if (b->buffer) ctx_->destroyBuffer(*b);
    for (uint32_t s = 0; s < kFramesInFlight; ++s)
        for (Buffer* b : {&rtWaterVbo_[s], &rtInstances_[s], &rtDrawInfo_[s]})
            if (b->buffer) ctx_->destroyBuffer(*b);
    waterBlas_ = Accel{};
    tlas_ = Accel{};
    rtReady_ = false;
}

void Renderer::updateDroplets(const float* xyzr, size_t count) {
    count = std::min(count, kMaxDroplets);
    droplets_.assign(xyzr, xyzr + count * 4);
}

void Renderer::updateWater(const float* depth, size_t count) {
    std::memcpy(waterDepth_.data(), depth, std::min(count, waterDepth_.size()) * sizeof(float));
}

void Renderer::shutdown() {
    if (!ctx_) return;
    VkDevice dev = ctx_->device;
    vkDeviceWaitIdle(dev);
    destroySizeDependent();
    destroyProbe();
    destroyFluxTexture();
    destroyRt();
    if (queryPool_) vkDestroyQueryPool(dev, queryPool_, nullptr);
    queryPool_ = VK_NULL_HANDLE;
    for (VkFramebuffer fb : finalFbs_) vkDestroyFramebuffer(dev, fb, nullptr);
    finalFbs_.clear();
    if (shadowFb_) vkDestroyFramebuffer(dev, shadowFb_, nullptr);
    if (lampShadowFb_) vkDestroyFramebuffer(dev, lampShadowFb_, nullptr);
    ctx_->destroyImage(lampShadow_);
    if (skyLutFb_) vkDestroyFramebuffer(dev, skyLutFb_, nullptr);
    for (int a = 0; a < 2; ++a) {
        if (texView_[a]) vkDestroyImageView(dev, texView_[a], nullptr);
        if (texArr_[a]) vmaDestroyImage(ctx_->allocator, texArr_[a], texAlloc_[a]);
    }
    if (texSampler_) vkDestroySampler(dev, texSampler_, nullptr);
    if (opaqueComing_.valid()) opaqueSets_.push_back(opaqueComing_.get());
    for (const OpaqueSet& o : opaqueSets_)
        for (VkPipeline p : o.pipe) vkDestroyPipeline(dev, p, nullptr);
    opaqueSets_.clear();
    for (VkRenderPass rp : otherPasses_) if (rp) vkDestroyRenderPass(dev, rp, nullptr);
    for (VkPipeline p : otherPipes_) if (p) vkDestroyPipeline(dev, p, nullptr);
    for (VkPipeline p : {shadowPipe_, prepassPipe_, aoPipe_, opaquePipe_, glassPipe_, skyPipe_, skyLutPipe_, exposurePipe_,
                         postPipe_, rsmPipe_, giPipe_, taaPipe_, taaHalfPipe_, bloomDownHalfPipe_, bloomUpHalfPipe_, waterPipe_, waterCubePipe_, glassOuterPipe_, dropPipe_, opaque2Pipe_, prepass2Pipe_, strandPrepassPipe_, strandPipe_, lampShadowPipe_, prepassMaskedPipe_, shadowMaskedPipe_, reflPipe_, bloomDownPipe_, bloomUpPipe_, giBlurPipe_,
                         glassFrontPipe_, glassBackPipe_, glassFarPipe_, glassRefractPipe_[1], glassRefractPipe_[2], glassRefractPipe_[3], probePipe_, probeSkyPipe_,
                         opaqueFluxPipe_, opaque2FluxPipe_, strandFluxPipe_, reflFluxPipe_, probeFluxPipe_})
        if (p) vkDestroyPipeline(dev, p, nullptr);
    if (rsmFb_) vkDestroyFramebuffer(dev, rsmFb_, nullptr);
    ctx_->destroyImage(rsmFlux_);
    ctx_->destroyImage(rsmNormal_);
    ctx_->destroyImage(rsmDepth_);
    vkDestroyPipelineLayout(dev, taaPipeLayout_, nullptr);
    vkDestroyDescriptorSetLayout(dev, taaLayout_, nullptr);
    for (VkRenderPass rp : {shadowPass_, skyLutPass_, prepass_, aoPass_, mainPass_, transPass_, finalPass_, hiddenPass_, rsmPass_, giPass_, taaPass_, reflPass_, bloomDownPass_, bloomUpPass_, glassBackPass_, probePass_})
        if (rp) vkDestroyRenderPass(dev, rp, nullptr);
    vkDestroyPipelineLayout(dev, meshLayout_, nullptr);
    vkDestroyPipelineLayout(dev, postLayout_, nullptr);
    vkDestroyDescriptorPool(dev, descPool_, nullptr);
    vkDestroyDescriptorSetLayout(dev, globalLayout_, nullptr);
    vkDestroyDescriptorSetLayout(dev, hdrLayout_, nullptr);
    vkDestroyDescriptorSetLayout(dev, screenLayout_, nullptr);
    vkDestroyPipelineLayout(dev, glassPipeLayout_, nullptr);
    vkDestroyDescriptorSetLayout(dev, glassLayout_, nullptr);
    vkDestroySampler(dev, trilinearClamp_, nullptr);
    vkDestroySampler(dev, linearClamp_, nullptr);
    vkDestroySampler(dev, nearestClamp_, nullptr);
    ctx_->destroyImage(shadow_);
    ctx_->destroyImage(skyLut_);
    ctx_->destroyImage(multiScatter_);
    for (auto& b : ubo_) ctx_->destroyBuffer(b);
    for (auto& b : pileBuf_) ctx_->destroyBuffer(b);
    for (auto& b : waterBuf_) ctx_->destroyBuffer(b);
    if (waterVbo_.buffer) ctx_->destroyBuffer(waterVbo_);
    if (waterIbo_.buffer) ctx_->destroyBuffer(waterIbo_);
    if (dropVbo_.buffer) ctx_->destroyBuffer(dropVbo_);
    if (dropIbo_.buffer) ctx_->destroyBuffer(dropIbo_);
    ctx_->destroyBuffer(exposure_);
    ctx_->destroyBuffer(vbo_);
    ctx_->destroyBuffer(ibo_);
    ctx_->destroyBuffer(materials_);
    delete msLut_;
    msLut_ = nullptr;
    ctx_ = nullptr;
}

}  // namespace d3::gfx
