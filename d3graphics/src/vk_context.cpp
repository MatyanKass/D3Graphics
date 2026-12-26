#include "d3/graphics/vk_context.h"

#include <algorithm>
#include <atomic>
#include <type_traits>
#include <cstdarg>
#include <cstdlib>
#include <cstring>

#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace d3::gfx {

void logf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "D3Graphics", "%s", buf);
#else
    std::fprintf(stderr, "[d3] %s\n", buf);
#endif
}

void fatal(const char* msg) {
    logf("FATAL: %s", msg);
    std::abort();
}

static std::atomic<uint32_t> g_validationErrors{0}, g_validationWarnings{0};
uint32_t validationErrorCount() { return g_validationErrors.load(); }
uint32_t validationWarningCount() { return g_validationWarnings.load(); }

static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                    VkDebugUtilsMessageTypeFlagsEXT,
                                                    const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ++g_validationErrors;
    else if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) ++g_validationWarnings;
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) logf("[validation] %s", data->pMessage);
    return VK_FALSE;
}

bool Context::init(const ContextDesc& desc) {
    needSwapchain_ = desc.needSwapchain;
    wantRt_ = desc.rayTracing;
    uint32_t loaderVersion = VK_API_VERSION_1_0;
    auto enumVersion = (PFN_vkEnumerateInstanceVersion)vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion");
    if (enumVersion) enumVersion(&loaderVersion);
    if (loaderVersion < VK_API_VERSION_1_1) {
        logf("Vulkan 1.1 is required, loader reports %u.%u", VK_VERSION_MAJOR(loaderVersion), VK_VERSION_MINOR(loaderVersion));
        return false;
    }

    std::vector<const char*> exts = desc.instanceExtensions;
    std::vector<const char*> layers;
    bool validation = desc.validation;
    if (validation) {
        uint32_t n = 0;
        vkEnumerateInstanceLayerProperties(&n, nullptr);
        std::vector<VkLayerProperties> lp(n);
        vkEnumerateInstanceLayerProperties(&n, lp.data());
        bool found = false;
        for (auto& l : lp) found |= std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0;
        if (found) {
            layers.push_back("VK_LAYER_KHRONOS_validation");
            exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        } else {
            validation = false;
        }
    }

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "D3Graphics";
    app.pEngineName = "D3Graphics";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = uint32_t(exts.size());
    ici.ppEnabledExtensionNames = exts.data();
    ici.enabledLayerCount = uint32_t(layers.size());
    ici.ppEnabledLayerNames = layers.data();
    if (vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS) {
        logf("vkCreateInstance failed");
        return false;
    }
    if (validation) {
        auto create = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
        VkDebugUtilsMessengerCreateInfoEXT mci{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        mci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mci.pfnUserCallback = debugCallback;
        if (create) create(instance, &mci, nullptr, &messenger_);
    }

    uint32_t n = 0;
    vkEnumeratePhysicalDevices(instance, &n, nullptr);
    if (n == 0) {
        logf("No Vulkan devices");
        return false;
    }
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(instance, &n, devs.data());
    // Prefer discrete > integrated > anything.
    int best = -1, bestScore = -1;
    for (uint32_t i = 0; i < n; ++i) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(devs[i], &p);
        if (p.apiVersion < VK_API_VERSION_1_1) continue;
        int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3
                    : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
        if (score > bestScore) { bestScore = score; best = int(i); }
    }
    if (best < 0) {
        logf("No Vulkan 1.1 device");
        return false;
    }
    physical = devs[best];
    vkGetPhysicalDeviceProperties(physical, &props);
    deviceName = props.deviceName;
    logf("GPU: %s, Vulkan %u.%u.%u", props.deviceName, VK_VERSION_MAJOR(props.apiVersion),
         VK_VERSION_MINOR(props.apiVersion), VK_VERSION_PATCH(props.apiVersion));
    return true;
}

