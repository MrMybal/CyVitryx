// CyVitryx - tests/GpuUiParityRegression.cpp
// Jalon 4 validation: Offscreen Vulkan 1.3 rendering of a complete HUD with rounded SDF panel,
// MSDF text glyphs, Kawase BackdropBlur (FrostedGlass), Hologram & LiquidGauge Slang materials,
// Colorblind filter verification, and 0 Vulkan Validation Layer errors!
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>
#include "vulkan/VulkanUiRunner.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] GpuUiParityRegression.cpp:%d: %s\n", line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

struct Pixel {
    cyvitryx::u8 r, g, b, a;
};

Pixel samplePixel(const std::vector<cyvitryx::u8>& rgba, cyvitryx::u32 width, cyvitryx::u32 x, cyvitryx::u32 y) {
    const cyvitryx::usize idx = (static_cast<cyvitryx::usize>(y) * width + x) * 4u;
    return {rgba[idx + 0], rgba[idx + 1], rgba[idx + 2], rgba[idx + 3]};
}

} // namespace

int main() {
    using namespace cyvitryx;

    const u32 W = 512;
    const u32 H = 256;

    FontAtlas fontAtlas;
    FontAtlasConfig fcfg{};
    fcfg.pixelHeight = 32.0f;
    fcfg.pxRange = 4.0f;
    fcfg.mode = AtlasMode::Msdf;
    fontAtlas.buildFallbackAsciiAtlas(fcfg);

    UiContext ctx;
    ctx.setDisplayMetrics({static_cast<f32>(W), static_cast<f32>(H), 1.0f, {}});
    ctx.setFontAtlas(&fontAtlas);

    // 1. FrostedGlass panel on left half (tests Kawase BackdropBlur + rounded SDF + border)
    const WidgetId glass = widgets::createPanel(ctx.tree(), ctx.tree().root(), "GlassHud");
    {
        auto* n = ctx.tree().get(glass);
        n->layout.anchor = AnchorProps::topLeft(20.0f, 20.0f);
        n->layout.width = Length::px(220.0f);
        n->layout.height = Length::px(180.0f);
        n->inlineStyle.setBackground({0.05f, 0.08f, 0.12f, 0.3f})
            .setBorder(2.0f, {0.4f, 0.85f, 1.0f, 1.0f})
            .setCornerRadii(CornerRadii::all(14.0f));
        n->material = ctx.materials().instantiate(ctx.materials().frostedGlassId());
        n->hasCustomMaterial = true;
    }

    // 2. MSDF Text inside the FrostedGlass panel
    const WidgetId title = widgets::createText(ctx.tree(), glass, "HUD", 28.0f, "HudTitle");
    {
        auto* n = ctx.tree().get(title);
        n->layout.margin = Edges{16.0f, 16.0f, 0.0f, 0.0f};
        n->inlineStyle.setTextColor(Color::white());
    }

    // 3. LiquidGauge Slang material panel (top-right)
    const WidgetId hpGauge = widgets::createPanel(ctx.tree(), ctx.tree().root(), "LiquidHp");
    {
        auto* n = ctx.tree().get(hpGauge);
        n->layout.anchor = AnchorProps::topLeft(270.0f, 20.0f);
        n->layout.width = Length::px(200.0f);
        n->layout.height = Length::px(80.0f);
        n->inlineStyle.setBackground({0.05f, 0.05f, 0.08f, 0.9f}).setCornerRadii(CornerRadii::all(10.0f));
        n->material = ctx.materials().instantiate(ctx.materials().liquidGaugeId());
        n->material.setScalar(Name("fillRatio"), 0.80f);
        n->hasCustomMaterial = true;
    }

    // 4. Hologram Slang material panel (bottom-right)
    const WidgetId holo = widgets::createPanel(ctx.tree(), ctx.tree().root(), "HoloBadge");
    {
        auto* n = ctx.tree().get(holo);
        n->layout.anchor = AnchorProps::topLeft(270.0f, 120.0f);
        n->layout.width = Length::px(200.0f);
        n->layout.height = Length::px(80.0f);
        n->inlineStyle.setBackground({0.02f, 0.06f, 0.12f, 0.80f}).setCornerRadii(CornerRadii::all(8.0f));
        n->material = ctx.materials().instantiate(ctx.materials().hologramId());
        n->hasCustomMaterial = true;
    }

    // 5. Crisp solid green SDF circle badge at bottom-left for deterministic color verification
    const WidgetId badge = widgets::createVectorShape(ctx.tree(), ctx.tree().root(), 1, "StatusDot");
    {
        auto* n = ctx.tree().get(badge);
        n->layout.anchor = AnchorProps::topLeft(40.0f, 210.0f);
        n->layout.width = Length::px(32.0f);
        n->layout.height = Length::px(32.0f);
        n->inlineStyle.setBackground({0.1f, 0.95f, 0.25f, 1.0f});
    }

    ctx.update(1.0f / 60.0f);
    UiDrawList drawList;
    ctx.buildDrawList(drawList);
    CHECK(drawList.primitives.size() >= 6);
    CHECK(drawList.backdropPasses.size() == 1);

    vk::GpuUiRenderRequest req{};
    req.width = W;
    req.height = H;
    req.drawList = &drawList;
    req.fontAtlas = &fontAtlas;
    req.spvDir = CYVITRYX_SPV_DIR;
    req.enableValidation = true;
    req.runKawaseBackdropBlur = true;

    const vk::GpuUiRenderResult res = vk::renderDrawListOffscreenVulkan(req);
    std::printf("Vulkan GPU test device: %s (validation=%s, errors=%u, warnings=%u)\n",
                res.deviceName.empty() ? "(none)" : res.deviceName.c_str(),
                res.validationLayerActive ? "ON" : "UNAVAILABLE", res.validationErrors, res.validationWarnings);

    if (!res.vulkanAvailable) {
        std::printf("Vulkan loader unavailable on this host — skipping hardware execution.\n");
        return EXIT_SUCCESS;
    }

    CHECK(res.success);
    CHECK(res.validationErrors == 0);
    CHECK(res.outputRgba.size() == static_cast<usize>(W) * H * 4u);

    if (res.success && res.outputRgba.size() == static_cast<usize>(W) * H * 4u) {
        // 1. Center of green SDF circle (56, 226) must be bright green!
        const Pixel dotPx = samplePixel(res.outputRgba, W, 56, 226);
        CHECK(dotPx.g > 200 && dotPx.r < 60 && dotPx.b < 90);

        // 2. Bottom half of LiquidGauge (370, 85) must be strongly red (liquidColor = 0.95, 0.15, 0.22)!
        const Pixel liquidPx = samplePixel(res.outputRgba, W, 370, 85);
        CHECK(liquidPx.r > 140 && liquidPx.r > liquidPx.g + 60);

        // 3. Hologram panel interior (370, 160) shows cyan-blue scanline tint, and edge (274, 160) shows bright Fresnel glow!
        const Pixel holoPx = samplePixel(res.outputRgba, W, 370, 160);
        const Pixel holoEdgePx = samplePixel(res.outputRgba, W, 274, 160);
        std::printf("Sampled pixels: dot=(%u,%u,%u) liquid=(%u,%u,%u) holo=(%u,%u,%u) holoEdge=(%u,%u,%u) glass=(%u,%u,%u)\n",
                    dotPx.r, dotPx.g, dotPx.b, liquidPx.r, liquidPx.g, liquidPx.b, holoPx.r, holoPx.g, holoPx.b,
                    holoEdgePx.r, holoEdgePx.g, holoEdgePx.b, samplePixel(res.outputRgba, W, 118, 120).r,
                    samplePixel(res.outputRgba, W, 118, 120).g, samplePixel(res.outputRgba, W, 118, 120).b);
        CHECK(holoPx.b > holoPx.r + 25 && holoPx.g > holoPx.r + 15);
        CHECK(holoEdgePx.b > 110 && holoEdgePx.b > holoEdgePx.r + 60);

        // 3b. MSDF Text "HUD" inside GlassHud (x in [36..110], y in [36..68]) must contain crisp bright white glyph pixels!
        u32 brightGlyphPixels = 0;
        for (u32 y = 34; y < 74; ++y) {
            for (u32 x = 34; x < 120; ++x) {
                const Pixel p = samplePixel(res.outputRgba, W, x, y);
                if (p.r > 200 && p.g > 200 && p.b > 200) {
                    ++brightGlyphPixels;
                }
            }
        }
        CHECK(brightGlyphPixels >= 20);

        // 4. FrostedGlass interior (120, 120) must be blurred (variance lower than raw 16x16 checkerboard)
        //    and tinted dark cool glass.
        const Pixel glassPxA = samplePixel(res.outputRgba, W, 118, 120);
        const Pixel glassPxB = samplePixel(res.outputRgba, W, 134, 120);
        const int diffR = std::abs(static_cast<int>(glassPxA.r) - static_cast<int>(glassPxB.r));
        CHECK(diffR < 100); // Raw checkerboard jumps by 190 (220 vs 30); Kawase FrostedGlass smooths it!

        // 5. Verify Accessibility Colorblind mode (Achromatopsia) turns green circle grayscale!
        ctx.setAccessibility({UiColorblindMode::Achromatopsia, false, false, 1.0f});
        ctx.buildDrawList(drawList);
        const vk::GpuUiRenderResult cbRes = vk::renderDrawListOffscreenVulkan(req);
        CHECK(cbRes.success && cbRes.validationErrors == 0);
        const Pixel grayDot = samplePixel(cbRes.outputRgba, W, 56, 226);
        CHECK(std::abs(static_cast<int>(grayDot.r) - static_cast<int>(grayDot.g)) <= 2);
        CHECK(std::abs(static_cast<int>(grayDot.g) - static_cast<int>(grayDot.b)) <= 2);
    }

    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx GpuUiParityRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx GpuUiParityRegression PASSED (SDF + MSDF + Kawase BackdropBlur + Custom Materials + 0 VVL errors)\n");
    return EXIT_SUCCESS;
}
