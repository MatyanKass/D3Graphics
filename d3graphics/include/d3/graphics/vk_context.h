// Thin Vulkan layer: instance/device creation, memory (VMA), small helpers.
#pragma once

#include <vulkan/vulkan.h>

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
};

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0;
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
    void destroyImage(Image& img);
    Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
    void destroyBuffer(Buffer& b);
    // Upload through a staging buffer, blocking.
    void uploadBuffer(Buffer& dst, const void* data, VkDeviceSize size);
    void uploadImage(Image& dst, const void* data, VkDeviceSize size, VkImageLayout finalLayout);

    VkCommandBuffer beginOneShot();
    void endOneShot(VkCommandBuffer cmd);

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

private:
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    bool needSwapchain_ = true;
    bool deviceCreated_ = false;
    bool createDevice();
};

// Global memory barrier between everything before and after (cheap enough at pass
// boundaries; keeps v0.1 synchronisation obviously correct).
void fullBarrier(VkCommandBuffer cmd);
void imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to);

}  // namespace d3::gfx