bool Context::selectQueue(VkSurfaceKHR surface) {
    if (deviceCreated_) return true;
    uint32_t n = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, nullptr);
    std::vector<VkQueueFamilyProperties> q(n);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, q.data());
    for (uint32_t i = 0; i < n; ++i) {
        bool gfx = (q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (q[i].queueFlags & VK_QUEUE_COMPUTE_BIT);
        VkBool32 present = VK_TRUE;
        if (surface) vkGetPhysicalDeviceSurfaceSupportKHR(physical, i, surface, &present);
        if (gfx && present) {
            queueFamily = i;
            return createDevice();
        }
    }
    logf("No graphics+compute(+present) queue");
    return false;
}

bool Context::createDevice() {
    {
        uint32_t n = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, nullptr);
        std::vector<VkQueueFamilyProperties> q(n);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, q.data());
        timestamps = queueFamily < n && q[queueFamily].timestampValidBits > 0 && props.limits.timestampComputeAndGraphics;
        timestampPeriod = props.limits.timestampPeriod;
    }
    if (wantRt_ && createDeviceWith(true)) return true;
    if (wantRt_) logf("RT: device creation with ray tracing failed, retrying without it");
    rt = RtCaps{};
    rt.reason = wantRt_ ? "device creation with ray tracing failed" : "not requested";
    return createDeviceWith(false);
}

static bool hasExt(const std::vector<VkExtensionProperties>& list, const char* name) {
    for (const auto& e : list)
        if (std::strcmp(e.extensionName, name) == 0) return true;
    return false;
}

