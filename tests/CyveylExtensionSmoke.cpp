// CyVitryx - tests/CyveylExtensionSmoke.cpp
// Verifies CyVitryx::CyveylExtension against Cyveyl 2.3.0 IRenderExtension:
// - exposes RenderStage::UiOverlay + TransparentAndVolumetric;
// - experimental contract: records no (empty) RenderGraph pass, reports skipped UI content instead;
// - the frame graph around it compiles headlessly (CPU contract validation, no GPU required);
// - when a Vulkan device is available: onRegister() with runtime shader include dirs, then the graph is
//   compiled against the device, executed and submitted.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>
#include <cyvitryx/integration/CyveylUiExtension.h>

#include <cstdio>
#include <cstdlib>
#include <utility>

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] CyveylExtensionSmoke.cpp:%d: %s\n", line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

struct FrameGraph {
    cyveyl::graph::RenderGraph rg;
    cyveyl::renderer::FrameBlackboard bb{};
    cyveyl::u32 enginePass = 0;
};

// Minimal "engine" frame: an HDR + LDR target and one side-effect pass standing in for ToneMap.
void buildEngineFrame(FrameGraph& frame) {
    cyveyl::rhi::TextureDesc texDesc{};
    texDesc.extent = {256, 128, 1};
    texDesc.format = cyveyl::rhi::Format::RGBA8_UNORM;
    texDesc.usage = cyveyl::rhi::TextureUsage::ColorAttachment | cyveyl::rhi::TextureUsage::Storage |
                    cyveyl::rhi::TextureUsage::Sampled;
    frame.bb.ldrOutputTarget = frame.rg.createTexture("LDR", texDesc);
    frame.bb.hdrColorTarget = frame.rg.createTexture("HDR", texDesc);
    const auto ldr = frame.bb.ldrOutputTarget;
    frame.enginePass = frame.rg.addPass(
        "Engine_ToneMap", cyveyl::rhi::QueueType::Graphics,
        [ldr](cyveyl::graph::PassBuilder& b) {
            b.writeStorageTexture(ldr);
            b.setSideEffect(true);
        },
        [](const cyveyl::graph::RenderGraphContext&, cyveyl::rhi::CommandList&) {});
}

} // namespace

