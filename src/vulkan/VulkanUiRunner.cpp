// CyVitryx - src/vulkan/VulkanUiRunner.cpp
// Headless Vulkan 1.3 offscreen runner validating Slang UI shaders (SDF + MSDF + Kawase BackdropBlur + Custom Material).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "vulkan/VulkanUiRunner.h"

#include <volk.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace cyvitryx::vk {

namespace {

struct ValidationState {
    u32 errors = 0;
    u32 warnings = 0;
};

static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                    VkDebugUtilsMessageTypeFlagsEXT /*type*/,
                                                    const VkDebugUtilsMessengerCallbackDataEXT* data, void* userData) {
    auto* state = static_cast<ValidationState*>(userData);
    if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0) {
        ++state->errors;
        std::fprintf(stderr, "[VVL ERROR] %s\n", data && data->pMessage ? data->pMessage : "(null)");
    } else if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) != 0) {
        ++state->warnings;
        std::fprintf(stderr, "[VVL WARN] %s\n", data && data->pMessage ? data->pMessage : "(null)");
    }
    return VK_FALSE;
}

static bool loadSpvFile(const std::string& path, std::vector<u32>& outWords) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const std::streamsize sz = f.tellg();
    if (sz <= 0 || (sz % 4) != 0) return false;
    f.seekg(0, std::ios::beg);
    outWords.resize(static_cast<usize>(sz) / 4u);
    return static_cast<bool>(f.read(reinterpret_cast<char*>(outWords.data()), sz));
}

static u32 findMemoryType(const VkPhysicalDeviceMemoryProperties& props, u32 typeBits, VkMemoryPropertyFlags flags) {
    for (u32 i = 0; i < props.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) != 0 && (props.memoryTypes[i].propertyFlags & flags) == flags) {
            return i;
        }
    }
    return ~0u;
}

struct GpuBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;

    bool create(VkDevice dev, const VkPhysicalDeviceMemoryProperties& memProps, VkDeviceSize byteSize,
                VkBufferUsageFlags usage, VkMemoryPropertyFlags props) {
        size = byteSize > 0 ? byteSize : 16;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = size;
        bi.usage = usage;
        bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer(dev, &bi, nullptr, &buffer) != VK_SUCCESS) return false;

        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(dev, buffer, &req);
        const u32 memIdx = findMemoryType(memProps, req.memoryTypeBits, props);
        if (memIdx == ~0u) return false;

        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memIdx;
        if (vkAllocateMemory(dev, &ai, nullptr, &memory) != VK_SUCCESS) return false;
        return vkBindBufferMemory(dev, buffer, memory, 0) == VK_SUCCESS;
    }

    bool upload(VkDevice dev, const void* src, usize byteSize) {
        if (!src || byteSize == 0) return true;
        void* mapped = nullptr;
        if (vkMapMemory(dev, memory, 0, size, 0, &mapped) != VK_SUCCESS) return false;
        std::memcpy(mapped, src, byteSize);
        vkUnmapMemory(dev, memory);
        return true;
    }

    void destroy(VkDevice dev) {
        if (buffer) vkDestroyBuffer(dev, buffer, nullptr);
        if (memory) vkFreeMemory(dev, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
    }
};

struct GpuImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    u32 width = 0;
    u32 height = 0;

    bool create(VkDevice dev, const VkPhysicalDeviceMemoryProperties& memProps, u32 w, u32 h, VkImageUsageFlags usage) {
        width = w;
        height = h;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = VK_FORMAT_R8G8B8A8_UNORM;
        ii.extent = {w, h, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(dev, &ii, nullptr, &image) != VK_SUCCESS) return false;

        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(dev, image, &req);
        const u32 memIdx = findMemoryType(memProps, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (memIdx == ~0u) return false;

        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memIdx;
        if (vkAllocateMemory(dev, &ai, nullptr, &memory) != VK_SUCCESS) return false;
        if (vkBindImageMemory(dev, image, memory, 0) != VK_SUCCESS) return false;

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = VK_FORMAT_R8G8B8A8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        return vkCreateImageView(dev, &vi, nullptr, &view) == VK_SUCCESS;
    }

    void destroy(VkDevice dev) {
        if (view) vkDestroyImageView(dev, view, nullptr);
        if (image) vkDestroyImage(dev, image, nullptr);
        if (memory) vkFreeMemory(dev, memory, nullptr);
        view = VK_NULL_HANDLE;
        image = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
    }
};

