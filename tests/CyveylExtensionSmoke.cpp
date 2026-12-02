// CyVitryx - tests/CyveylExtensionSmoke.cpp
// Verifies CyVitryx::CyveylExtension compiles cleanly against Cyveyl 2.0.1 IRenderExtension,
// exposes RenderStage::UiOverlay + TransparentAndVolumetric, and records RenderGraph passes.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>
#include <cyvitryx/integration/CyveylUiExtension.h>

#include <cstdio>
#include <cstdlib>

int main() {
    using namespace cyvitryx;
    using namespace cyvitryx::integration;

    CyveylUiExtension ext;
    if (ext.getName() != "CyVitryxUi") {
        std::fprintf(stderr, "Unexpected extension name\n");
        return EXIT_FAILURE;
    }
    const auto mask = ext.getSupportedStages();
    if (!cyveyl::renderer::hasStage(mask, cyveyl::renderer::RenderStage::UiOverlay) ||
        !cyveyl::renderer::hasStage(mask, cyveyl::renderer::RenderStage::TransparentAndVolumetric)) {
        std::fprintf(stderr, "Missing required RenderStage flags\n");
        return EXIT_FAILURE;
    }

    UiContext ui;
    ui.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});
    const WidgetId panel = widgets::createPanel(ui.tree(), ui.tree().root(), "HudOverlay");
    ui.tree().get(panel)->layout.width = Length::px(300.0f);
    ui.tree().get(panel)->layout.height = Length::px(120.0f);
    ui.tree().get(panel)->material = ui.materials().instantiate(ui.materials().frostedGlassId());
    ui.tree().get(panel)->hasCustomMaterial = true;
    ui.update(1.0f / 60.0f);

    UiDrawList drawList;
    ui.buildDrawList(drawList);
    ext.setOverlayDrawList(&drawList);

    WorldSpacePanel worldPanel;
    ext.addWorldPanel(&worldPanel, &drawList);

    // Record passes into a standalone Cyveyl RenderGraph using synthetic blackboard handles
    cyveyl::graph::RenderGraph rg;
    cyveyl::rhi::TextureDesc texDesc{};
    texDesc.extent = {1280, 720, 1};
    texDesc.format = cyveyl::rhi::Format::RGBA8_UNORM;
    texDesc.usage = cyveyl::rhi::TextureUsage::ColorAttachment | cyveyl::rhi::TextureUsage::Storage |
                    cyveyl::rhi::TextureUsage::Sampled;
    const auto ldr = rg.createTexture("LDR", texDesc);
    const auto hdr = rg.createTexture("HDR", texDesc);

    cyveyl::renderer::FrameBlackboard bb{};
    bb.ldrOutputTarget = ldr;
    bb.hdrColorTarget = hdr;

    if (!ext.recordPasses(cyveyl::renderer::RenderStage::TransparentAndVolumetric, rg, bb).ok()) {
        std::fprintf(stderr, "WorldSpaceUi pass recording failed\n");
        return EXIT_FAILURE;
    }
    if (!ext.recordPasses(cyveyl::renderer::RenderStage::UiOverlay, rg, bb).ok()) {
        std::fprintf(stderr, "UiOverlay pass recording failed\n");
        return EXIT_FAILURE;
    }
    ext.onFrameCommitted(0);

    if (ext.stats().worldPanelPassesRecorded != 1 || ext.stats().backdropPassesRecorded != 1 ||
        ext.stats().overlayPassesRecorded != 1 || ext.stats().committedFrames != 1) {
        std::fprintf(stderr, "Unexpected CyveylUiStats counts\n");
        return EXIT_FAILURE;
    }

    std::printf("CyVitryx CyveylExtensionSmoke PASSED (UiOverlay + Kawase Backdrop + WorldSpaceUi passes verified)\n");
    return EXIT_SUCCESS;
}
