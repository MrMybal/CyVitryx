// CyVitryx - integration/CyveylUiExtension.h
// Optional CyVitryx::CyveylExtension implementing cyveyl::renderer::IRenderExtension
// (RenderStage::UiOverlay + diegetic 3D WorldSpaceUi in TransparentAndVolumetric).
// Shares Cyveyl's single VkDevice and BindlessHeap — never creates a second VkDevice.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include <cyveyl/Cyveyl.h>
#include <cyvitryx/render/DrawListBuilder.h>
#include <cyvitryx/text/FontAtlas.h>
#include <cyvitryx/world/WorldSpaceUi.h>

#include <vector>

namespace cyvitryx::integration {

struct WorldSpaceUiDrawEntry {
    const WorldSpacePanel* panel = nullptr;
    const UiDrawList* drawList = nullptr;
};

struct CyveylUiStats {
    u64 overlayPassesRecorded = 0;
    u64 backdropPassesRecorded = 0;
    u64 worldPanelPassesRecorded = 0;
    u64 committedFrames = 0;
    u64 discardedFrames = 0;
};

class CyveylUiExtension final : public cyveyl::renderer::IRenderExtension {
public:
    CyveylUiExtension() = default;
    ~CyveylUiExtension() override = default;

    [[nodiscard]] std::string_view getName() const noexcept override { return "CyVitryxUi"; }

    [[nodiscard]] cyveyl::renderer::RenderStageMask getSupportedStages() const noexcept override {
        return cyveyl::renderer::RenderStageMask::TransparentAndVolumetric |
               cyveyl::renderer::RenderStageMask::UiOverlay;
    }

    [[nodiscard]] cyveyl::Status onRegister(cyveyl::renderer::ExtensionContext& ctx) override;
    void onUnregister() override;

    [[nodiscard]] cyveyl::Status recordPasses(cyveyl::renderer::RenderStage stage, cyveyl::graph::RenderGraph& rg,
                                              const cyveyl::renderer::FrameBlackboard& blackboard) override;

    void onFrameCommitted(cyveyl::u32 frameSlot) noexcept override;
    void onFrameDiscarded(cyveyl::u32 frameSlot) noexcept override;

    // Frame submission API (called by game/engine before Renderer::renderFrame)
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

    const UiDrawList* overlayDrawList_ = nullptr;
    const FontAtlas* fontAtlas_ = nullptr;
    std::vector<WorldSpaceUiDrawEntry> worldPanels_;
    CyveylUiStats stats_{};
};

} // namespace cyvitryx::integration