int main() {
    using namespace cyvitryx;
    using namespace cyvitryx::integration;

    CyveylUiExtension ext;
    CHECK(ext.getName() == "CyVitryxUi");
    const auto mask = ext.getSupportedStages();
    CHECK(cyveyl::renderer::hasStage(mask, cyveyl::renderer::RenderStage::UiOverlay));
    CHECK(cyveyl::renderer::hasStage(mask, cyveyl::renderer::RenderStage::TransparentAndVolumetric));
    CHECK(!CyveylUiExtension::kRecordsGpuPasses);

#if defined(CYVITRYX_SHADERS_DIR) && defined(CYVITRYX_SHARED_INCLUDE_DIR)
    ext.setShaderIncludeDirs(CYVITRYX_SHADERS_DIR, CYVITRYX_SHARED_INCLUDE_DIR);
#endif
    CHECK(!ext.shadersDir().empty());

    UiContext ui;
    ui.setDisplayMetrics({256.0f, 128.0f, 1.0f, {}});
    const WidgetId panel = widgets::createPanel(ui.tree(), ui.tree().root(), "HudOverlay");
    ui.tree().get(panel)->layout.width = Length::px(120.0f);
    ui.tree().get(panel)->layout.height = Length::px(60.0f);
    ui.tree().get(panel)->material = ui.materials().instantiate(ui.materials().frostedGlassId());
    ui.tree().get(panel)->hasCustomMaterial = true;
    ui.update(1.0f / 60.0f);

    UiDrawList drawList;
    ui.buildDrawList(drawList);
    CHECK(!drawList.primitives.empty());
    ext.setOverlayDrawList(&drawList);

    WorldSpacePanel worldPanel;
    ext.addWorldPanel(&worldPanel, &drawList);

    // 1. Headless: record into an engine frame graph and compile it (pure CPU contract validation).
    FrameGraph frame;
    buildEngineFrame(frame);
    CHECK(ext.recordPasses(cyveyl::renderer::RenderStage::TransparentAndVolumetric, frame.rg, frame.bb).isOk());
    CHECK(ext.recordPasses(cyveyl::renderer::RenderStage::UiOverlay, frame.rg, frame.bb).isOk());
    const cyveyl::Status compiled = frame.rg.compile(nullptr);
    CHECK(compiled.isOk());
    if (!compiled.isOk()) {
        std::fprintf(stderr, "RenderGraph::compile failed: %s\n", compiled.message.c_str());
    }
    // Only the engine pass exists: the extension added no empty pass (and therefore no barrier).
    CHECK(frame.rg.report().executionOrder.size() == 1);
    CHECK(frame.rg.report().culledPasses.empty());
    ext.onFrameCommitted(0);

    CHECK(ext.stats().overlayPassesRecorded == 0);
    CHECK(ext.stats().backdropPassesRecorded == 0);
    CHECK(ext.stats().worldPanelPassesRecorded == 0);
    CHECK(ext.stats().skippedOverlayStages == 1);
    CHECK(ext.stats().skippedWorldPanelStages == 1);
    CHECK(ext.stats().committedFrames == 1);

    // Nothing submitted -> nothing skipped.
    ext.setOverlayDrawList(nullptr);
    ext.clearWorldPanels();
    FrameGraph empty;
    buildEngineFrame(empty);
    CHECK(ext.recordPasses(cyveyl::renderer::RenderStage::UiOverlay, empty.rg, empty.bb).isOk());
    CHECK(ext.recordPasses(cyveyl::renderer::RenderStage::TransparentAndVolumetric, empty.rg, empty.bb).isOk());
    CHECK(ext.stats().skippedOverlayStages == 1);
    CHECK(ext.stats().skippedWorldPanelStages == 1);

    // 2. Optional GPU path: register on a real (headless) Cyveyl device, compile + execute the frame graph.
    cyveyl::rhi::DeviceDesc deviceDesc{};
    deviceDesc.applicationName = "CyVitryxCyveylSmoke";
    deviceDesc.enableValidation = false;
    deviceDesc.headless = true;
    auto deviceResult = cyveyl::rhi::createVulkanDevice(deviceDesc);
    if (!deviceResult.isOk()) {
        std::printf("CyveylExtensionSmoke: no Vulkan device, GPU execution skipped\n");
    } else {
        auto device = std::move(deviceResult.value());
        {
            cyveyl::shader::ShaderSystem shaders(device.get());
            cyveyl::renderer::ExtensionContext ctx{*device, device->bindlessHeap(), shaders, {}, {}, 3u};
            CHECK(ext.onRegister(ctx).isOk());
            CHECK(ext.isRegistered());

            ext.setOverlayDrawList(&drawList);
            FrameGraph gpuFrame;
            buildEngineFrame(gpuFrame);
            gpuFrame.bb.device = device.get();
            CHECK(ext.recordPasses(cyveyl::renderer::RenderStage::UiOverlay, gpuFrame.rg, gpuFrame.bb).isOk());
            const cyveyl::Status gpuCompiled = gpuFrame.rg.compile(device.get());
            CHECK(gpuCompiled.isOk());
            auto cmdResult = device->beginCommandList(cyveyl::rhi::QueueType::Graphics);
            CHECK(cmdResult.isOk());
            if (gpuCompiled.isOk() && cmdResult.isOk()) {
                auto cmd = std::move(cmdResult.value());
                auto transients = gpuFrame.rg.execute(*device, *cmd);
                CHECK(transients.isOk());
                CHECK(device->submitAndWait(std::move(cmd)).isOk());
                if (transients.isOk()) {
                    transients.value().release(*device);
                }
                ext.onFrameCommitted(1);
            }
            ext.onUnregister();
            CHECK(!ext.isRegistered());
        }
        CHECK(device->waitIdle().isOk());
    }

    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx CyveylExtensionSmoke FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx CyveylExtensionSmoke PASSED (experimental extension: no empty pass, graph compiles%s)\n",
                deviceResult.isOk() ? " and executes on GPU" : "");
    return EXIT_SUCCESS;
}
