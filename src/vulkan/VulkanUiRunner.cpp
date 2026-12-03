// CyVitryx - src/vulkan/VulkanUiRunner.cpp
// Headless Vulkan 1.3 offscreen runner validating Slang UI shaders (SDF + MSDF + Kawase BackdropBlur + Custom Material).
//
// Frame structure:
//   1. upload background (sRGB bytes) into the RGBA8 UNORM target, font atlas and user textures;
//   2. split the primitives into segments at every backdrop-blur primitive;
//   3. for each segment: [copy the target region -> scene image (sRGB or UNORM, matching the target
//      encoding), run the dual-Kawase pyramid
//      (blurRadius / downsample / kawaseIterations / region honoured)], then the tiled UiComposite
//      dispatch for the segment's primitive range;
//   4. copy the target to a host-visible buffer (TRANSFER_WRITE -> HOST_READ barrier) and read it back.
// Every VkResult is checked; all per-frame objects are released by a scope guard on every path.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "vulkan/VulkanUiRunner.h"
#include "debug/Trace.h"

#include <volk.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>

namespace cyvitryx::vk {

namespace {

static_assert(sizeof(gpu::GpuUiCompositePush) <= 128, "composite push constants exceed the guaranteed 128 bytes");
static_assert(sizeof(gpu::GpuUiKawasePush) <= 128, "Kawase push constants exceed the guaranteed 128 bytes");
static_assert(gpu::CYV_UI_TILE_SIZE % gpu::CYV_THREAD_GROUP_SIZE_2D == 0,
              "a composite workgroup must never straddle two tiles");
static_assert(gpu::CYV_UI_MAX_TEXTURES == 8u, "UiComposite.slang declares gTextures[8]");

constexpr VkFormat kTargetFormat = VK_FORMAT_R8G8B8A8_UNORM;   // UiComposite: [format("rgba8")]
constexpr VkFormat kBlurFormat = VK_FORMAT_R16G16B16A16_SFLOAT; // UiBackdropBlur: [format("rgba16f")]
constexpr VkFormat kSceneFormat = VK_FORMAT_R8G8B8A8_SRGB;      // blur source (sRGB target): decoded to linear
                                                                // on sampling; a linear target uses kDataFormat
constexpr VkFormat kDataFormat = VK_FORMAT_R8G8B8A8_UNORM;      // MSDF atlas / linear textures
constexpr u64 kFenceTimeoutNs = 10'000'000'000ull;
constexpr u32 kGroup = gpu::CYV_THREAD_GROUP_SIZE_2D;

std::string vkResultName(VkResult r) {
    switch (r) {
    case VK_SUCCESS: return "VK_SUCCESS";
    case VK_NOT_READY: return "VK_NOT_READY";
    case VK_TIMEOUT: return "VK_TIMEOUT";
    case VK_INCOMPLETE: return "VK_INCOMPLETE";
    case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
    case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
    case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
    case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
    case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
    case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
    case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
    case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
    case VK_ERROR_FRAGMENTED_POOL: return "VK_ERROR_FRAGMENTED_POOL";
    case VK_ERROR_OUT_OF_POOL_MEMORY: return "VK_ERROR_OUT_OF_POOL_MEMORY";
    default: return "VkResult(" + std::to_string(static_cast<int>(r)) + ")";
    }
}

// Every Vulkan call that returns a VkResult goes through this: the first failure fills `err` and aborts the
// current step; cleanup is handled by ScopeCleanup / shutdown().
#define CYV_VK_CHECK(call)                                                                                     \
    do {                                                                                                       \
        const VkResult cyvVkRes_ = (call);                                                                     \
        if (cyvVkRes_ != VK_SUCCESS) {                                                                         \
            err = std::string(#call) + " failed: " + vkResultName(cyvVkRes_);                                  \
            return false;                                                                                      \
        }                                                                                                      \
    } while (0)

#define CYV_REQUIRE(cond, message)                                                                             \
    do {                                                                                                       \
        if (!(cond)) {                                                                                         \
            err = (message);                                                                                   \
            return false;                                                                                      \
        }                                                                                                      \
    } while (0)

struct ValidationState {
    u32 errors = 0;
    u32 warnings = 0;
};

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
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

bool loadSpvFile(const std::string& path, std::vector<u32>& outWords) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const std::streamsize sz = f.tellg();
    if (sz <= 0 || (sz % 4) != 0) return false;
    f.seekg(0, std::ios::beg);
    outWords.resize(static_cast<usize>(sz) / 4u);
    return static_cast<bool>(f.read(reinterpret_cast<char*>(outWords.data()), sz));
}

u32 findMemoryType(const VkPhysicalDeviceMemoryProperties& props, u32 typeBits, VkMemoryPropertyFlags required,
                   VkMemoryPropertyFlags preferred = 0) {
    if (preferred != 0) {
        for (u32 i = 0; i < props.memoryTypeCount; ++i) {
            const VkMemoryPropertyFlags f = props.memoryTypes[i].propertyFlags;
            if ((typeBits & (1u << i)) != 0 && (f & (required | preferred)) == (required | preferred)) {
                return i;
            }
        }
    }
    for (u32 i = 0; i < props.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) != 0 && (props.memoryTypes[i].propertyFlags & required) == required) {
            return i;
        }
    }
    return ~0u;
}

bool formatSupports(VkPhysicalDevice pd, VkFormat format, VkFormatFeatureFlags needed) {
    VkFormatProperties fp{};
    vkGetPhysicalDeviceFormatProperties(pd, format, &fp);
    return (fp.optimalTilingFeatures & needed) == needed;
}

// Releases registered objects in reverse order after waiting for the device (runs on every exit path).
class ScopeCleanup {
public:
    explicit ScopeCleanup(VkDevice device) : device_(device) {}
    ~ScopeCleanup() {
        if (device_ != VK_NULL_HANDLE) {
            (void)vkDeviceWaitIdle(device_);
        }
        for (auto it = fns_.rbegin(); it != fns_.rend(); ++it) {
            (*it)();
        }
    }
    ScopeCleanup(const ScopeCleanup&) = delete;
    ScopeCleanup& operator=(const ScopeCleanup&) = delete;
    void add(std::function<void()> fn) { fns_.push_back(std::move(fn)); }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    std::vector<std::function<void()>> fns_;
};

struct GpuBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    bool coherent = true;
};

struct GpuImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    u32 width = 0;
    u32 height = 0;
};

void imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageLayout oldLayout, VkImageLayout newLayout,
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

void memoryBarrier(VkCommandBuffer cmd, VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                   VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 1, &b, 0, nullptr, 0, nullptr);
}

// Integer pixel rectangle [x0, x1) x [y0, y1).
struct PixelRect {
    u32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    [[nodiscard]] bool empty() const noexcept { return x1 <= x0 || y1 <= y0; }
    [[nodiscard]] u32 width() const noexcept { return x1 - x0; }
    [[nodiscard]] u32 height() const noexcept { return y1 - y0; }
};