bool Context::createDeviceWith(bool tryRt) {
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    std::vector<const char*> exts;
    if (needSwapchain_) exts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    VkPhysicalDeviceShaderFloat16Int8Features f16{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES};
    {
        uint32_t n = 0;
        vkEnumerateDeviceExtensionProperties(physical, nullptr, &n, nullptr);
        std::vector<VkExtensionProperties> avail(n);
        vkEnumerateDeviceExtensionProperties(physical, nullptr, &n, avail.data());
        storeOpNone = hasExt(avail, "VK_EXT_load_store_op_none");
        if (storeOpNone) exts.push_back("VK_EXT_load_store_op_none");
        float16 = false;
        if (hasExt(avail, "VK_KHR_shader_float16_int8")) {
            VkPhysicalDeviceFeatures2 q{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
            q.pNext = &f16;
            vkGetPhysicalDeviceFeatures2(physical, &q);
            float16 = f16.shaderFloat16;
            f16.shaderInt8 = VK_FALSE;
            if (float16) exts.push_back("VK_KHR_shader_float16_int8");
        }
    }
    VkPhysicalDeviceFeatures supported{};
    vkGetPhysicalDeviceFeatures(physical, &supported);
    VkPhysicalDeviceFeatures feats{};
    feats.samplerAnisotropy = supported.samplerAnisotropy;
    // Fragment shaders see the writable exposure buffer (common.glsl); the spec requires
    // this feature for that even when they only read it.
    feats.fragmentStoresAndAtomics = supported.fragmentStoresAndAtomics;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;

    // Ray tracing: the whole set or nothing.
    RtCaps caps;
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    VkPhysicalDeviceBufferDeviceAddressFeaturesKHR bda{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES_KHR};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR asf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    VkPhysicalDeviceRayTracingPipelineFeaturesKHR rtpf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR};
    VkPhysicalDeviceRayQueryFeaturesKHR rqf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    bool rtOn = false;
    if (tryRt) {
        uint32_t n = 0;
        vkEnumerateDeviceExtensionProperties(physical, nullptr, &n, nullptr);
        std::vector<VkExtensionProperties> avail(n);
        vkEnumerateDeviceExtensionProperties(physical, nullptr, &n, avail.data());
        const char* base[] = {VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
                              VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME, VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME,
                              VK_KHR_SPIRV_1_4_EXTENSION_NAME, VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME};
        std::string missing;
        for (const char* e : base)
            if (!hasExt(avail, e)) missing += std::string(missing.empty() ? "" : ", ") + e;
        bool hasQuery = hasExt(avail, VK_KHR_RAY_QUERY_EXTENSION_NAME);
        bool hasPipe = hasExt(avail, VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME);
        if (!missing.empty()) {
            rt.reason = "missing " + missing;
        } else if (!hasQuery && !hasPipe) {
            rt.reason = "neither VK_KHR_ray_query nor VK_KHR_ray_tracing_pipeline";
        } else {
            // Ask which features are really there.
            f2.pNext = &bda;
            bda.pNext = &asf;
            void** tail = &asf.pNext;
            if (hasPipe) { *tail = &rtpf; tail = &rtpf.pNext; }
            if (hasQuery) { *tail = &rqf; tail = &rqf.pNext; }
            vkGetPhysicalDeviceFeatures2(physical, &f2);
            caps.pipeline = hasPipe && rtpf.rayTracingPipeline;
            caps.query = hasQuery && rqf.rayQuery;
            if (!bda.bufferDeviceAddress || !asf.accelerationStructure || !caps.any()) {
                rt.reason = "ray tracing features reported false";
            } else {
                rtOn = true;
                for (const char* e : base) exts.push_back(e);
                if (caps.pipeline) exts.push_back(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME);
                if (caps.query) exts.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
                // Enable exactly what is used.
                VkPhysicalDeviceBufferDeviceAddressFeaturesKHR bda2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES_KHR};
                bda2.bufferDeviceAddress = VK_TRUE;
                bda = bda2;
                VkPhysicalDeviceAccelerationStructureFeaturesKHR as2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
                as2.accelerationStructure = VK_TRUE;
                asf = as2;
                VkPhysicalDeviceRayTracingPipelineFeaturesKHR p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR};
                p2.rayTracingPipeline = VK_TRUE;
                rtpf = p2;
                VkPhysicalDeviceRayQueryFeaturesKHR q2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
                q2.rayQuery = VK_TRUE;
                rqf = q2;
                f2 = VkPhysicalDeviceFeatures2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
                f2.features = feats;
                f2.pNext = &bda;
                bda.pNext = &asf;
                tail = &asf.pNext;
                if (caps.pipeline) { *tail = &rtpf; tail = &rtpf.pNext; }
                if (caps.query) { *tail = &rqf; tail = &rqf.pNext; }
                *tail = nullptr;
            }
        }
        if (!rtOn) logf("RT: unavailable (%s)", rt.reason.c_str());
    }
    dci.enabledExtensionCount = uint32_t(exts.size());
    dci.ppEnabledExtensionNames = exts.data();
    if (rtOn) dci.pNext = &f2;
    else dci.pEnabledFeatures = &feats;
    if (float16) {
        f16.pNext = const_cast<void*>(dci.pNext);
        dci.pNext = &f16;
    }
    if (vkCreateDevice(physical, &dci, nullptr, &device) != VK_SUCCESS) {
        device = VK_NULL_HANDLE;
        if (!tryRt) logf("vkCreateDevice failed");
        return false;
    }
    vkGetDeviceQueue(device, queueFamily, 0, &queue);

    if (rtOn) {
        auto load = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(vkGetDeviceProcAddr(device, name));
            return fn != nullptr;
        };
        bool ok = load(rtfn.getBufferDeviceAddress, "vkGetBufferDeviceAddressKHR") &&
                  load(rtfn.createAccelerationStructure, "vkCreateAccelerationStructureKHR") &&
                  load(rtfn.destroyAccelerationStructure, "vkDestroyAccelerationStructureKHR") &&
                  load(rtfn.getAccelerationStructureBuildSizes, "vkGetAccelerationStructureBuildSizesKHR") &&
                  load(rtfn.cmdBuildAccelerationStructures, "vkCmdBuildAccelerationStructuresKHR") &&
                  load(rtfn.getAccelerationStructureDeviceAddress, "vkGetAccelerationStructureDeviceAddressKHR");
        if (ok && caps.pipeline)
            caps.pipeline = load(rtfn.createRayTracingPipelines, "vkCreateRayTracingPipelinesKHR") &&
                            load(rtfn.getRayTracingShaderGroupHandles, "vkGetRayTracingShaderGroupHandlesKHR") &&
                            load(rtfn.cmdTraceRays, "vkCmdTraceRaysKHR");
        if (ok && caps.any()) {
            VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
            VkPhysicalDeviceRayTracingPipelinePropertiesKHR rpp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR};
            VkPhysicalDeviceAccelerationStructurePropertiesKHR asp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
            p2.pNext = &asp;
            if (caps.pipeline) asp.pNext = &rpp;
            vkGetPhysicalDeviceProperties2(physical, &p2);
            caps.scratchAlignment = std::max(1u, asp.minAccelerationStructureScratchOffsetAlignment);
            caps.handleSize = rpp.shaderGroupHandleSize;
            caps.handleAlignment = std::max(1u, rpp.shaderGroupHandleAlignment);
            caps.baseAlignment = std::max(1u, rpp.shaderGroupBaseAlignment);
            rt = caps;
            logf("RT: device has ray query %s, ray tracing pipeline %s", rt.query ? "yes" : "no", rt.pipeline ? "yes" : "no");
        } else {
            rt = RtCaps{};
            rt.reason = "ray tracing entry points missing";
            rtfn = RtFunctions{};
            logf("RT: unavailable (%s)", rt.reason.c_str());
        }
    }

    VmaVulkanFunctions vf{};
    vf.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vf.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo aci{};
    aci.pVulkanFunctions = &vf;
    aci.physicalDevice = physical;
    aci.device = device;
    aci.instance = instance;
    aci.vulkanApiVersion = VK_API_VERSION_1_1;
    if (rtOn) aci.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    D3_VK_CHECK(vmaCreateAllocator(&aci, &allocator));

    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = queueFamily;
    D3_VK_CHECK(vkCreateCommandPool(device, &pci, nullptr, &pool));
    deviceCreated_ = true;
    return true;
}

