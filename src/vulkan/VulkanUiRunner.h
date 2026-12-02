// CyVitryx - src/vulkan/VulkanUiRunner.h
// Opt-in headless Vulkan 1.3 offscreen UI runner (vendored volk, zero Vulkan headers in public CyVitryx::Core).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include <cyvitryx/render/DrawListBuilder.h>
#include <cyvitryx/text/FontAtlas.h>

#include <string>
#include <vector>

namespace cyvitryx::vk {

struct GpuUiRenderRequest {
    u32 width = 512;
    u32 height = 256;
    const UiDrawList* drawList = nullptr;
    const FontAtlas* fontAtlas = nullptr;
    // Optional RGBA8 background image (width * height * 4); if empty, generates a high-contrast scene pattern.
    std::vector<u8> backgroundRgba;
    std::string spvDir;
    bool enableValidation = true;
    bool runKawaseBackdropBlur = true;
    f32 kawaseOffsetPx = 2.0f;
};

struct GpuUiRenderResult {
    bool success = false;
    bool vulkanAvailable = false;
    bool validationLayerActive = false;
    u32 validationErrors = 0;
    u32 validationWarnings = 0;
    std::string deviceName;
    std::string errorMessage;
    std::vector<u8> outputRgba; // width * height * 4
};

// Executes the full offscreen Vulkan 1.3 Slang UI compute pipeline (Kawase Blur + UiComposite)
// and reads back the rendered RGBA8 image + validation layer error counts.
[[nodiscard]] GpuUiRenderResult renderDrawListOffscreenVulkan(const GpuUiRenderRequest& req);

} // namespace cyvitryx::vk