PixelRect toPixelRect(f32 fx0, f32 fy0, f32 fx1, f32 fy1, u32 w, u32 h) {
    PixelRect r{};
    const f32 fw = static_cast<f32>(w);
    const f32 fh = static_cast<f32>(h);
    r.x0 = static_cast<u32>(std::clamp(std::floor(fx0), 0.0f, fw));
    r.y0 = static_cast<u32>(std::clamp(std::floor(fy0), 0.0f, fh));
    r.x1 = static_cast<u32>(std::clamp(std::ceil(fx1), 0.0f, fw));
    r.y1 = static_cast<u32>(std::clamp(std::ceil(fy1), 0.0f, fh));
    return r;
}

// One dual-Kawase pyramid run before the segment that starts with a backdrop-blur primitive.
struct BlurPlan {
    u32 iterations = 1;          // pyramid depth (0 = passthrough copy, no blur)
    f32 downsample = 0.5f;       // level-0 resolution scale
    f32 offset = 1.0f;           // Kawase sample offset (pyramid texels)
    PixelRect target{};          // backdrop texels that must be valid (full resolution)
    PixelRect work{};            // target + kernel reach (full resolution)
    std::vector<GpuImage> levels;
    std::vector<VkDescriptorSet> sets; // one per dispatch
};

struct Segment {
    u32 begin = 0;
    u32 end = 0;
    i32 blurPlan = -1; // index in plans run before this segment
    PixelRect area{};  // tile-aligned dispatch area
};

} // namespace

// ---------------------------------------------------------------------------
// Persistent Vulkan state
// ---------------------------------------------------------------------------
struct VulkanUiRunner::Impl {
    ValidationState validation{};
    u32 reportedErrors = 0;
    u32 reportedWarnings = 0;

    bool loaderAvailable = false;
    bool initialized = false;
    bool validationActive = false;
    std::string deviceName;
    std::string error;

    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    u32 queueFamily = ~0u;
    VkPhysicalDeviceMemoryProperties memProps{};

    VkSampler sampler = VK_NULL_HANDLE;
    VkShaderModule downMod = VK_NULL_HANDLE;
    VkShaderModule upMod = VK_NULL_HANDLE;
    VkShaderModule compMod = VK_NULL_HANDLE;
    VkDescriptorSetLayout kawaseDsl = VK_NULL_HANDLE;
    VkDescriptorSetLayout compDsl = VK_NULL_HANDLE;
    VkPipelineLayout kawasePl = VK_NULL_HANDLE;
    VkPipelineLayout compPl = VK_NULL_HANDLE;
    VkPipeline downPipe = VK_NULL_HANDLE;
    VkPipeline upPipe = VK_NULL_HANDLE;
    VkPipeline compPipe = VK_NULL_HANDLE;
    VkCommandPool cmdPool = VK_NULL_HANDLE;

    ~Impl() { shutdown(); }

    bool initialize(const GpuUiRunnerConfig& cfg, std::string& err);
    bool pickDevice(std::string& err);
    bool createPipelines(const GpuUiRunnerConfig& cfg, std::string& err);
    void shutdown() noexcept;

    bool renderFrame(const GpuUiRenderRequest& req, GpuUiRenderResult& res, std::string& err);

    // Per-frame helpers (objects are registered in `cleanup`)
    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags required,
                      VkMemoryPropertyFlags preferred, GpuBuffer& out, ScopeCleanup& cleanup, std::string& err);
    bool uploadBuffer(const GpuBuffer& buf, const void* src, usize bytes, std::string& err);
    bool createImage(VkFormat format, u32 w, u32 h, VkImageUsageFlags usage, GpuImage& out, ScopeCleanup& cleanup,
                     std::string& err);
};

bool VulkanUiRunner::Impl::initialize(const GpuUiRunnerConfig& cfg, std::string& err) {
    CYV_TRACE_SCOPE("CyVitryx.VulkanUiRunner.initialize");
    if (volkInitialize() != VK_SUCCESS) {
        err = "volkInitialize failed (no Vulkan loader available)";
        return false;
    }
    loaderAvailable = true;

    u32 loaderVersion = VK_API_VERSION_1_0;
    if (vkEnumerateInstanceVersion) {
        CYV_VK_CHECK(vkEnumerateInstanceVersion(&loaderVersion));
    }
    CYV_REQUIRE(loaderVersion >= VK_API_VERSION_1_3, "Vulkan loader older than 1.3 (instance version " +
                                                         std::to_string(VK_API_VERSION_MAJOR(loaderVersion)) + "." +
                                                         std::to_string(VK_API_VERSION_MINOR(loaderVersion)) + ")");

    // Validation layer & debug utils availability
    bool useValidation = false;
    if (cfg.enableValidation) {
        u32 layerCount = 0;
        CYV_VK_CHECK(vkEnumerateInstanceLayerProperties(&layerCount, nullptr));
        std::vector<VkLayerProperties> layers(layerCount);
        CYV_VK_CHECK(vkEnumerateInstanceLayerProperties(&layerCount, layers.data()));
        for (const auto& l : layers) {
            if (std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                useValidation = true;
                break;
            }
        }
    }
    bool hasDebugUtils = false;
    {
        u32 extCount = 0;
        CYV_VK_CHECK(vkEnumerateInstanceExtensionProperties(nullptr, &extCount, nullptr));
        std::vector<VkExtensionProperties> exts(extCount);
        CYV_VK_CHECK(vkEnumerateInstanceExtensionProperties(nullptr, &extCount, exts.data()));
        for (const auto& e : exts) {
            if (std::strcmp(e.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
                hasDebugUtils = true;
                break;
            }
        }
    }
    const bool useMessenger = useValidation && hasDebugUtils;

    VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    appInfo.pApplicationName = "CyVitryxGpuTest";
    appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
    appInfo.pEngineName = "CyVitryx";
    appInfo.engineVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_3;

    const char* validationLayers[] = {"VK_LAYER_KHRONOS_validation"};
    std::vector<const char*> instanceExts;
    if (useMessenger) {
        instanceExts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    VkDebugUtilsMessengerCreateInfoEXT dbgInfo{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    dbgInfo.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
    dbgInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    dbgInfo.pfnUserCallback = debugCallback;
    dbgInfo.pUserData = &validation;

    VkInstanceCreateInfo instInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instInfo.pApplicationInfo = &appInfo;
    if (useValidation) {
        instInfo.enabledLayerCount = 1;
        instInfo.ppEnabledLayerNames = validationLayers;
    }
    instInfo.enabledExtensionCount = static_cast<u32>(instanceExts.size());
    instInfo.ppEnabledExtensionNames = instanceExts.data();
    if (useMessenger) {
        instInfo.pNext = &dbgInfo; // also captures vkCreateInstance / vkDestroyInstance messages
    }
    CYV_VK_CHECK(vkCreateInstance(&instInfo, nullptr, &instance));
    volkLoadInstance(instance);

    if (useMessenger && vkCreateDebugUtilsMessengerEXT) {
        CYV_VK_CHECK(vkCreateDebugUtilsMessengerEXT(instance, &dbgInfo, nullptr, &messenger));
    }
    // Honest reporting: messages are only counted when a messenger exists.
    validationActive = useValidation && messenger != VK_NULL_HANDLE;

    if (!pickDevice(err)) {
        return false;
    }

    const float qPrio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &qPrio;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    CYV_VK_CHECK(vkCreateDevice(phys, &dci, nullptr, &device));
    volkLoadDevice(device);
    vkGetDeviceQueue(device, queueFamily, 0, &queue);
    vkGetPhysicalDeviceMemoryProperties(phys, &memProps);

    if (!createPipelines(cfg, err)) {
        return false;
    }
    initialized = true;
    return true;
}

bool VulkanUiRunner::Impl::pickDevice(std::string& err) {
    u32 physCount = 0;
    CYV_VK_CHECK(vkEnumeratePhysicalDevices(instance, &physCount, nullptr));
    CYV_REQUIRE(physCount > 0, "No Vulkan physical devices found");
    std::vector<VkPhysicalDevice> physDevs(physCount);
    CYV_VK_CHECK(vkEnumeratePhysicalDevices(instance, &physCount, physDevs.data()));

    const VkFormatFeatureFlags sampledLinear =
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    int bestScore = -1;
    std::string rejected;
    for (VkPhysicalDevice pd : physDevs) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(pd, &props);
        if (props.apiVersion < VK_API_VERSION_1_3) {
            rejected += std::string(" [") + props.deviceName + ": Vulkan < 1.3]";
            continue;
        }
        const bool formatsOk =
            formatSupports(pd, kTargetFormat,
                           VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT |
                               VK_FORMAT_FEATURE_TRANSFER_DST_BIT) &&
            formatSupports(pd, kBlurFormat,
                           VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | sampledLinear | VK_FORMAT_FEATURE_TRANSFER_DST_BIT) &&
            formatSupports(pd, kSceneFormat, sampledLinear | VK_FORMAT_FEATURE_TRANSFER_DST_BIT) &&
            formatSupports(pd, kDataFormat, sampledLinear | VK_FORMAT_FEATURE_TRANSFER_DST_BIT);
        if (!formatsOk) {
            rejected += std::string(" [") + props.deviceName + ": missing storage/sampled format support]";
            continue;
        }
        u32 qfCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfCount, nullptr);
        std::vector<VkQueueFamilyProperties> qfs(qfCount);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfCount, qfs.data());
        u32 family = ~0u;
        for (u32 q = 0; q < qfCount; ++q) {
            if ((qfs[q].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0) {
                family = q;
                break;
            }
        }
        if (family == ~0u) {
            rejected += std::string(" [") + props.deviceName + ": no compute queue]";
            continue;
        }
        int score = 0;
        switch (props.deviceType) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: score = 4; break;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score = 3; break;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: score = 2; break;
        default: score = 1; break;
        }
        if (score > bestScore) {
            bestScore = score;
            phys = pd;
            queueFamily = family;
            deviceName = props.deviceName;
        }
    }
    CYV_REQUIRE(bestScore >= 0, "No Vulkan 1.3 device with a compute queue and the required formats:" + rejected);
    return true;
}

