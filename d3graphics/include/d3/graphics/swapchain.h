// Swapchain + frame pacing shared by the desktop and Android front-ends.
#pragma once

#include <array>
#include <vector>

#include "d3/graphics/vk_context.h"

namespace d3::gfx {

class Swapchain {
public:
    static constexpr int kFrames = 2;

    // width/height: fallback when the surface does not report an extent.
    bool create(Context& ctx, VkSurfaceKHR surface, uint32_t width, uint32_t height);
    void destroy();

    // Returns false when the swapchain must be recreated.
    // hide: the frame goes into the hidden image, waits for no display and is not presented.
    bool acquire(uint32_t& imageIndex, VkCommandBuffer& cmd, uint32_t& slot, bool hide = false);
    bool submitAndPresent();
    // True when the surface rotation or size no longer matches the swapchain (Android
    // rotates the display after the window is created; not every driver reports it as
    // SUBOPTIMAL). Cheap enough to call once per frame.
    bool surfaceChanged() const;
    // One more image, for frames that nobody sees: only the display holds back a frame that is shown, so without it one
    // learns what the device can do. It is the last of `views`, whose number changes here: hand them on again.
    void setHidden(bool on);
    bool hidden() const { return hidden_.image != VK_NULL_HANDLE; }

    VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D extent{};
    // For what draws into the acquired image, and nothing else; begun by acquire(). It alone waits for the image, the
    // commands of acquire() start at once.
    VkCommandBuffer outputCmd = VK_NULL_HANDLE;
    int transform = 0;  // 0 identity, 1 rot90, 2 rot180, 3 rot270
    std::vector<VkImage> images;
    std::vector<VkImageView> views;  // of the images, then of the hidden one if there is one
    VkSwapchainKHR handle = VK_NULL_HANDLE;
    // Of the last frame, ms: waiting for the card to finish an earlier frame, for a free image, and handing the frame over.
    float gpuWaitMs = 0, imageWaitMs = 0, submitMs = 0;
    unsigned builds = 0;  // times create() made a swapchain

private:
    Context* ctx_ = nullptr;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSurfaceTransformFlagBitsKHR createdTransform_ = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkExtent2D createdCurrentExtent_{};
    std::array<VkCommandBuffer, kFrames * 2> cmds_{};  // per frame: the scene, the output
    std::array<VkFence, kFrames> fences_{};
    std::array<VkSemaphore, kFrames> acquired_{};
    std::vector<VkSemaphore> rendered_;  // per swapchain image
    uint32_t slot_ = 0, image_ = 0;
    bool syncCreated_ = false;
    Image hidden_{};
    bool hide_ = false;  // the frame between acquire() and submitAndPresent()
    void createHidden();
    void destroyHidden();
};

}  // namespace d3::gfx