static void transitionImage(VkCommandBuffer cmd, VkImage img, VkImageLayout oldLayout, VkImageLayout newLayout,
                            VkAccessFlags srcAccess, VkAccessFlags dstAccess, VkPipelineStageFlags srcStage,
                            VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = oldLayout;
    b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

struct KawasePush {
    float invDstW;
    float invDstH;
    float offsetPx;
    float saturation;
};

struct CompositePush {
    u32 primitiveCount;
    u32 clipCount;
    u32 materialCount;
    u32 reserved;
};

} // namespace

GpuUiRenderResult renderDrawListOffscreenVulkan(const GpuUiRenderRequest& req) {
    GpuUiRenderResult res{};
    if (!req.drawList || req.width == 0 || req.height == 0) {
        res.errorMessage = "Invalid render request";
        return res;
    }

    if (volkInitialize() != VK_SUCCESS) {
        res.errorMessage = "volkInitialize failed (no Vulkan loader available)";
        return res;
    }
    res.vulkanAvailable = true;

    // Load SPIR-V shaders
    std::vector<u32> downSpv, upSpv, compSpv;
    if (!loadSpvFile(req.spvDir + "/UiBackdropBlur.csKawaseDownsample.spv", downSpv) ||
        !loadSpvFile(req.spvDir + "/UiBackdropBlur.csKawaseUpsample.spv", upSpv) ||
        !loadSpvFile(req.spvDir + "/UiComposite.csUiComposite.spv", compSpv)) {
        res.errorMessage = "Failed to load compiled SPIR-V shaders from " + req.spvDir;
        return res;
    }

    // Check validation layer availability
    bool useValidation = false;
    if (req.enableValidation) {
        u32 layerCount = 0;
        vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
        std::vector<VkLayerProperties> layers(layerCount);
        vkEnumerateInstanceLayerProperties(&layerCount, layers.data());
        for (const auto& l : layers) {
            if (std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                useValidation = true;
                break;
            }
        }
    }

    // Check debug utils extension availability
    bool hasDebugUtils = false;
    {
        u32 extCount = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &extCount, nullptr);
        std::vector<VkExtensionProperties> exts(extCount);
        vkEnumerateInstanceExtensionProperties(nullptr, &extCount, exts.data());
        for (const auto& e : exts) {
            if (std::strcmp(e.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
                hasDebugUtils = true;
                break;
            }
        }
    }

    ValidationState valState{};
    VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    appInfo.pApplicationName = "CyVitryxGpuTest";
    appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
    appInfo.pEngineName = "CyVitryx";
    appInfo.engineVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_3;

    const char* validationLayers[] = {"VK_LAYER_KHRONOS_validation"};
    std::vector<const char*> instanceExts;
    if (useValidation && hasDebugUtils) {
        instanceExts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    VkInstanceCreateInfo instInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instInfo.pApplicationInfo = &appInfo;
    if (useValidation) {
        instInfo.enabledLayerCount = 1;
        instInfo.ppEnabledLayerNames = validationLayers;
    }
    instInfo.enabledExtensionCount = static_cast<u32>(instanceExts.size());
    instInfo.ppEnabledExtensionNames = instanceExts.data();

    VkDebugUtilsMessengerCreateInfoEXT dbgInfo{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    dbgInfo.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
    dbgInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    dbgInfo.pfnUserCallback = debugCallback;
    dbgInfo.pUserData = &valState;
    if (useValidation && hasDebugUtils) {
        instInfo.pNext = &dbgInfo;
    }

    VkInstance instance = VK_NULL_HANDLE;
    if (vkCreateInstance(&instInfo, nullptr, &instance) != VK_SUCCESS) {
        res.errorMessage = "vkCreateInstance failed";
        return res;
    }
    volkLoadInstance(instance);
    res.validationLayerActive = useValidation;

    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    if (useValidation && hasDebugUtils && vkCreateDebugUtilsMessengerEXT) {
        vkCreateDebugUtilsMessengerEXT(instance, &dbgInfo, nullptr, &messenger);
    }

    // Pick physical device with compute queue
    u32 physCount = 0;
    vkEnumeratePhysicalDevices(instance, &physCount, nullptr);
    if (physCount == 0) {
        res.errorMessage = "No Vulkan physical devices found";
        if (messenger && vkDestroyDebugUtilsMessengerEXT) vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        vkDestroyInstance(instance, nullptr);
        return res;
    }
    std::vector<VkPhysicalDevice> physDevs(physCount);
    vkEnumeratePhysicalDevices(instance, &physCount, physDevs.data());

    VkPhysicalDevice phys = physDevs[0];
    u32 computeFamily = ~0u;
    for (VkPhysicalDevice pd : physDevs) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(pd, &props);
        u32 qfCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfCount, nullptr);
        std::vector<VkQueueFamilyProperties> qfs(qfCount);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfCount, qfs.data());
        for (u32 q = 0; q < qfCount; ++q) {
            if ((qfs[q].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0) {
                phys = pd;
                computeFamily = q;
                res.deviceName = props.deviceName;
                if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                    goto found_device;
                }
                break;
            }
        }
    }
