#include "d3/graphics/swapchain.h"

#include <chrono>
#include <algorithm>

namespace d3::gfx {

bool Swapchain::create(Context& ctx, VkSurfaceKHR surface, uint32_t width, uint32_t height) {
    ctx_ = &ctx;
    surface_ = surface;
    VkDevice dev = ctx.device;
    VkSurfaceCapabilitiesKHR caps;
    D3_VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx.physical, surface, &caps));
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical, surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical, surface, &n, formats.data());
    // UNORM on purpose: the post pass encodes sRGB itself, so ImGui colours stay correct.
    VkSurfaceFormatKHR chosen = formats[0];
    for (auto& f : formats)
        if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            chosen = f;
            break;
        }
    format = chosen.format;

    extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFu) {
        extent.width = std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    // Rotated displays (Android): let the compositor rotate (identity pre-transform), so
    // the image is always the size and orientation of the window. Rendering pre-rotated
    // saves the compositor a pass on some devices, but a mismatch between the extent and
    // the transform shows up as a stretched picture and misplaced touches; correctness first.
    VkSurfaceTransformFlagBitsKHR pre = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    transform = 0;
    if (!(caps.supportedTransforms & pre)) {
        // No choice: draw rotated ourselves, into an image with swapped sides.
        pre = caps.currentTransform;
        if (pre & VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR) transform = 1;
        else if (pre & VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR) transform = 2;
        else if (pre & VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR) transform = 3;
        if (transform == 1 || transform == 3) std::swap(extent.width, extent.height);
    }
    createdTransform_ = caps.currentTransform;
    createdCurrentExtent_ = caps.currentExtent;

    uint32_t count = std::max(3u, caps.minImageCount);
    if (caps.maxImageCount) count = std::min(count, caps.maxImageCount);
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & alpha)) alpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;

    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = surface;
    ci.minImageCount = count;
    ci.imageFormat = chosen.format;
    ci.imageColorSpace = chosen.colorSpace;
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = pre;
    ci.compositeAlpha = alpha;
    ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = handle;
    VkSwapchainKHR sc;
    if (vkCreateSwapchainKHR(dev, &ci, nullptr, &sc) != VK_SUCCESS) return false;
    // Retire the old one.
    const bool hadHidden = hidden();
    destroyHidden();
    for (VkImageView v : views) vkDestroyImageView(dev, v, nullptr);
    views.clear();
    if (handle) vkDestroySwapchainKHR(dev, handle, nullptr);
    handle = sc;
    ++builds;

    vkGetSwapchainImagesKHR(dev, handle, &n, nullptr);
    images.resize(n);
    vkGetSwapchainImagesKHR(dev, handle, &n, images.data());
    for (VkImage img : images) {
        VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vci.image = img;
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = format;
        vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageView v;
        D3_VK_CHECK(vkCreateImageView(dev, &vci, nullptr, &v));
        views.push_back(v);
    }
    if (hadHidden) createHidden();
    for (VkSemaphore s : rendered_) vkDestroySemaphore(dev, s, nullptr);
    rendered_.resize(images.size());
    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (auto& s : rendered_) D3_VK_CHECK(vkCreateSemaphore(dev, &sci, nullptr, &s));

    if (!syncCreated_) {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = ctx.pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = kFrames * 2;
        D3_VK_CHECK(vkAllocateCommandBuffers(dev, &ai, cmds_.data()));
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (int i = 0; i < kFrames; ++i) {
            D3_VK_CHECK(vkCreateFence(dev, &fci, nullptr, &fences_[i]));
            D3_VK_CHECK(vkCreateSemaphore(dev, &sci, nullptr, &acquired_[i]));
        }
        syncCreated_ = true;
    }
    logf("Swapchain %ux%u (surface %ux%u), %zu images, transform %d (current 0x%x)", extent.width, extent.height,
         caps.currentExtent.width, caps.currentExtent.height, images.size(), transform, unsigned(caps.currentTransform));
    return true;
}

void Swapchain::createHidden() {
    hidden_ = ctx_->createImage(extent.width, extent.height, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    views.push_back(hidden_.view);
}

void Swapchain::destroyHidden() {
    if (!hidden()) return;
    if (!views.empty()) views.pop_back();
    ctx_->destroyImage(hidden_);
    hidden_ = Image{};
}

void Swapchain::setHidden(bool on) {
    if (!ctx_ || !handle || on == hidden()) return;
    vkDeviceWaitIdle(ctx_->device);
    if (on) createHidden();
    else destroyHidden();
}

bool Swapchain::surfaceChanged() const {
    if (!ctx_ || !handle) return false;
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx_->physical, surface_, &caps) != VK_SUCCESS) return false;
    return caps.currentTransform != createdTransform_ || caps.currentExtent.width != createdCurrentExtent_.width ||
           caps.currentExtent.height != createdCurrentExtent_.height;
}

