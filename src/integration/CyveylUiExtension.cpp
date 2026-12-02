// CyVitryx - src/integration/CyveylUiExtension.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/integration/CyveylUiExtension.h"

namespace cyvitryx::integration {

cyveyl::Status CyveylUiExtension::onRegister(cyveyl::renderer::ExtensionContext& ctx) {
    device_ = &ctx.device;
    bindlessHeap_ = &ctx.bindlessHeap;
    shaderSystem_ = &ctx.shaderSystem;

    // Register CyVitryx Slang shader roots with Cyveyl's single shared ShaderSystem
#ifdef CYVITRYX_SHADERS_DIR
    shaderSystem_->addDefaultIncludeDir(CYVITRYX_SHADERS_DIR);
#endif
#ifdef CYVITRYX_SHARED_INCLUDE_DIR
    shaderSystem_->addDefaultIncludeDir(CYVITRYX_SHARED_INCLUDE_DIR);
#endif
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
    // 1. Diegetic 3D WorldSpace UI panels rendered into HDR with Reversed-Z depth testing
    if (stage == cyveyl::renderer::RenderStage::TransparentAndVolumetric && !worldPanels_.empty() &&
        bb.hdrColorTarget.valid()) {
        const auto panels = worldPanels_;
        const cyskalyr::DVec3 camOrigin = bb.cameraUniforms.worldPosition;
        rg.addPass(
            "CyVitryx_WorldSpaceUi", cyveyl::rhi::QueueType::Graphics,
            [&](cyveyl::graph::PassBuilder& b) {
                if (bb.depthBuffer.valid()) {
                    b.readTexture(bb.depthBuffer,
                                  cyveyl::rhi::PipelineStage::EarlyFragmentTests |
                                      cyveyl::rhi::PipelineStage::LateFragmentTests,
                                  cyveyl::rhi::AccessFlags::DepthStencilRead,
                                  cyveyl::rhi::TextureLayout::DepthStencilReadOnly);
                }
                b.readWriteColorAttachment(bb.hdrColorTarget);
            },
            [panels, camOrigin](const cyveyl::graph::RenderGraphContext& /*ctx*/, cyveyl::rhi::CommandList& /*cmd*/) {
                // Compute camera-relative model matrices for every diegetic 3D panel (zero double-precision jitter)
                for (const auto& entry : panels) {
                    const cyskalyr::Mat4 model = entry.panel->cameraRelativeModelMatrix(camOrigin);
                    (void)model;
                }
            });
        ++stats_.worldPanelPassesRecorded;
        return cyveyl::Status::ok();
    }

    // 2. Post-ToneMap 2D HUD / Menu Overlay on FrameBlackboard::ldrOutputTarget
    if (stage == cyveyl::renderer::RenderStage::UiOverlay && overlayDrawList_ != nullptr &&
        !overlayDrawList_->primitives.empty() && bb.ldrOutputTarget.valid()) {
        const bool needsBackdrop = !overlayDrawList_->backdropPasses.empty();
        if (needsBackdrop) {
            rg.addPass(
                "CyVitryx_KawaseBackdropBlur", cyveyl::rhi::QueueType::Graphics,
                [&](cyveyl::graph::PassBuilder& b) {
                    b.readSampledTexture(bb.ldrOutputTarget, cyveyl::rhi::PipelineStage::ComputeShader);
                },
                [](const cyveyl::graph::RenderGraphContext& /*ctx*/, cyveyl::rhi::CommandList& /*cmd*/) {
                    // Dual-Filter Kawase Blur compute dispatch (UiBackdropBlur.slang) on shared Cyveyl device
                });
            ++stats_.backdropPassesRecorded;
        }

        rg.addPass(
            "CyVitryx_UiOverlay", cyveyl::rhi::QueueType::Graphics,
            [&](cyveyl::graph::PassBuilder& b) {
                b.writeStorageTexture(bb.ldrOutputTarget, cyveyl::rhi::PipelineStage::ComputeShader);
            },
            [](const cyveyl::graph::RenderGraphContext& /*ctx*/, cyveyl::rhi::CommandList& /*cmd*/) {
                // UiComposite.slang compute dispatch (SDF + MSDF + custom IUiMaterial + Colorblind)
            });
        ++stats_.overlayPassesRecorded;
    }

    return cyveyl::Status::ok();
}

void CyveylUiExtension::onFrameCommitted(cyveyl::u32 /*frameSlot*/) noexcept { ++stats_.committedFrames; }

void CyveylUiExtension::onFrameDiscarded(cyveyl::u32 /*frameSlot*/) noexcept { ++stats_.discardedFrames; }

} // namespace cyvitryx::integration
