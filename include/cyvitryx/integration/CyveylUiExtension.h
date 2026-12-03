// CyVitryx - integration/CyveylUiExtension.h
// Optional CyVitryx::CyveylExtension implementing cyveyl::renderer::IRenderExtension
// (RenderStage::UiOverlay + diegetic 3D WorldSpaceUi in TransparentAndVolumetric).
// Shares Cyveyl's single VkDevice and BindlessHeap — never creates a second VkDevice.
//
// EXPERIMENTAL — no GPU rendering yet. Cyveyl compute/graphics pipelines only expose its global bindless
// descriptor set (set 0) plus push constants, whereas UiComposite.slang / UiBackdropBlur.slang bind their
// resources through dedicated descriptor-set bindings. Until bindless variants of those shaders exist, the
// extension records NO RenderGraph pass (no empty pass, no useless barrier): it registers the CyVitryx Slang
// include directories with Cyveyl's ShaderSystem and reports the UI content it could not render in
// CyveylUiStats::skipped*. Render UiDrawList with your own backend (see the headless VulkanRunner GPU tests).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include <cyveyl/Cyveyl.h>
#include <cyvitryx/render/DrawListBuilder.h>
#include <cyvitryx/text/FontAtlas.h>
#include <cyvitryx/world/WorldSpaceUi.h>

#include <filesystem>
#include <vector>

namespace cyvitryx::integration {

struct WorldSpaceUiDrawEntry {
    const WorldSpacePanel* panel = nullptr;
    const UiDrawList* drawList = nullptr;
};

struct CyveylUiStats {
    // RenderGraph passes recorded (always 0 while CyveylUiExtension::kRecordsGpuPasses is false).
    u64 overlayPassesRecorded = 0;
    u64 backdropPassesRecorded = 0;
    u64 worldPanelPassesRecorded = 0;
    // Stages that had UI content to draw but recorded nothing (experimental extension, see header comment).
    u64 skippedOverlayStages = 0;
    u64 skippedWorldPanelStages = 0;
    u64 committedFrames = 0;
    u64 discardedFrames = 0;
};

class CyveylUiExtension final : public cyveyl::renderer::IRenderExtension {
public:
    // False until UiComposite / UiBackdropBlur have Cyveyl-bindless variants (see header comment).
    static constexpr bool kRecordsGpuPasses = false;

    CyveylUiExtension() = default;
    ~CyveylUiExtension() override = default;

    [[nodiscard]] std::string_view getName() const noexcept override { return "CyVitryxUi"; }

    [[nodiscard]] cyveyl::renderer::RenderStageMask getSupportedStages() const noexcept override {
        return cyveyl::renderer::RenderStageMask::TransparentAndVolumetric |
               cyveyl::renderer::RenderStageMask::UiOverlay;
    }

    // Slang include directories registered with Cyveyl's ShaderSystem in onRegister(). Paths are runtime data
    // (never baked into the library): pass the installed package locations, e.g. the CMake variables
    // ${CyVitryx_SHADERS_DIR} / ${CyVitryx_INCLUDE_DIR}, or the CYVITRYX_SHADERS_DIR /
    // CYVITRYX_SHARED_INCLUDE_DIR compile definitions CyVitryx::GpuShaders adds to your target.
    // Call before Renderer::registerExtension(); empty paths are skipped.
    void setShaderIncludeDirs(std::filesystem::path shadersDir, std::filesystem::path sharedIncludeDir = {}) {
        shadersDir_ = std::move(shadersDir);
        sharedIncludeDir_ = std::move(sharedIncludeDir);
    }
    [[nodiscard]] const std::filesystem::path& shadersDir() const noexcept { return shadersDir_; }
    [[nodiscard]] const std::filesystem::path& sharedIncludeDir() const noexcept { return sharedIncludeDir_; }

    [[nodiscard]] cyveyl::Status onRegister(cyveyl::renderer::ExtensionContext& ctx) override;
    void onUnregister() override;

    [[nodiscard]] cyveyl::Status recordPasses(cyveyl::renderer::RenderStage stage, cyveyl::graph::RenderGraph& rg,
                                              const cyveyl::renderer::FrameBlackboard& blackboard) override;

    void onFrameCommitted(cyveyl::u32 frameSlot) noexcept override;
    void onFrameDiscarded(cyveyl::u32 frameSlot) noexcept override;

    // Frame submission API (called by game/engine before Renderer::renderFrame). The pointers must stay valid
    // until the frame is recorded. clearWorldPanels() keeps the capacity (no per-frame allocation).
    void setOverlayDrawList(const UiDrawList* drawList) noexcept { overlayDrawList_ = drawList; }
    void setFontAtlas(const FontAtlas* atlas) noexcept { fontAtlas_ = atlas; }
    void clearWorldPanels() noexcept { worldPanels_.clear(); }
    void addWorldPanel(const WorldSpacePanel* panel, const UiDrawList* drawList) {
        if (panel && drawList) {
            worldPanels_.push_back({panel, drawList});
        }
    }

    [[nodiscard]] const CyveylUiStats& stats() const noexcept { return stats_; }
    [[nodiscard]] bool isRegistered() const noexcept { return device_ != nullptr; }

private:
    cyveyl::rhi::Device* device_ = nullptr;
    const cyveyl::rhi::BindlessHeap* bindlessHeap_ = nullptr;
    cyveyl::shader::ShaderSystem* shaderSystem_ = nullptr;

    std::filesystem::path shadersDir_;
    std::filesystem::path sharedIncludeDir_;

    const UiDrawList* overlayDrawList_ = nullptr;
    const FontAtlas* fontAtlas_ = nullptr;
    std::vector<WorldSpaceUiDrawEntry> worldPanels_;
    CyveylUiStats stats_{};
};

} // namespace cyvitryx::integration