void Context::shutdown() {
    if (device) {
        vkDeviceWaitIdle(device);
        if (pool) vkDestroyCommandPool(device, pool, nullptr);
        if (allocator) vmaDestroyAllocator(allocator);
        vkDestroyDevice(device, nullptr);
    }
    if (messenger_) {
        auto destroy = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
        if (destroy) destroy(instance, messenger_, nullptr);
    }
    if (instance) vkDestroyInstance(instance, nullptr);
    *this = Context{};
}

Image Context::createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    ImageDesc d;
    d.width = w;
    d.height = h;
    d.format = fmt;
    d.usage = usage;
    d.aspect = aspect;
    return createImage(d);
}

Image Context::createImage(const ImageDesc& d) {
    Image img;
    img.format = d.format;
    img.width = d.width;
    img.height = d.height;
    img.depth = d.depth;
    img.mips = d.mips;
    const uint32_t layers = d.cube ? 6 : 1;
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.flags = d.cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    ici.imageType = d.depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    ici.format = d.format;
    ici.extent = {d.width, d.height, d.depth};
    ici.mipLevels = d.mips;
    ici.arrayLayers = layers;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = d.usage;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    D3_VK_CHECK(vmaCreateImage(allocator, &ici, &aci, &img.image, &img.alloc, nullptr));
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = img.image;
    vci.viewType = d.cube ? VK_IMAGE_VIEW_TYPE_CUBE : (d.depth > 1 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D);
    vci.format = d.format;
    vci.subresourceRange = {d.aspect, 0, d.mips, 0, layers};
    D3_VK_CHECK(vkCreateImageView(device, &vci, nullptr, &img.view));
    return img;
}

void Context::destroyImage(Image& img) {
    if (img.view) vkDestroyImageView(device, img.view, nullptr);
    if (img.image) vmaDestroyImage(allocator, img.image, img.alloc);
    img = Image{};
}