bool VulkanUiRunner::Impl::createPipelines(const GpuUiRunnerConfig& cfg, std::string& err) {
    std::vector<u32> downSpv, upSpv, compSpv;
    CYV_REQUIRE(loadSpvFile(cfg.spvDir + "/UiBackdropBlur.csKawaseDownsample.spv", downSpv) &&
                    loadSpvFile(cfg.spvDir + "/UiBackdropBlur.csKawaseUpsample.spv", upSpv) &&
                    loadSpvFile(cfg.spvDir + "/UiComposite.csUiComposite.spv", compSpv),
                "Failed to load compiled SPIR-V shaders from " + cfg.spvDir);

    VkSamplerCreateInfo sampInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampInfo.magFilter = VK_FILTER_LINEAR;
    sampInfo.minFilter = VK_FILTER_LINEAR;
    sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    CYV_VK_CHECK(vkCreateSampler(device, &sampInfo, nullptr, &sampler));

    auto makeModule = [&](const std::vector<u32>& words, VkShaderModule& out) {
        VkShaderModuleCreateInfo smi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        smi.codeSize = words.size() * sizeof(u32);
        smi.pCode = words.data();
        CYV_VK_CHECK(vkCreateShaderModule(device, &smi, nullptr, &out));
        return true;
    };
    if (!makeModule(downSpv, downMod) || !makeModule(upSpv, upMod) || !makeModule(compSpv, compMod)) {
        return false;
    }

    // Kawase: 0=srcTex, 1=sampler, 2=dstStorage
    const VkDescriptorSetLayoutBinding kawaseBindings[3] = {
        {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo kawaseDslCi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    kawaseDslCi.bindingCount = 3;
    kawaseDslCi.pBindings = kawaseBindings;
    CYV_VK_CHECK(vkCreateDescriptorSetLayout(device, &kawaseDslCi, nullptr, &kawaseDsl));

    const VkPushConstantRange kawasePcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(gpu::GpuUiKawasePush)};
    VkPipelineLayoutCreateInfo kawasePlCi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    kawasePlCi.setLayoutCount = 1;
    kawasePlCi.pSetLayouts = &kawaseDsl;
    kawasePlCi.pushConstantRangeCount = 1;
    kawasePlCi.pPushConstantRanges = &kawasePcr;
    CYV_VK_CHECK(vkCreatePipelineLayout(device, &kawasePlCi, nullptr, &kawasePl));

    // Composite: 0=UBO, 1=Prim, 2=Clip, 3=Mat, 4=Font, 5=Backdrop, 6=Sampler, 7=Out, 8=TileRanges,
    //            9=TileIndices, 10=Textures[CYV_UI_MAX_TEXTURES]
    const VkDescriptorSetLayoutBinding compBindings[11] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {6, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {7, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {9, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {10, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, gpu::CYV_UI_MAX_TEXTURES, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo compDslCi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    compDslCi.bindingCount = 11;
    compDslCi.pBindings = compBindings;
    CYV_VK_CHECK(vkCreateDescriptorSetLayout(device, &compDslCi, nullptr, &compDsl));

    const VkPushConstantRange compPcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(gpu::GpuUiCompositePush)};
    VkPipelineLayoutCreateInfo compPlCi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    compPlCi.setLayoutCount = 1;
    compPlCi.pSetLayouts = &compDsl;
    compPlCi.pushConstantRangeCount = 1;
    compPlCi.pPushConstantRanges = &compPcr;
    CYV_VK_CHECK(vkCreatePipelineLayout(device, &compPlCi, nullptr, &compPl));

    auto makePipeline = [&](VkShaderModule mod, const char* entry, VkPipelineLayout layout, VkPipeline& out) {
        VkComputePipelineCreateInfo pci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        pci.stage.module = mod;
        pci.stage.pName = entry;
        pci.layout = layout;
        CYV_VK_CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pci, nullptr, &out));
        return true;
    };
    if (!makePipeline(downMod, "csKawaseDownsample", kawasePl, downPipe) ||
        !makePipeline(upMod, "csKawaseUpsample", kawasePl, upPipe) ||
        !makePipeline(compMod, "csUiComposite", compPl, compPipe)) {
        return false;
    }

    VkCommandPoolCreateInfo cpCi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpCi.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    cpCi.queueFamilyIndex = queueFamily;
    CYV_VK_CHECK(vkCreateCommandPool(device, &cpCi, nullptr, &cmdPool));
    return true;
}

void VulkanUiRunner::Impl::shutdown() noexcept {
    initialized = false;
    if (device != VK_NULL_HANDLE) {
        (void)vkDeviceWaitIdle(device);
        if (cmdPool) vkDestroyCommandPool(device, cmdPool, nullptr);
        if (compPipe) vkDestroyPipeline(device, compPipe, nullptr);
        if (upPipe) vkDestroyPipeline(device, upPipe, nullptr);
        if (downPipe) vkDestroyPipeline(device, downPipe, nullptr);
        if (compPl) vkDestroyPipelineLayout(device, compPl, nullptr);
        if (kawasePl) vkDestroyPipelineLayout(device, kawasePl, nullptr);
        if (compDsl) vkDestroyDescriptorSetLayout(device, compDsl, nullptr);
        if (kawaseDsl) vkDestroyDescriptorSetLayout(device, kawaseDsl, nullptr);
        if (compMod) vkDestroyShaderModule(device, compMod, nullptr);
        if (upMod) vkDestroyShaderModule(device, upMod, nullptr);
        if (downMod) vkDestroyShaderModule(device, downMod, nullptr);
        if (sampler) vkDestroySampler(device, sampler, nullptr);
        vkDestroyDevice(device, nullptr);
    }
    cmdPool = VK_NULL_HANDLE;
    compPipe = upPipe = downPipe = VK_NULL_HANDLE;
    compPl = kawasePl = VK_NULL_HANDLE;
    compDsl = kawaseDsl = VK_NULL_HANDLE;
    compMod = upMod = downMod = VK_NULL_HANDLE;
    sampler = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE;
    queue = VK_NULL_HANDLE;
    if (instance != VK_NULL_HANDLE) {
        if (messenger && vkDestroyDebugUtilsMessengerEXT) {
            vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        }
        vkDestroyInstance(instance, nullptr);
    }
    messenger = VK_NULL_HANDLE;
    instance = VK_NULL_HANDLE;
    phys = VK_NULL_HANDLE;
}

bool VulkanUiRunner::Impl::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags required,
                                        VkMemoryPropertyFlags preferred, GpuBuffer& out, ScopeCleanup& cleanup,
                                        std::string& err) {
    out.size = size > 0 ? size : 16;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = out.size;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    CYV_VK_CHECK(vkCreateBuffer(device, &bi, nullptr, &out.buffer));
    VkDevice dev = device;
    VkBuffer buffer = out.buffer;
    cleanup.add([dev, buffer] { vkDestroyBuffer(dev, buffer, nullptr); });

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device, out.buffer, &req);
    const u32 memIdx = findMemoryType(memProps, req.memoryTypeBits, required, preferred);
    CYV_REQUIRE(memIdx != ~0u, "No suitable memory type for a buffer");
    out.coherent = (memProps.memoryTypes[memIdx].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memIdx;
    CYV_VK_CHECK(vkAllocateMemory(device, &ai, nullptr, &out.memory));
    VkDeviceMemory memory = out.memory;
    cleanup.add([dev, memory] { vkFreeMemory(dev, memory, nullptr); });
    CYV_VK_CHECK(vkBindBufferMemory(device, out.buffer, out.memory, 0));
    return true;
}

bool VulkanUiRunner::Impl::uploadBuffer(const GpuBuffer& buf, const void* src, usize bytes, std::string& err) {
    if (!src || bytes == 0) return true;
    CYV_REQUIRE(bytes <= buf.size, "uploadBuffer: source larger than buffer");
    void* mapped = nullptr;
    CYV_VK_CHECK(vkMapMemory(device, buf.memory, 0, VK_WHOLE_SIZE, 0, &mapped));
    std::memcpy(mapped, src, bytes);
    if (!buf.coherent) {
        VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
        range.memory = buf.memory;
        range.size = VK_WHOLE_SIZE;
        const VkResult flushRes = vkFlushMappedMemoryRanges(device, 1, &range);
        vkUnmapMemory(device, buf.memory);
        CYV_VK_CHECK(flushRes);
        return true;
    }
    vkUnmapMemory(device, buf.memory);
    return true;
}

bool VulkanUiRunner::Impl::createImage(VkFormat format, u32 w, u32 h, VkImageUsageFlags usage, GpuImage& out,
                                       ScopeCleanup& cleanup, std::string& err) {
    out.width = std::max(1u, w);
    out.height = std::max(1u, h);
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {out.width, out.height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    CYV_VK_CHECK(vkCreateImage(device, &ii, nullptr, &out.image));
    VkDevice dev = device;
    VkImage image = out.image;
    cleanup.add([dev, image] { vkDestroyImage(dev, image, nullptr); });

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, out.image, &req);
    const u32 memIdx = findMemoryType(memProps, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    CYV_REQUIRE(memIdx != ~0u, "No device-local memory type for an image");
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memIdx;
    CYV_VK_CHECK(vkAllocateMemory(device, &ai, nullptr, &out.memory));
    VkDeviceMemory memory = out.memory;
    cleanup.add([dev, memory] { vkFreeMemory(dev, memory, nullptr); });
    CYV_VK_CHECK(vkBindImageMemory(device, out.image, out.memory, 0));

    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = out.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    CYV_VK_CHECK(vkCreateImageView(device, &vi, nullptr, &out.view));
    VkImageView view = out.view;
    cleanup.add([dev, view] { vkDestroyImageView(dev, view, nullptr); });
    return true;
}

// ---------------------------------------------------------------------------
// One frame
// ---------------------------------------------------------------------------
bool VulkanUiRunner::Impl::renderFrame(const GpuUiRenderRequest& req, GpuUiRenderResult& res, std::string& err) {
    CYV_TRACE_SCOPE("CyVitryx.VulkanUiRunner.renderFrame");
    CYV_REQUIRE(initialized, "VulkanUiRunner is not initialized: " + error);
    CYV_REQUIRE(req.drawList != nullptr && req.width > 0 && req.height > 0, "Invalid render request");
    const UiDrawList& dl = *req.drawList;
    const u32 W = req.width;
    const u32 H = req.height;

    ScopeCleanup cleanup(device);

    // ---------------- CPU preparation: bounds, texture slots, tile bins, segments, blur plans ----------------
    UiDrawList prepared;
    prepared.primitives = dl.primitives;
    prepared.clipRects = dl.clipRects;

    // Texture key -> slot (first CYV_UI_MAX_TEXTURES valid textures)
    std::vector<const GpuUiTexture*> slots;
    for (const GpuUiTexture& t : req.textures) {
        const bool valid = t.width > 0 && t.height > 0 &&
                           t.rgba.size() == static_cast<usize>(t.width) * static_cast<usize>(t.height) * 4u;
        if (valid && slots.size() < gpu::CYV_UI_MAX_TEXTURES) {
            slots.push_back(&t);
        } else {
            std::fprintf(stderr, "[CyVitryx] VulkanUiRunner: texture key %u ignored (%s)\n", t.key,
                         valid ? "more than CYV_UI_MAX_TEXTURES" : "invalid size");
        }
    }
    // Entries appended by hand after DrawListBuilder (e.g. `GpuUiPrimitive p{}` overlays): identity transform
    // for a zero matrix, bounds computed, self-referencing clip parents cut.
    normalizeHandBuiltEntries(prepared.primitives, prepared.clipRects);
    for (gpu::GpuUiPrimitive& p : prepared.primitives) {
        const u32 kind = p.meta0.x;
        if (kind == gpu::CYV_PRIM_IMAGE_QUAD || kind == gpu::CYV_PRIM_NINE_SLICE ||
            kind == gpu::CYV_PRIM_VIEWPORT_EMBED) {
            u32 slot = gpu::CYV_INVALID_INDEX;
            for (u32 s = 0; s < static_cast<u32>(slots.size()); ++s) {
                if (slots[s]->key == p.meta0.w) {
                    slot = s;
                    break;
                }
            }
            p.meta0.w = slot;
        }
    }

    UiTileBins bins;
    buildTileBins(prepared, W, H, gpu::CYV_UI_TILE_SIZE, bins);
    res.tileCount = bins.tilesX * bins.tilesY;
    res.binnedPrimitiveRefs = static_cast<u32>(bins.primIndices.size());

    const u32 primCount = static_cast<u32>(prepared.primitives.size());
    std::vector<Segment> segments;
    std::vector<BlurPlan> plans;
    segments.push_back(Segment{0u, primCount, -1, {}});
    for (u32 i = 0; i < primCount; ++i) {
        const gpu::GpuUiPrimitive& p = prepared.primitives[i];
        if (p.meta0.x != gpu::CYV_PRIM_BACKDROP_BLUR) {
            continue;
        }
        BlurPlan plan{};
        gpu::float4 region = p.bounds;
        f32 radius = p.params1.y;
        f32 downsample = 0.5f;
        f32 iterations = 3.0f;
        if (p.meta0.w < dl.backdropPasses.size()) {
            const gpu::GpuUiBackdropPassDesc& bp = dl.backdropPasses[p.meta0.w];
            region = {bp.region.x, bp.region.y, bp.region.x + bp.region.z, bp.region.y + bp.region.w};
            radius = bp.params.x;
            downsample = bp.params.y;
            iterations = bp.params.z;
        }
        if (req.runKawaseBackdropBlur && radius > 0.0f) {
            plan.iterations = static_cast<u32>(std::clamp(std::lround(iterations), 1l,
                                                          static_cast<long>(gpu::CYV_UI_MAX_KAWASE_LEVELS)));
            plan.downsample = (downsample > 0.0f) ? std::clamp(downsample, 1.0f / 16.0f, 1.0f) : 0.5f;
            // Kawase kernel at the coarsest level spans about (1 + offset) texels of 2^(n-1)/downsample pixels.
            const f32 coarseTexelPx = static_cast<f32>(1u << (plan.iterations - 1u)) / plan.downsample;
            plan.offset = (req.kawaseOffsetPx > 0.0f) ? req.kawaseOffsetPx
                                                      : std::clamp(radius / coarseTexelPx - 1.0f, 0.0f, 8.0f);
        } else {
            plan.iterations = 0; // passthrough: exact copy of what lies underneath
            plan.downsample = 1.0f;
            plan.offset = -0.5f;
        }
        plan.target = toPixelRect(region.x - 2.0f, region.y - 2.0f, region.z + 2.0f, region.w + 2.0f, W, H);
        const f32 reach = (plan.iterations == 0)
                              ? 2.0f
                              : (plan.offset + 2.0f) * 2.0f * static_cast<f32>(1u << plan.iterations) / plan.downsample;
        plan.work = toPixelRect(static_cast<f32>(plan.target.x0) - reach, static_cast<f32>(plan.target.y0) - reach,
                                static_cast<f32>(plan.target.x1) + reach, static_cast<f32>(plan.target.y1) + reach, W, H);
        if (plan.target.empty()) {
            continue; // fully off-target: the primitive is binned nowhere either
        }
        segments.back().end = i;
        segments.push_back(Segment{i, primCount, static_cast<i32>(plans.size()), {}});
        plans.push_back(std::move(plan));
    }
    // Dispatch area of every segment but the last: tile-aligned union of its primitive bounds.
    const u32 ts = gpu::CYV_UI_TILE_SIZE;
    for (usize s = 0; s < segments.size(); ++s) {
        Segment& seg = segments[s];
        if (s + 1 == segments.size()) {
            seg.area = {0u, 0u, W, H}; // last segment covers the frame (post effects run once, here)
            continue;
        }
        f32 x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (u32 i = seg.begin; i < seg.end; ++i) {
            const gpu::float4& b = prepared.primitives[i].bounds;
            x0 = std::min(x0, b.x);
            y0 = std::min(y0, b.y);
            x1 = std::max(x1, b.z);
            y1 = std::max(y1, b.w);
        }
        PixelRect r = (x1 > x0) ? toPixelRect(x0, y0, x1, y1, W, H) : PixelRect{};
        if (!r.empty()) {
            r.x0 = (r.x0 / ts) * ts;
            r.y0 = (r.y0 / ts) * ts;
            r.x1 = std::min(W, ((r.x1 + ts - 1u) / ts) * ts);
            r.y1 = std::min(H, ((r.y1 + ts - 1u) / ts) * ts);
        }
        seg.area = r;
    }

    // ---------------- Host data ----------------
    const usize pixelBytes = static_cast<usize>(W) * static_cast<usize>(H) * 4u;
    std::vector<u8> bgPixels = req.backgroundRgba;
    if (bgPixels.size() != pixelBytes) {
        bgPixels.resize(pixelBytes);
        for (u32 y = 0; y < H; ++y) {
            for (u32 x = 0; x < W; ++x) {
                const bool chk = (((x / 16) + (y / 16)) & 1u) != 0;
                const usize idx = (static_cast<usize>(y) * W + x) * 4u;
                bgPixels[idx + 0] = chk ? 220u : 30u;
                bgPixels[idx + 1] = chk ? 80u : static_cast<u8>((x * 200u) / W);
                bgPixels[idx + 2] = chk ? 40u : 190u;
                bgPixels[idx + 3] = 255u;
            }
        }
    }
    const bool atlasLoaded = req.fontAtlas && req.fontAtlas->isLoaded();
    const u32 atlasW = atlasLoaded ? req.fontAtlas->atlasWidth() : 4u;
    const u32 atlasH = atlasLoaded ? req.fontAtlas->atlasHeight() : 4u;
    const usize atlasBytes = static_cast<usize>(atlasW) * static_cast<usize>(atlasH) * 4u;
    std::vector<u8> atlasFallback;
    const u8* atlasData = nullptr;
    if (atlasLoaded && req.fontAtlas->rgbaPixels().size() >= atlasBytes) {
        atlasData = req.fontAtlas->rgbaPixels().data();
    } else {
        atlasFallback.assign(atlasBytes, 255u);
        atlasData = atlasFallback.data();
    }

    // ---------------- Buffers ----------------
    const VkMemoryPropertyFlags hostVis = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    GpuBuffer frameBuf, primBuf, clipBuf, matBuf, tileRangeBuf, tileIndexBuf, bgStaging, atlasStaging, readbackBuf;
    if (!createBuffer(sizeof(gpu::GpuUiFrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostVis, 0, frameBuf,
                      cleanup, err) ||
        !uploadBuffer(frameBuf, &dl.frameUniforms, sizeof(gpu::GpuUiFrameUniforms), err)) {
        return false;
    }
    auto makeStorage = [&](GpuBuffer& buf, const void* data, usize count, usize stride) {
        const usize bytes = std::max<usize>(count, 1) * stride;
        return createBuffer(bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostVis, 0, buf, cleanup, err) &&
               uploadBuffer(buf, data, count * stride, err);
    };
    if (!makeStorage(primBuf, prepared.primitives.data(), prepared.primitives.size(), sizeof(gpu::GpuUiPrimitive)) ||
        !makeStorage(clipBuf, prepared.clipRects.data(), prepared.clipRects.size(), sizeof(gpu::GpuUiClipRect)) ||
        !makeStorage(matBuf, dl.materials.data(), dl.materials.size(), sizeof(gpu::GpuUiMaterialUniforms)) ||
        !makeStorage(tileRangeBuf, bins.tileRanges.data(), bins.tileRanges.size(), sizeof(u32)) ||
        !makeStorage(tileIndexBuf, bins.primIndices.data(), bins.primIndices.size(), sizeof(u32))) {
        return false;
    }
    if (!createBuffer(pixelBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostVis, 0, bgStaging, cleanup, err) ||
        !uploadBuffer(bgStaging, bgPixels.data(), pixelBytes, err) ||
        !createBuffer(atlasBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostVis, 0, atlasStaging, cleanup, err) ||
        !uploadBuffer(atlasStaging, atlasData, atlasBytes, err) ||
        !createBuffer(pixelBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT, readbackBuf, cleanup,
                      err)) {
        return false;
    }
    std::vector<GpuBuffer> texStaging(slots.size());
    for (usize s = 0; s < slots.size(); ++s) {
        if (!createBuffer(slots[s]->rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostVis, 0, texStaging[s], cleanup,
                          err) ||
            !uploadBuffer(texStaging[s], slots[s]->rgba.data(), slots[s]->rgba.size(), err)) {
            return false;
        }
    }

    // ---------------- Images ----------------
    GpuImage outputImg, sceneImg, backdropImg, fontImg;
    if (!createImage(kTargetFormat, W, H,
                     VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                     outputImg, cleanup, err) ||
        // The scene snapshot must interpret the target's bytes the way the compositor does: sRGB-encoded
        // (decoded to linear by the sampler) or already linear (UNORM, sampled as-is).
        !createImage(req.srgbTarget ? kSceneFormat : kDataFormat, W, H,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, sceneImg, cleanup, err) ||
        !createImage(kBlurFormat, W, H,
                     VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                     backdropImg, cleanup, err) ||
        !createImage(kDataFormat, atlasW, atlasH, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, fontImg,
                     cleanup, err)) {
        return false;
    }
    std::vector<GpuImage> texImgs(slots.size());
    for (usize s = 0; s < slots.size(); ++s) {
        if (!createImage(slots[s]->srgb ? kSceneFormat : kDataFormat, slots[s]->width, slots[s]->height,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, texImgs[s], cleanup, err)) {
            return false;
        }
    }
    u32 kawaseDispatches = 0;
    for (BlurPlan& plan : plans) {
        if (plan.iterations == 0) {
            kawaseDispatches += 1;
            continue;
        }
        plan.levels.resize(plan.iterations);
        u32 lw = std::max(1u, static_cast<u32>(std::ceil(static_cast<f32>(W) * plan.downsample)));
        u32 lh = std::max(1u, static_cast<u32>(std::ceil(static_cast<f32>(H) * plan.downsample)));
        for (u32 k = 0; k < plan.iterations; ++k) {
            if (!createImage(kBlurFormat, lw, lh,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                             plan.levels[k], cleanup, err)) {
                return false;
            }
            lw = std::max(1u, (lw + 1u) / 2u);
            lh = std::max(1u, (lh + 1u) / 2u);
        }
        kawaseDispatches += 2u * plan.iterations;
    }

    // ---------------- Descriptors ----------------
    const VkDescriptorPoolSize poolSizes[] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 6},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2u + gpu::CYV_UI_MAX_TEXTURES + kawaseDispatches},
        {VK_DESCRIPTOR_TYPE_SAMPLER, 1u + kawaseDispatches},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u + kawaseDispatches},
    };
    VkDescriptorPoolCreateInfo dpCi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpCi.maxSets = 1u + kawaseDispatches;
    dpCi.poolSizeCount = static_cast<u32>(sizeof(poolSizes) / sizeof(poolSizes[0]));
    dpCi.pPoolSizes = poolSizes;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    CYV_VK_CHECK(vkCreateDescriptorPool(device, &dpCi, nullptr, &descPool));
    {
        VkDevice dev = device;
        cleanup.add([dev, descPool] { vkDestroyDescriptorPool(dev, descPool, nullptr); });
    }
    auto allocSet = [&](VkDescriptorSetLayout layout, VkDescriptorSet& out) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = descPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        CYV_VK_CHECK(vkAllocateDescriptorSets(device, &ai, &out));
        return true;
    };
    auto writeKawaseSet = [&](VkDescriptorSet set, VkImageView src, VkImageView dst) {
        const VkDescriptorImageInfo srcI{VK_NULL_HANDLE, src, VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorImageInfo sampI{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        const VkDescriptorImageInfo dstI{VK_NULL_HANDLE, dst, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet ws[3]{};
        ws[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &srcI};
        ws[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, &sampI};
        ws[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &dstI};
        vkUpdateDescriptorSets(device, 3, ws, 0, nullptr);
    };
    // Dispatch order per plan: down(scene->L0), down(L0->L1) ... up(L1->L0), up(L0->backdrop)
    for (BlurPlan& plan : plans) {
        const u32 n = plan.iterations;
        const u32 dispatches = (n == 0) ? 1u : 2u * n;
        plan.sets.resize(dispatches);
        for (u32 d = 0; d < dispatches; ++d) {
            if (!allocSet(kawaseDsl, plan.sets[d])) {
                return false;
            }
        }
        if (n == 0) {
            writeKawaseSet(plan.sets[0], sceneImg.view, backdropImg.view);
            continue;
        }
        writeKawaseSet(plan.sets[0], sceneImg.view, plan.levels[0].view);
        for (u32 k = 1; k < n; ++k) {
            writeKawaseSet(plan.sets[k], plan.levels[k - 1].view, plan.levels[k].view);
        }
        for (u32 k = n - 1; k >= 1; --k) {
            writeKawaseSet(plan.sets[n + (n - 1 - k)], plan.levels[k].view, plan.levels[k - 1].view);
        }
        writeKawaseSet(plan.sets[2 * n - 1], plan.levels[0].view, backdropImg.view);
    }

    VkDescriptorSet compSet = VK_NULL_HANDLE;
    if (!allocSet(compDsl, compSet)) {
        return false;
    }
    {
        const VkDescriptorBufferInfo bFrame{frameBuf.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo bPrim{primBuf.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo bClip{clipBuf.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo bMat{matBuf.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo bTileRanges{tileRangeBuf.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo bTileIndices{tileIndexBuf.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorImageInfo iFont{VK_NULL_HANDLE, fontImg.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo iBack{VK_NULL_HANDLE, backdropImg.view, VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorImageInfo iSamp{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        const VkDescriptorImageInfo iOut{VK_NULL_HANDLE, outputImg.view, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorImageInfo iTex[gpu::CYV_UI_MAX_TEXTURES]{};
        for (u32 s = 0; s < gpu::CYV_UI_MAX_TEXTURES; ++s) {
            // Unused slots alias the font atlas so every array element is a valid descriptor.
            iTex[s] = {VK_NULL_HANDLE, s < texImgs.size() ? texImgs[s].view : fontImg.view,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        }
        VkWriteDescriptorSet ws[11]{};
        const auto bufWrite = [&](u32 binding, VkDescriptorType type, const VkDescriptorBufferInfo* info) {
            return VkWriteDescriptorSet{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, binding, 0, 1, type,
                                        nullptr, info, nullptr};
        };
        const auto imgWrite = [&](u32 binding, u32 count, VkDescriptorType type, const VkDescriptorImageInfo* info) {
            return VkWriteDescriptorSet{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, compSet, binding, 0, count, type,
                                        info, nullptr, nullptr};
        };
        ws[0] = bufWrite(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &bFrame);
        ws[1] = bufWrite(1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bPrim);
        ws[2] = bufWrite(2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bClip);
        ws[3] = bufWrite(3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bMat);
        ws[4] = imgWrite(4, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &iFont);
        ws[5] = imgWrite(5, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &iBack);
        ws[6] = imgWrite(6, 1, VK_DESCRIPTOR_TYPE_SAMPLER, &iSamp);
        ws[7] = imgWrite(7, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &iOut);
        ws[8] = bufWrite(8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bTileRanges);
        ws[9] = bufWrite(9, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bTileIndices);
        ws[10] = imgWrite(10, gpu::CYV_UI_MAX_TEXTURES, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, iTex);
        vkUpdateDescriptorSets(device, 11, ws, 0, nullptr);
    }

    // ---------------- Command recording ----------------
    VkCommandBufferAllocateInfo cbAi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbAi.commandPool = cmdPool;
    cbAi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAi.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    CYV_VK_CHECK(vkAllocateCommandBuffers(device, &cbAi, &cmd));
    {
        VkDevice dev = device;
        VkCommandPool pool = cmdPool;
        cleanup.add([dev, pool, cmd] { vkFreeCommandBuffers(dev, pool, 1, &cmd); });
    }
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    CYV_VK_CHECK(vkBeginCommandBuffer(cmd, &bi));

    const VkPipelineStageFlags kTransfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    const VkPipelineStageFlags kCompute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

    // 1. Uploads. Target / scene / blur images live in GENERAL for the whole frame.
    imageBarrier(cmd, outputImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                 VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, kTransfer);
    imageBarrier(cmd, sceneImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                 VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, kTransfer);
    imageBarrier(cmd, backdropImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                 VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, kTransfer);
    imageBarrier(cmd, fontImg.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                 VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, kTransfer);
    for (const GpuImage& t : texImgs) {
        imageBarrier(cmd, t.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, kTransfer);
    }
    for (const BlurPlan& plan : plans) {
        for (const GpuImage& level : plan.levels) {
            imageBarrier(cmd, level.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                         VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, kTransfer);
        }
    }

    VkBufferImageCopy fullCopy{};
    fullCopy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    fullCopy.imageExtent = {W, H, 1};
    vkCmdCopyBufferToImage(cmd, bgStaging.buffer, outputImg.image, VK_IMAGE_LAYOUT_GENERAL, 1, &fullCopy);
    vkCmdCopyBufferToImage(cmd, bgStaging.buffer, sceneImg.image, VK_IMAGE_LAYOUT_GENERAL, 1, &fullCopy);

    // Blur pyramid images start black so texels outside a processed region are never garbage / NaN.
    const VkClearColorValue zero{};
    const VkImageSubresourceRange colorRange{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cmd, backdropImg.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &colorRange);
    for (const BlurPlan& plan : plans) {
        for (const GpuImage& level : plan.levels) {
            vkCmdClearColorImage(cmd, level.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &colorRange);
        }
    }

    VkBufferImageCopy atlasCopy{};
    atlasCopy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    atlasCopy.imageExtent = {atlasW, atlasH, 1};
    vkCmdCopyBufferToImage(cmd, atlasStaging.buffer, fontImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &atlasCopy);
    imageBarrier(cmd, fontImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, kTransfer, kCompute);
    for (usize s = 0; s < texImgs.size(); ++s) {
        VkBufferImageCopy texCopy{};
        texCopy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        texCopy.imageExtent = {texImgs[s].width, texImgs[s].height, 1};
        vkCmdCopyBufferToImage(cmd, texStaging[s].buffer, texImgs[s].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &texCopy);
        imageBarrier(cmd, texImgs[s].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     kTransfer, kCompute);
    }
    memoryBarrier(cmd, VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT |
                      VK_ACCESS_TRANSFER_WRITE_BIT,
                  kTransfer, kCompute | kTransfer);

    auto dispatchKawase = [&](VkPipeline pipe, VkDescriptorSet set, const GpuImage& dst, const PixelRect& fullRes,
                              f32 offset) {
        // Destination texels covering `fullRes` (full-resolution pixels)
        const f32 sx = static_cast<f32>(dst.width) / static_cast<f32>(W);
        const f32 sy = static_cast<f32>(dst.height) / static_cast<f32>(H);
        const PixelRect r = toPixelRect(static_cast<f32>(fullRes.x0) * sx, static_cast<f32>(fullRes.y0) * sy,
                                        static_cast<f32>(fullRes.x1) * sx, static_cast<f32>(fullRes.y1) * sy,
                                        dst.width, dst.height);
        if (r.empty()) {
            return;
        }
        gpu::GpuUiKawasePush push{};
        push.params = {1.0f / static_cast<f32>(dst.width), 1.0f / static_cast<f32>(dst.height), offset, 1.0f};
        push.region = {r.x0, r.y0, r.x1, r.y1};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, kawasePl, 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, kawasePl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
        vkCmdDispatch(cmd, (r.width() + kGroup - 1u) / kGroup, (r.height() + kGroup - 1u) / kGroup, 1);
        memoryBarrier(cmd, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, kCompute,
                      kCompute);
    };

    // 2. Segments: [blur pyramid] + tiled composite
    for (usize s = 0; s < segments.size(); ++s) {
        const Segment& seg = segments[s];
        const bool last = (s + 1 == segments.size());
        if (seg.blurPlan >= 0) {
            const BlurPlan& plan = plans[static_cast<usize>(seg.blurPlan)];
            // Snapshot what has been composited so far under the blur region into the scene image.
            VkImageCopy region{};
            region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.srcOffset = {static_cast<i32>(plan.work.x0), static_cast<i32>(plan.work.y0), 0};
            region.dstOffset = region.srcOffset;
            region.extent = {plan.work.width(), plan.work.height(), 1};
            memoryBarrier(cmd, VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
                          VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, kCompute, kTransfer);
            vkCmdCopyImage(cmd, outputImg.image, VK_IMAGE_LAYOUT_GENERAL, sceneImg.image, VK_IMAGE_LAYOUT_GENERAL, 1,
                           &region);
            memoryBarrier(cmd, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, kTransfer, kCompute);

            const u32 n = plan.iterations;
            if (n == 0) {
                dispatchKawase(downPipe, plan.sets[0], backdropImg, plan.target, plan.offset);
            } else {
                for (u32 k = 0; k < n; ++k) {
                    dispatchKawase(downPipe, plan.sets[k], plan.levels[k], plan.work, plan.offset);
                }
                for (u32 k = n - 1; k >= 1; --k) {
                    dispatchKawase(upPipe, plan.sets[n + (n - 1 - k)], plan.levels[k - 1], plan.work, plan.offset);
                }
                dispatchKawase(upPipe, plan.sets[2 * n - 1], backdropImg, plan.target, plan.offset);
            }
            ++res.backdropPassesExecuted;
        }

        if (!last && (seg.area.empty() || seg.begin >= seg.end)) {
            continue;
        }
        gpu::GpuUiCompositePush push{};
        push.counts = {primCount, static_cast<u32>(prepared.clipRects.size()), static_cast<u32>(dl.materials.size()),
                       static_cast<u32>(texImgs.size())};
        u32 flags = req.srgbTarget ? gpu::CYV_COMPOSITE_FLAG_SRGB_TARGET : 0u;
        if (last) {
            flags |= gpu::CYV_COMPOSITE_FLAG_POST_FX;
        }
        push.range = {seg.begin, seg.end, flags, 0u};
        push.tiles = {bins.tilesX, bins.tilesY, bins.tileSize, 0u};
        push.origin = {seg.area.x0, seg.area.y0, 0u, 0u};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compPl, 0, 1, &compSet, 0, nullptr);
        vkCmdPushConstants(cmd, compPl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
        vkCmdDispatch(cmd, (seg.area.width() + kGroup - 1u) / kGroup, (seg.area.height() + kGroup - 1u) / kGroup, 1);
        memoryBarrier(cmd, VK_ACCESS_SHADER_WRITE_BIT,
                      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT, kCompute,
                      kCompute | kTransfer);
        ++res.compositeDispatches;
    }

    // 3. Readback: copy, then make the transfer write visible to the host.
    vkCmdCopyImageToBuffer(cmd, outputImg.image, VK_IMAGE_LAYOUT_GENERAL, readbackBuf.buffer, 1, &fullCopy);
    {
        VkBufferMemoryBarrier hb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        hb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        hb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        hb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        hb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        hb.buffer = readbackBuf.buffer;
        hb.offset = 0;
        hb.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(cmd, kTransfer, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &hb, 0, nullptr);
    }
    CYV_VK_CHECK(vkEndCommandBuffer(cmd));

    // ---------------- Submit & read back ----------------
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence = VK_NULL_HANDLE;
    CYV_VK_CHECK(vkCreateFence(device, &fci, nullptr, &fence));
    {
        VkDevice dev = device;
        cleanup.add([dev, fence] { vkDestroyFence(dev, fence, nullptr); });
    }
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    CYV_VK_CHECK(vkQueueSubmit(queue, 1, &si, fence));
    CYV_VK_CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, kFenceTimeoutNs));

    void* mapped = nullptr;
    CYV_VK_CHECK(vkMapMemory(device, readbackBuf.memory, 0, VK_WHOLE_SIZE, 0, &mapped));
    if (!readbackBuf.coherent) {
        VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
        range.memory = readbackBuf.memory;
        range.size = VK_WHOLE_SIZE;
        const VkResult invRes = vkInvalidateMappedMemoryRanges(device, 1, &range);
        if (invRes != VK_SUCCESS) {
            vkUnmapMemory(device, readbackBuf.memory);
            CYV_VK_CHECK(invRes);
        }
    }
    res.outputRgba.resize(pixelBytes);
    std::memcpy(res.outputRgba.data(), mapped, pixelBytes);
    vkUnmapMemory(device, readbackBuf.memory);
    return true;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
VulkanUiRunner::VulkanUiRunner() : impl_(std::make_unique<Impl>()) {}
VulkanUiRunner::~VulkanUiRunner() = default;

bool VulkanUiRunner::initialize(const GpuUiRunnerConfig& config) {
    impl_->shutdown();
    impl_->error.clear();
    if (!impl_->initialize(config, impl_->error)) {
        impl_->shutdown();
        return false;
    }
    return true;
}

void VulkanUiRunner::shutdown() noexcept { impl_->shutdown(); }
bool VulkanUiRunner::isInitialized() const noexcept { return impl_->initialized; }
bool VulkanUiRunner::vulkanAvailable() const noexcept { return impl_->loaderAvailable; }
bool VulkanUiRunner::validationLayerActive() const noexcept { return impl_->validationActive; }
const std::string& VulkanUiRunner::deviceName() const noexcept { return impl_->deviceName; }
const std::string& VulkanUiRunner::errorMessage() const noexcept { return impl_->error; }
u32 VulkanUiRunner::totalValidationErrors() const noexcept { return impl_->validation.errors; }
u32 VulkanUiRunner::totalValidationWarnings() const noexcept { return impl_->validation.warnings; }

GpuUiRenderResult VulkanUiRunner::render(const GpuUiRenderRequest& req) {
    GpuUiRenderResult res{};
    res.vulkanAvailable = impl_->loaderAvailable;
    res.validationLayerActive = impl_->validationActive;
    res.deviceName = impl_->deviceName;
    std::string err;
    res.success = impl_->renderFrame(req, res, err); // per-frame objects are released before returning
    if (!res.success) {
        res.errorMessage = err.empty() ? std::string("render failed") : err;
        res.outputRgba.clear();
    }
    res.validationErrors = impl_->validation.errors - impl_->reportedErrors;
    res.validationWarnings = impl_->validation.warnings - impl_->reportedWarnings;
    impl_->reportedErrors = impl_->validation.errors;
    impl_->reportedWarnings = impl_->validation.warnings;
    return res;
}

GpuUiRenderResult renderDrawListOffscreenVulkan(const GpuUiRenderRequest& req) {
    CYV_TRACE_SCOPE("CyVitryx.renderDrawListOffscreenVulkan");
    if (!req.drawList || req.width == 0 || req.height == 0) {
        GpuUiRenderResult res{};
        res.errorMessage = "Invalid render request";
        return res;
    }
    VulkanUiRunner runner;
    if (!runner.initialize(GpuUiRunnerConfig{req.spvDir, req.enableValidation})) {
        GpuUiRenderResult res{};
        res.vulkanAvailable = runner.vulkanAvailable();
        res.deviceName = runner.deviceName();
        res.errorMessage = runner.errorMessage();
        res.validationErrors = runner.totalValidationErrors();
        res.validationWarnings = runner.totalValidationWarnings();
        return res;
    }
    GpuUiRenderResult res = runner.render(req);
    runner.shutdown();
    // One-shot: report every message of the runner's lifetime (instance/device teardown included).
    res.validationErrors = runner.totalValidationErrors();
    res.validationWarnings = runner.totalValidationWarnings();
    return res;
}

} // namespace cyvitryx::vk
