// CyVitryx - src/integration/CyveylUiExtension.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/integration/CyveylUiExtension.h"
#include "debug/Trace.h"

namespace cyvitryx::integration {

cyveyl::Status CyveylUiExtension::onRegister(cyveyl::renderer::ExtensionContext& ctx) {
    device_ = &ctx.device;
    bindlessHeap_ = &ctx.bindlessHeap;
    shaderSystem_ = &ctx.shaderSystem;

    // Register CyVitryx Slang shader roots with Cyveyl's single shared ShaderSystem. The locations are supplied
    // at runtime (setShaderIncludeDirs) so that the installed library never embeds a build-tree path.
    if (!shadersDir_.empty()) {
        shaderSystem_->addDefaultIncludeDir(shadersDir_);
    }
    if (!sharedIncludeDir_.empty()) {
        shaderSystem_->addDefaultIncludeDir(sharedIncludeDir_);
    }
    return cyveyl::Status::ok();
}

void CyveylUiExtension::onUnregister() {
    device_ = nullptr;
    bindlessHeap_ = nullptr;
    shaderSystem_ = nullptr;
    overlayDrawList_ = nullptr;
    fontAtlas_ = nullptr;
    worldPanels_.clear();
}

cyveyl::Status CyveylUiExtension::recordPasses(cyveyl::renderer::RenderStage stage, cyveyl::graph::RenderGraph& rg,
                                               const cyveyl::renderer::FrameBlackboard& bb) {
    CYV_TRACE_SCOPE("CyVitryx.CyveylUiExtension.recordPasses");
    static_assert(!kRecordsGpuPasses, "update recordPasses() when GPU passes are implemented");
    (void)rg;
    // Experimental: no pass is recorded until bindless UI shaders exist (an empty pass would still make the
    // RenderGraph synthesize barriers on hdrColorTarget / ldrOutputTarget for nothing). Only account for
    // the UI content that was submitted but not rendered.
    if (stage == cyveyl::renderer::RenderStage::TransparentAndVolumetric && !worldPanels_.empty() &&
        bb.hdrColorTarget.valid()) {
        ++stats_.skippedWorldPanelStages;
    } else if (stage == cyveyl::renderer::RenderStage::UiOverlay && overlayDrawList_ != nullptr &&
               !overlayDrawList_->primitives.empty() && bb.ldrOutputTarget.valid()) {
        ++stats_.skippedOverlayStages;
    }
    return cyveyl::Status::ok();
}

void CyveylUiExtension::onFrameCommitted(cyveyl::u32 /*frameSlot*/) noexcept { ++stats_.committedFrames; }

void CyveylUiExtension::onFrameDiscarded(cyveyl::u32 /*frameSlot*/) noexcept { ++stats_.discardedFrames; }

} // namespace cyvitryx::integration