Buffer Context::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible) {
    Buffer b;
    b.size = size;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    VmaAllocationInfo info{};
    if (hostVisible) {
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    }
    D3_VK_CHECK(vmaCreateBuffer(allocator, &bci, &aci, &b.buffer, &b.alloc, &info));
    b.mapped = info.pMappedData;
    return b;
}

VkResult Context::tryCreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible, Buffer& out) {
    out = Buffer{};
    if (size == 0) return VK_ERROR_INITIALIZATION_FAILED;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    if (hostVisible) aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    VkResult r = vmaCreateBuffer(allocator, &bci, &aci, &out.buffer, &out.alloc, &info);
    if (r != VK_SUCCESS) {
        out = Buffer{};
        return r;
    }
    out.size = size;
    out.mapped = info.pMappedData;
    return VK_SUCCESS;
}

void Context::destroyBuffer(Buffer& b) {
    if (b.buffer) vmaDestroyBuffer(allocator, b.buffer, b.alloc);
    b = Buffer{};
}

VkCommandBuffer Context::beginOneShot() {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    D3_VK_CHECK(vkAllocateCommandBuffers(device, &ai, &cmd));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    return cmd;
}

void Context::endOneShot(VkCommandBuffer cmd) {
    vkEndCommandBuffer(cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    D3_VK_CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
    vkQueueWaitIdle(queue);
    vkFreeCommandBuffers(device, pool, 1, &cmd);
}

void Context::uploadBuffer(Buffer& dst, const void* data, VkDeviceSize size) {
    Buffer staging = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    std::memcpy(staging.mapped, data, size);
    vmaFlushAllocation(allocator, staging.alloc, 0, VK_WHOLE_SIZE);
    VkCommandBuffer cmd = beginOneShot();
    VkBufferCopy region{0, 0, size};
    vkCmdCopyBuffer(cmd, staging.buffer, dst.buffer, 1, &region);
    endOneShot(cmd);
    destroyBuffer(staging);
}

void Context::uploadImage(Image& dst, const void* data, VkDeviceSize size, VkImageLayout finalLayout) {
    Buffer staging = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    std::memcpy(staging.mapped, data, size);
    vmaFlushAllocation(allocator, staging.alloc, 0, VK_WHOLE_SIZE);
    VkCommandBuffer cmd = beginOneShot();
    imageBarrier(cmd, dst.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {dst.width, dst.height, 1};
    vkCmdCopyBufferToImage(cmd, staging.buffer, dst.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    imageBarrier(cmd, dst.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, finalLayout);
    endOneShot(cmd);
    destroyBuffer(staging);
}

VkDeviceAddress Context::bufferAddress(const Buffer& b) const {
    if (!rtfn.getBufferDeviceAddress || !b.buffer) return 0;
    VkBufferDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO_KHR};
    ai.buffer = b.buffer;
    return rtfn.getBufferDeviceAddress(device, &ai);
}

VkShaderModule Context::shaderModule(const uint32_t* code, size_t bytes) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m;
    D3_VK_CHECK(vkCreateShaderModule(device, &ci, nullptr, &m));
    return m;
}

bool Context::formatSupports(VkFormat fmt, VkFormatFeatureFlags features) const {
    VkFormatProperties p;
    vkGetPhysicalDeviceFormatProperties(physical, fmt, &p);
    return (p.optimalTilingFeatures & features) == features;
}

VkFormat Context::pickDepthFormat() const {
    const VkFormat cands[] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D16_UNORM};
    for (VkFormat f : cands)
        if (formatSupports(f, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) return f;
    return VK_FORMAT_D16_UNORM;
}

void fullBarrier(VkCommandBuffer cmd, VkPipelineStageFlags stages) {
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, stages, stages, 0, 1, &mb, 0,
                         nullptr, 0, nullptr);
}

void imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags stages) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
    vkCmdPipelineBarrier(cmd, stages, stages, 0, 0, nullptr, 0,
                         nullptr, 1, &b);
}

}  // namespace d3::gfx
