// Thin Vulkan layer: instance/device creation, memory (VMA), small helpers.
#pragma once

#include <vulkan/vulkan.h>

// The ray tracing code (types, PFNs, structs) is compiled unconditionally and only used when
// the device reports it. The KHR ray tracing extensions are in vulkan_core.h since header
// 1.2.162 (not behind VK_ENABLE_BETA_EXTENSIONS): every desktop Vulkan SDK we build with and
// the NDK r26+ sysroot have them. Older headers (NDK r21 and earlier) fail here, clearly.
#if !defined(VK_KHR_acceleration_structure) || !defined(VK_KHR_ray_query) || !defined(VK_KHR_ray_tracing_pipeline) || \
    !defined(VK_KHR_deferred_host_operations)
#error "Vulkan headers older than 1.2.162 (no KHR ray tracing): use NDK r23+ / a current Vulkan SDK"
#endif

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "vk_mem_alloc.h"

#define D3_VK_CHECK(expr)                                                                   \
    do {                                                                                    \
        VkResult r_ = (expr);                                                               \
        if (r_ != VK_SUCCESS) {                                                             \
            d3::gfx::logf("Vulkan error %d at %s:%d: %s", int(r_), __FILE__, __LINE__, #expr); \
            d3::gfx::fatal("Vulkan call failed");                                           \
        }                                                                                   \
    } while (0)

namespace d3::gfx {

void logf(const char* fmt, ...);
[[noreturn]] void fatal(const char* msg);

struct ContextDesc {
    std::vector<const char*> instanceExtensions;  // e.g. surface extensions from the platform
    bool validation = false;
    bool needSwapchain = true;
    // Request hardware ray tracing (acceleration structures + ray query and/or the ray
    // tracing pipeline). Enabled only if the whole extension set and its features are
    // present; otherwise Context::rt stays cleared and the renderer uses raster only.
    bool rayTracing = false;
};

// What ray tracing the device was created with (all false = raster only).
struct RtCaps {
    bool query = false;     // VK_KHR_ray_query (compute backend)
    bool pipeline = false;  // VK_KHR_ray_tracing_pipeline (raygen/miss/closest-hit backend)
    bool any() const { return query || pipeline; }
    uint32_t handleSize = 0, handleAlignment = 0, baseAlignment = 0;  // shader binding table
    uint32_t scratchAlignment = 256;
    std::string reason;  // why RT is unavailable (empty when available)
};

// Ray tracing entry points, loaded with vkGetDeviceProcAddr (Android's loader does not
// export them).
struct RtFunctions {
    PFN_vkGetBufferDeviceAddressKHR getBufferDeviceAddress = nullptr;
    PFN_vkCreateAccelerationStructureKHR createAccelerationStructure = nullptr;
    PFN_vkDestroyAccelerationStructureKHR destroyAccelerationStructure = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR getAccelerationStructureBuildSizes = nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR cmdBuildAccelerationStructures = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR getAccelerationStructureDeviceAddress = nullptr;
    PFN_vkCreateRayTracingPipelinesKHR createRayTracingPipelines = nullptr;
    PFN_vkGetRayTracingShaderGroupHandlesKHR getRayTracingShaderGroupHandles = nullptr;
    PFN_vkCmdTraceRaysKHR cmdTraceRays = nullptr;
};

// Validation messages seen so far (errors / warnings), for automated checks.
uint32_t validationErrorCount();
uint32_t validationWarningCount();

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0;
    uint32_t depth = 1, mips = 1;
};

// Images beyond a plain 2D target.
struct ImageDesc {
    uint32_t width = 1, height = 1, depth = 1;  // depth > 1: a 3D image
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageUsageFlags usage = 0;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    uint32_t mips = 1;
    bool cube = false;                          // six layers, seen as a cube map
};

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

class Context {
public:
    bool init(const ContextDesc& desc);
    void shutdown();

    // Picks a queue family that supports graphics + compute (+ present on `surface`).
    bool selectQueue(VkSurfaceKHR surface);

    Image createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    Image createImage(const ImageDesc& d);
    void destroyImage(Image& img);
    Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
    // Like createBuffer, but returns the error instead of aborting (optional features that
    // must fall back cleanly, e.g. ray tracing on out-of-memory). size 0 fails.
    VkResult tryCreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible, Buffer& out);
    void destroyBuffer(Buffer& b);
    // Upload through a staging buffer, blocking.
    void uploadBuffer(Buffer& dst, const void* data, VkDeviceSize size);
    void uploadImage(Image& dst, const void* data, VkDeviceSize size, VkImageLayout finalLayout);

    VkCommandBuffer beginOneShot();
    void endOneShot(VkCommandBuffer cmd);

    // Device address of a buffer (ray tracing only: needs bufferDeviceAddress).
    VkDeviceAddress bufferAddress(const Buffer& b) const;

    VkShaderModule shaderModule(const uint32_t* code, size_t bytes);
    bool formatSupports(VkFormat fmt, VkFormatFeatureFlags features) const;
    VkFormat pickDepthFormat() const;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VmaAllocator allocator = nullptr;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties props{};
    uint32_t apiVersion = VK_API_VERSION_1_1;
    std::string deviceName;
    RtCaps rt;
    RtFunctions rtfn;
    bool timestamps = false;      // graphics queue supports timestamps
    float timestampPeriod = 1.0f; // ns per tick
    bool float16 = false;         // shaderFloat16: 16 bit arithmetic in shaders
    bool storeOpNone = false;     // VK_EXT_load_store_op_none: a pass that only reads its depth need not write it back

private:
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    bool needSwapchain_ = true;
    bool wantRt_ = false;
    bool deviceCreated_ = false;
    bool createDevice();
    bool createDeviceWith(bool tryRt);
};

// Global memory barrier between everything before and after (cheap enough at pass
// boundaries; keeps v0.1 synchronisation obviously correct).
void fullBarrier(VkCommandBuffer cmd, VkPipelineStageFlags stages = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
void imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
                  VkPipelineStageFlags stages = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
// Everything that makes or reads images, but not the vertex work: a tile renderer sorts the triangles of the next pass while
// it still draws this one. Right wherever vertex shaders read only what the CPU wrote, and no rays are traced.
constexpr VkPipelineStageFlags kImageStages =
    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;

}  // namespace d3::gfx
