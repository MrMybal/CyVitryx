// CyVitryx - src/vulkan/VulkanUiRunner.h
// Opt-in headless Vulkan 1.3 offscreen UI runner (vendored volk, zero Vulkan headers in public CyVitryx::Core).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include <cyvitryx/render/DrawListBuilder.h>
#include <cyvitryx/text/FontAtlas.h>

#include <memory>
#include <string>
#include <vector>

namespace cyvitryx::vk {

// RGBA8 texture made available to Image / NineSlice / ViewportEmbed primitives whose
// GpuUiPrimitive::meta0.w (TextureId::raw() or viewportTextureSlot) equals `key`.
struct GpuUiTexture {
    u32 key = 0;
    u32 width = 0;
    u32 height = 0;
    std::vector<u8> rgba; // width * height * 4
    bool srgb = true;     // true: color texture with sRGB-encoded bytes (sampled through an sRGB view)
};

struct GpuUiRenderRequest {
    u32 width = 512;
    u32 height = 256;
    const UiDrawList* drawList = nullptr;
    const FontAtlas* fontAtlas = nullptr;
    // Optional RGBA8 background image (width * height * 4, sRGB-encoded); if empty, generates a
    // high-contrast scene pattern.
    std::vector<u8> backgroundRgba;
    // Up to gpu::CYV_UI_MAX_TEXTURES textures; primitives referencing an unknown key draw their tint only.
    std::vector<GpuUiTexture> textures;
    std::string spvDir;          // used by renderDrawListOffscreenVulkan (one-shot) only
    bool enableValidation = true; // used by renderDrawListOffscreenVulkan (one-shot) only
    // false: backdrop primitives see the unblurred content underneath them (no Kawase pyramid).
    bool runKawaseBackdropBlur = true;
    // Kawase sample offset in pyramid texels; <= 0 derives it from each pass's blurRadius.
    f32 kawaseOffsetPx = 0.0f;
    // true: the RGBA8 target holds sRGB-encoded bytes (blending still happens in linear light).
    bool srgbTarget = true;
};

struct GpuUiRenderResult {
    bool success = false;
    bool vulkanAvailable = false;
    // True only when VK_LAYER_KHRONOS_validation is enabled AND a debug messenger counts its messages.
    bool validationLayerActive = false;
    u32 validationErrors = 0;
    u32 validationWarnings = 0;
    u32 compositeDispatches = 0;    // one per primitive segment (segments split at backdrop blurs)
    u32 backdropPassesExecuted = 0; // Kawase pyramids run (one per visible backdrop-blur primitive)
    u32 tileCount = 0;
    u32 binnedPrimitiveRefs = 0; // sum of per-tile primitive list lengths
    std::string deviceName;
    std::string errorMessage;
    std::vector<u8> outputRgba; // width * height * 4
};

struct GpuUiRunnerConfig {
    std::string spvDir;
    bool enableValidation = true;
};

// Persistent headless runner: instance, device, pipelines and layouts are created once by initialize()
// and reused by every render(); per-frame buffers and images are created and released per call.
class VulkanUiRunner {
public:
    VulkanUiRunner();
    ~VulkanUiRunner();
    VulkanUiRunner(const VulkanUiRunner&) = delete;
    VulkanUiRunner& operator=(const VulkanUiRunner&) = delete;

    // Returns false (with errorMessage()) when Vulkan 1.3, a compute queue, the required formats or the
    // SPIR-V files are unavailable. vulkanAvailable() tells whether a Vulkan loader exists at all.
    bool initialize(const GpuUiRunnerConfig& config);
    void shutdown() noexcept;

    [[nodiscard]] bool isInitialized() const noexcept;
    [[nodiscard]] bool vulkanAvailable() const noexcept;
    [[nodiscard]] bool validationLayerActive() const noexcept;
    [[nodiscard]] const std::string& deviceName() const noexcept;
    [[nodiscard]] const std::string& errorMessage() const noexcept;

    // Validation messages counted since the previous render() (initialization included for the first one).
    [[nodiscard]] GpuUiRenderResult render(const GpuUiRenderRequest& req);

    // Cumulative validation counters (still readable after shutdown()).
    [[nodiscard]] u32 totalValidationErrors() const noexcept;
    [[nodiscard]] u32 totalValidationWarnings() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// One-shot helper: initialize a VulkanUiRunner from req.spvDir / req.enableValidation, render, shut down.
// Executes the full offscreen Vulkan 1.3 Slang UI compute pipeline (Kawase Blur + tiled UiComposite)
// and reads back the rendered RGBA8 image + validation layer error counts.
[[nodiscard]] GpuUiRenderResult renderDrawListOffscreenVulkan(const GpuUiRenderRequest& req);

} // namespace cyvitryx::vk