found_device:
    if (computeFamily == ~0u) {
        res.errorMessage = "No compute queue family found";
        if (messenger && vkDestroyDebugUtilsMessengerEXT) vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        vkDestroyInstance(instance, nullptr);
        return res;
    }

    const float qPrio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = computeFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &qPrio;

    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;

    VkDevice device = VK_NULL_HANDLE;
    if (vkCreateDevice(phys, &dci, nullptr, &device) != VK_SUCCESS) {
        res.errorMessage = "vkCreateDevice failed";
        if (messenger && vkDestroyDebugUtilsMessengerEXT) vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        vkDestroyInstance(instance, nullptr);
        return res;
    }
    volkLoadDevice(device);

    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, computeFamily, 0, &queue);

    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(phys, &memProps);

    // Prepare background pixels (checkerboard + gradient if none provided)
    const usize pixelBytes = static_cast<usize>(req.width) * static_cast<usize>(req.height) * 4u;
    std::vector<u8> bgPixels = req.backgroundRgba;
    if (bgPixels.size() != pixelBytes) {
        bgPixels.resize(pixelBytes);
        for (u32 y = 0; y < req.height; ++y) {
            for (u32 x = 0; x < req.width; ++x) {
                const bool chk = (((x / 16) + (y / 16)) & 1u) != 0;
                const usize idx = (static_cast<usize>(y) * req.width + x) * 4u;
                bgPixels[idx + 0] = chk ? 220u : 30u;
                bgPixels[idx + 1] = chk ? 80u : static_cast<u8>((x * 200u) / req.width);
                bgPixels[idx + 2] = chk ? 40u : 190u;
                bgPixels[idx + 3] = 255u;
            }
        }
    }

    // Prepare font atlas pixels (1x1 white fallback if none provided)
    const u32 atlasW = (req.fontAtlas && req.fontAtlas->isLoaded()) ? req.fontAtlas->atlasWidth() : 4u;
    const u32 atlasH = (req.fontAtlas && req.fontAtlas->isLoaded()) ? req.fontAtlas->atlasHeight() : 4u;
    std::vector<u8> atlasFallback;
    const u8* atlasData = nullptr;
    usize atlasBytes = static_cast<usize>(atlasW) * static_cast<usize>(atlasH) * 4u;
    if (req.fontAtlas && req.fontAtlas->isLoaded()) {
        atlasData = req.fontAtlas->rgbaPixels().data();
    } else {
        atlasFallback.assign(atlasBytes, 255u);
        atlasData = atlasFallback.data();
    }

    // Create GPU buffers & images
    const VkMemoryPropertyFlags hostVis = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    GpuBuffer frameBuf, primBuf, clipBuf, matBuf, bgStaging, atlasStaging, readbackBuf;
    const UiDrawList& dl = *req.drawList;

    frameBuf.create(device, memProps, sizeof(gpu::GpuUiFrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostVis);
    frameBuf.upload(device, &dl.frameUniforms, sizeof(gpu::GpuUiFrameUniforms));

    const usize primBytes = std::max<usize>(dl.primitives.size(), 1) * sizeof(gpu::GpuUiPrimitive);
    primBuf.create(device, memProps, primBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostVis);
    if (!dl.primitives.empty()) primBuf.upload(device, dl.primitives.data(), dl.primitives.size() * sizeof(gpu::GpuUiPrimitive));

    const usize clipBytes = std::max<usize>(dl.clipRects.size(), 1) * sizeof(gpu::GpuUiClipRect);
    clipBuf.create(device, memProps, clipBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostVis);
    if (!dl.clipRects.empty()) clipBuf.upload(device, dl.clipRects.data(), dl.clipRects.size() * sizeof(gpu::GpuUiClipRect));

    const usize matBytes = std::max<usize>(dl.materials.size(), 1) * sizeof(gpu::GpuUiMaterialUniforms);
    matBuf.create(device, memProps, matBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostVis);
    if (!dl.materials.empty()) matBuf.upload(device, dl.materials.data(), dl.materials.size() * sizeof(gpu::GpuUiMaterialUniforms));

    bgStaging.create(device, memProps, pixelBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostVis);
    bgStaging.upload(device, bgPixels.data(), pixelBytes);

    atlasStaging.create(device, memProps, atlasBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostVis);
    atlasStaging.upload(device, atlasData, atlasBytes);

    readbackBuf.create(device, memProps, pixelBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, hostVis);

    const u32 halfW = std::max(1u, req.width / 2u);
    const u32 halfH = std::max(1u, req.height / 2u);
    GpuImage sceneImg, blurHalfImg, backdropImg, fontImg, outputImg;
    sceneImg.create(device, memProps, req.width, req.height,
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    blurHalfImg.create(device, memProps, halfW, halfH, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    backdropImg.create(device, memProps, req.width, req.height,
                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    fontImg.create(device, memProps, atlasW, atlasH, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    outputImg.create(device, memProps, req.width, req.height,
                     VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);

    VkSamplerCreateInfo sampInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampInfo.magFilter = VK_FILTER_LINEAR;
    sampInfo.minFilter = VK_FILTER_LINEAR;
    sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler linearSampler = VK_NULL_HANDLE;
    vkCreateSampler(device, &sampInfo, nullptr, &linearSampler);

    auto makeShaderModule = [&](const std::vector<u32>& words) -> VkShaderModule {
        VkShaderModuleCreateInfo smi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        smi.codeSize = words.size() * sizeof(u32);
        smi.pCode = words.data();
        VkShaderModule mod = VK_NULL_HANDLE;
        vkCreateShaderModule(device, &smi, nullptr, &mod);
        return mod;
    };
    VkShaderModule downMod = makeShaderModule(downSpv);
    VkShaderModule upMod = makeShaderModule(upSpv);
    VkShaderModule compMod = makeShaderModule(compSpv);

    // Kawase descriptor set layout (0=srcTex, 1=sampler, 2=dstStorage)
    VkDescriptorSetLayoutBinding kawaseBindings[3]{};
    kawaseBindings[0] = {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    kawaseBindings[1] = {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    kawaseBindings[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo kawaseDslCi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    kawaseDslCi.bindingCount = 3;
    kawaseDslCi.pBindings = kawaseBindings;
    VkDescriptorSetLayout kawaseDsl = VK_NULL_HANDLE;
    vkCreateDescriptorSetLayout(device, &kawaseDslCi, nullptr, &kawaseDsl);

    VkPushConstantRange kawasePcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(KawasePush)};
    VkPipelineLayoutCreateInfo kawasePlCi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    kawasePlCi.setLayoutCount = 1;
    kawasePlCi.pSetLayouts = &kawaseDsl;
    kawasePlCi.pushConstantRangeCount = 1;
    kawasePlCi.pPushConstantRanges = &kawasePcr;
    VkPipelineLayout kawasePl = VK_NULL_HANDLE;
    vkCreatePipelineLayout(device, &kawasePlCi, nullptr, &kawasePl);

    // Composite descriptor set layout (0=UBO, 1=Prim, 2=Clip, 3=Mat, 4=Font, 5=Backdrop, 6=Sampler, 7=Out)
    VkDescriptorSetLayoutBinding compBindings[8]{};
    compBindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    compBindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    compBindings[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    compBindings[3] = {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    compBindings[4] = {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    compBindings[5] = {5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    compBindings[6] = {6, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    compBindings[7] = {7, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo compDslCi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    compDslCi.bindingCount = 8;
    compDslCi.pBindings = compBindings;
    VkDescriptorSetLayout compDsl = VK_NULL_HANDLE;
    vkCreateDescriptorSetLayout(device, &compDslCi, nullptr, &compDsl);

    VkPushConstantRange compPcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(CompositePush)};
    VkPipelineLayoutCreateInfo compPlCi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    compPlCi.setLayoutCount = 1;
    compPlCi.pSetLayouts = &compDsl;
    compPlCi.pushConstantRangeCount = 1;
    compPlCi.pPushConstantRanges = &compPcr;
    VkPipelineLayout compPl = VK_NULL_HANDLE;
    vkCreatePipelineLayout(device, &compPlCi, nullptr, &compPl);

    auto makeComputePipeline = [&](VkShaderModule mod, const char* entry, VkPipelineLayout layout) -> VkPipeline {
        VkComputePipelineCreateInfo pci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        pci.stage.module = mod;
        pci.stage.pName = entry;
        pci.layout = layout;
        VkPipeline pipe = VK_NULL_HANDLE;
        vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pci, nullptr, &pipe);
        return pipe;
    };
    VkPipeline downPipe = makeComputePipeline(downMod, "csKawaseDownsample", kawasePl);
    VkPipeline upPipe = makeComputePipeline(upMod, "csKawaseUpsample", kawasePl);
    VkPipeline compPipe = makeComputePipeline(compMod, "csUiComposite", compPl);

    // Descriptor pool & sets (2 Kawase sets + 1 Composite set)
    VkDescriptorPoolSize poolSizes[] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 6},
        {VK_DESCRIPTOR_TYPE_SAMPLER, 4},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4},
    };
    VkDescriptorPoolCreateInfo dpCi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpCi.maxSets = 4;
    dpCi.poolSizeCount = 5;
    dpCi.pPoolSizes = poolSizes;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    vkCreateDescriptorPool(device, &dpCi, nullptr, &descPool);

    VkDescriptorSetLayout setLayouts[3] = {kawaseDsl, kawaseDsl, compDsl};
    VkDescriptorSetAllocateInfo dsAi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsAi.descriptorPool = descPool;
    dsAi.descriptorSetCount = 3;
    dsAi.pSetLayouts = setLayouts;
    VkDescriptorSet sets[3]{};
    vkAllocateDescriptorSets(device, &dsAi, sets);
    VkDescriptorSet downSet = sets[0];
    VkDescriptorSet upSet = sets[1];
    VkDescriptorSet compSet = sets[2];

    auto writeKawaseSet = [&](VkDescriptorSet dstSet, VkImageView srcView, VkImageView dstView) {
        VkDescriptorImageInfo srcI{VK_NULL_HANDLE, srcView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo sampI{linearSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        VkDescriptorImageInfo dstI{VK_NULL_HANDLE, dstView, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet ws[3]{};
        ws[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dstSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &srcI};
        ws[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dstSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, &sampI};
        ws[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dstSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &dstI};
        vkUpdateDescriptorSets(device, 3, ws, 0, nullptr);
    };
    writeKawaseSet(downSet, sceneImg.view, blurHalfImg.view);
    writeKawaseSet(upSet, blurHalfImg.view, backdropImg.view);

    {
        VkDescriptorBufferInfo bFrame{frameBuf.buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo bPrim{primBuf.buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo bClip{clipBuf.buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo bMat{matBuf.buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo iFont{VK_NULL_HANDLE, fontImg.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo iBack{VK_NULL_HANDLE, backdropImg.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo iSamp{linearSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        VkDescriptorImageInfo iOut{VK_NULL_HANDLE, outputImg.view, VK_IMAGE_LAYOUT_GENERAL};

        VkWriteDescriptorSet ws[8]{};
        ws[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &bFrame};
        ws[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bPrim};
        ws[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bClip};
        ws[3] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 3, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bMat};
        ws[4] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 4, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &iFont};
        ws[5] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 5, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &iBack};
        ws[6] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 6, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, &iSamp};
        ws[7] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, 7, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &iOut};
        vkUpdateDescriptorSets(device, 8, ws, 0, nullptr);
    }

    // Command pool & command buffer
    VkCommandPoolCreateInfo cpCi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpCi.queueFamilyIndex = computeFamily;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    vkCreateCommandPool(device, &cpCi, nullptr, &cmdPool);

    VkCommandBufferAllocateInfo cbAi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbAi.commandPool = cmdPool;
    cbAi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAi.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(device, &cbAi, &cmd);

    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);

    // 1. Upload sceneImg, outputImg (initial background), and fontImg
    transitionImage(cmd, sceneImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    transitionImage(cmd, outputImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    transitionImage(cmd, fontImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkBufferImageCopy bgCopy{};
    bgCopy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    bgCopy.imageExtent = {req.width, req.height, 1};
    vkCmdCopyBufferToImage(cmd, bgStaging.buffer, sceneImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bgCopy);
    vkCmdCopyBufferToImage(cmd, bgStaging.buffer, outputImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bgCopy);

    VkBufferImageCopy atlasCopy{};
    atlasCopy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    atlasCopy.imageExtent = {atlasW, atlasH, 1};
    vkCmdCopyBufferToImage(cmd, atlasStaging.buffer, fontImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &atlasCopy);

    transitionImage(cmd, sceneImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    transitionImage(cmd, fontImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

    // 2. Kawase Dual-Filter Backdrop Blur (Downsample -> Upsample)
    if (req.runKawaseBackdropBlur) {
        transitionImage(cmd, blurHalfImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, downPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, kawasePl, 0, 1, &downSet, 0, nullptr);
        KawasePush downPush{1.0f / static_cast<float>(halfW), 1.0f / static_cast<float>(halfH), req.kawaseOffsetPx, 1.0f};
        vkCmdPushConstants(cmd, kawasePl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(downPush), &downPush);
        vkCmdDispatch(cmd, (halfW + 7u) / 8u, (halfH + 7u) / 8u, 1);

        transitionImage(cmd, blurHalfImg.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        transitionImage(cmd, backdropImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, upPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, kawasePl, 0, 1, &upSet, 0, nullptr);
        KawasePush upPush{1.0f / static_cast<float>(req.width), 1.0f / static_cast<float>(req.height), req.kawaseOffsetPx,
                          1.15f};
        vkCmdPushConstants(cmd, kawasePl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(upPush), &upPush);
        vkCmdDispatch(cmd, (req.width + 7u) / 8u, (req.height + 7u) / 8u, 1);

        transitionImage(cmd, backdropImg.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    } else {
        transitionImage(cmd, backdropImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        vkCmdCopyBufferToImage(cmd, bgStaging.buffer, backdropImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bgCopy);
        transitionImage(cmd, backdropImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }

    // 3. Dispatch UiComposite compute shader over outputImg
    transitionImage(cmd, outputImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compPl, 0, 1, &compSet, 0, nullptr);
    CompositePush cPush{static_cast<u32>(dl.primitives.size()), static_cast<u32>(dl.clipRects.size()),
                        static_cast<u32>(dl.materials.size()), 0u};
    vkCmdPushConstants(cmd, compPl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(cPush), &cPush);
    vkCmdDispatch(cmd, (req.width + 7u) / 8u, (req.height + 7u) / 8u, 1);

    // 4. Copy outputImg -> readbackBuf
    transitionImage(cmd, outputImg.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);
    vkCmdCopyImageToBuffer(cmd, outputImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readbackBuf.buffer, 1, &bgCopy);

    vkEndCommandBuffer(cmd);

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fci, nullptr, &fence);

    if (vkQueueSubmit(queue, 1, &si, fence) == VK_SUCCESS &&
        vkWaitForFences(device, 1, &fence, VK_TRUE, 10'000'000'000ull) == VK_SUCCESS) {
        void* mapped = nullptr;
        if (vkMapMemory(device, readbackBuf.memory, 0, pixelBytes, 0, &mapped) == VK_SUCCESS) {
            res.outputRgba.resize(pixelBytes);
            std::memcpy(res.outputRgba.data(), mapped, pixelBytes);
            vkUnmapMemory(device, readbackBuf.memory);
            res.success = true;
        }
    }

    // Strict cleanup in reverse order (0 VVL leaks)
    vkDeviceWaitIdle(device);
    vkDestroyFence(device, fence, nullptr);
    vkDestroyCommandPool(device, cmdPool, nullptr);
    vkDestroyDescriptorPool(device, descPool, nullptr);
    vkDestroyPipeline(device, compPipe, nullptr);
    vkDestroyPipeline(device, upPipe, nullptr);
    vkDestroyPipeline(device, downPipe, nullptr);
    vkDestroyPipelineLayout(device, compPl, nullptr);
    vkDestroyDescriptorSetLayout(device, compDsl, nullptr);
    vkDestroyPipelineLayout(device, kawasePl, nullptr);
    vkDestroyDescriptorSetLayout(device, kawaseDsl, nullptr);
    vkDestroyShaderModule(device, compMod, nullptr);
    vkDestroyShaderModule(device, upMod, nullptr);
    vkDestroyShaderModule(device, downMod, nullptr);
    vkDestroySampler(device, linearSampler, nullptr);

    outputImg.destroy(device);
    fontImg.destroy(device);
    backdropImg.destroy(device);
    blurHalfImg.destroy(device);
    sceneImg.destroy(device);

    readbackBuf.destroy(device);
    atlasStaging.destroy(device);
    bgStaging.destroy(device);
    matBuf.destroy(device);
    clipBuf.destroy(device);
    primBuf.destroy(device);
    frameBuf.destroy(device);

    vkDestroyDevice(device, nullptr);
    if (messenger && vkDestroyDebugUtilsMessengerEXT) {
        vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
    }
    vkDestroyInstance(instance, nullptr);

    res.validationErrors = valState.errors;
    res.validationWarnings = valState.warnings;
    return res;
}

} // namespace cyvitryx::vk