void Swapchain::destroy() {
    if (!ctx_) return;
    VkDevice dev = ctx_->device;
    vkDeviceWaitIdle(dev);
    destroyHidden();
    for (VkImageView v : views) vkDestroyImageView(dev, v, nullptr);
    views.clear();
    for (VkSemaphore s : rendered_) vkDestroySemaphore(dev, s, nullptr);
    rendered_.clear();
    if (handle) vkDestroySwapchainKHR(dev, handle, nullptr);
    handle = VK_NULL_HANDLE;
    if (syncCreated_) {
        for (int i = 0; i < kFrames; ++i) {
            vkDestroyFence(dev, fences_[i], nullptr);
            vkDestroySemaphore(dev, acquired_[i], nullptr);
        }
        vkFreeCommandBuffers(dev, ctx_->pool, kFrames * 2, cmds_.data());
        syncCreated_ = false;
    }
}

bool Swapchain::acquire(uint32_t& imageIndex, VkCommandBuffer& cmd, uint32_t& slot, bool hide) {
    VkDevice dev = ctx_->device;
    const auto t0 = std::chrono::steady_clock::now();
    vkWaitForFences(dev, 1, &fences_[slot_], VK_TRUE, UINT64_MAX);
    const auto t1 = std::chrono::steady_clock::now();
    gpuWaitMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
    hide_ = hide && hidden();
    VkResult r = VK_SUCCESS;
    if (hide_) image_ = uint32_t(images.size());
    else r = vkAcquireNextImageKHR(dev, handle, UINT64_MAX, acquired_[slot_], VK_NULL_HANDLE, &image_);
    imageWaitMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t1).count();
    if (r == VK_ERROR_OUT_OF_DATE_KHR) return false;
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) D3_VK_CHECK(r);
    vkResetFences(dev, 1, &fences_[slot_]);
    cmd = cmds_[slot_ * 2];
    outputCmd = cmds_[slot_ * 2 + 1];
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    for (VkCommandBuffer c : {cmd, outputCmd}) {
        vkResetCommandBuffer(c, 0);
        vkBeginCommandBuffer(c, &bi);
    }
    imageIndex = image_;
    slot = slot_;
    return true;
}

bool Swapchain::submitAndPresent() {
    const auto t0 = std::chrono::steady_clock::now();
    const VkCommandBuffer* cmds = &cmds_[slot_ * 2];
    vkEndCommandBuffer(cmds[0]);
    vkEndCommandBuffer(cmds[1]);
    // The scene draws into images of its own and need not wait until the display lets go of the acquired one.
    const VkPipelineStageFlags wait = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo si[2] = {{VK_STRUCTURE_TYPE_SUBMIT_INFO}, {VK_STRUCTURE_TYPE_SUBMIT_INFO}};
    for (int i = 0; i < 2; ++i) {
        si[i].commandBufferCount = 1;
        si[i].pCommandBuffers = &cmds[i];
    }
    if (!hide_) {
        si[1].waitSemaphoreCount = 1;
        si[1].pWaitSemaphores = &acquired_[slot_];
        si[1].pWaitDstStageMask = &wait;
        si[1].signalSemaphoreCount = 1;
        si[1].pSignalSemaphores = &rendered_[image_];
    }
    D3_VK_CHECK(vkQueueSubmit(ctx_->queue, 2, si, fences_[slot_]));
    if (hide_) {
        slot_ = (slot_ + 1) % kFrames;
        submitMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return true;
    }
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &rendered_[image_];
    pi.swapchainCount = 1;
    pi.pSwapchains = &handle;
    pi.pImageIndices = &image_;
    VkResult r = vkQueuePresentKHR(ctx_->queue, &pi);
    slot_ = (slot_ + 1) % kFrames;
    submitMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    // SUBOPTIMAL is no reason for a new swapchain: Android answers it to every single frame while the display is rotated
    // and the compositor does the rotating, as it does here (create() asks for the identity transform):
    // https://android.googlesource.com/platform/frameworks/native/+/refs/heads/main/vulkan/libvulkan/swapchain.cpp
    // A real change of the surface is found by surfaceChanged().
    return r != VK_ERROR_OUT_OF_DATE_KHR;
}

}  // namespace d3::gfx
