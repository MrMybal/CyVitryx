// CyVitryx - tests/GpuUiParityRegression.cpp
// Jalon 4 validation: Offscreen Vulkan 1.3 rendering of a complete HUD with rounded SDF panel,
// MSDF text glyphs, Kawase BackdropBlur (FrostedGlass), Hologram & LiquidGauge Slang materials,
// Colorblind filter verification, and 0 Vulkan Validation Layer errors!
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>
#include "vulkan/VulkanUiRunner.h"

#include <cyskalyr/extra/Color.h>

#include <algorithm>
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

// 8-bit sRGB encoding of a linear channel (what an sRGB-encoded RGBA8 target must contain).
int srgb8(float linear) {
    return static_cast<int>(std::lround(cyskalyr::linearToSrgb(std::clamp(linear, 0.0f, 1.0f)) * 255.0f));
}

bool closeTo(int actual, int expected, int tol) { return std::abs(actual - expected) <= tol; }

// Second scene, rendered on a uniform black background with a persistent VulkanUiRunner:
// transforms (scaled widget + its label), single opacity with materials, DissolveMask, nested rounded clips,
// counter-clockwise radial gauge, textured Image / NineSlice, tile binning statistics.
void runFeatureScene(const cyvitryx::FontAtlas& fontAtlas) {
    using namespace cyvitryx;
    const u32 W = 256;
    const u32 H = 192;

    UiContext ctx;
    ctx.setDisplayMetrics({static_cast<f32>(W), static_cast<f32>(H), 1.0f, {}});
    ctx.setFontAtlas(&fontAtlas);
    WidgetTree& tree = ctx.tree();

    // A. 20x10 white panel at (20,20) scaled 3x about its center -> covers (0..60, 10..40) on screen.
    const WidgetId scaled = widgets::createPanel(tree, tree.root(), "Scaled");
    {
        WidgetNode* n = tree.get(scaled);
        n->layout.anchor = AnchorProps::topLeft(20.0f, 20.0f);
        n->layout.width = Length::px(20.0f);
        n->layout.height = Length::px(10.0f);
        n->inlineStyle.setBackground({1.0f, 1.0f, 1.0f, 1.0f})
            .setBorder(0.0f, {0.0f, 0.0f, 0.0f, 0.0f})
            .setCornerRadii(CornerRadii::all(0.0f));
        n->transform.scale = {3.0f, 3.0f};
    }
    // B. DissolveMask (progress 0) on a white panel at 50% opacity: material path, opacity applied once.
    const WidgetId half = widgets::createPanel(tree, tree.root(), "HalfDissolve");
    {
        WidgetNode* n = tree.get(half);
        n->layout.anchor = AnchorProps::topLeft(100.0f, 10.0f);
        n->layout.width = Length::px(40.0f);
        n->layout.height = Length::px(40.0f);
        n->inlineStyle.setBackground({1.0f, 1.0f, 1.0f, 1.0f}).setOpacity(0.5f);
        n->material = ctx.materials().instantiate(ctx.materials().dissolveMaskId());
        n->material.setScalar(Name("dissolveProgress"), 0.0f);
        n->material.setScalar(Name("edgeWidth"), 0.005f);
        n->hasCustomMaterial = true;
    }
    // C. DissolveMask fully dissolved: the base fill must disappear (material replaces it).
    const WidgetId gone = widgets::createPanel(tree, tree.root(), "Dissolved");
    {
        WidgetNode* n = tree.get(gone);
        n->layout.anchor = AnchorProps::topLeft(150.0f, 10.0f);
        n->layout.width = Length::px(40.0f);
        n->layout.height = Length::px(40.0f);
        n->inlineStyle.setBackground({1.0f, 1.0f, 1.0f, 1.0f});
        n->material = ctx.materials().instantiate(ctx.materials().dissolveMaskId());
        n->material.setScalar(Name("dissolveProgress"), 1.0f);
        n->hasCustomMaterial = true;
    }
    // D. Nested clips: rounded outer clip (radius 20) > square inner clip > white child filling everything.
    const WidgetId outerClip = widgets::createPanel(tree, tree.root(), "OuterClip");
    {
        WidgetNode* n = tree.get(outerClip);
        n->layout.anchor = AnchorProps::topLeft(10.0f, 100.0f);
        n->layout.width = Length::px(60.0f);
        n->layout.height = Length::px(60.0f);
        n->clipChildren = true;
        n->inlineStyle.setCornerRadii(CornerRadii::all(20.0f));
    }
    const WidgetId innerClip = widgets::createPanel(tree, outerClip, "InnerClip");
    {
        WidgetNode* n = tree.get(innerClip);
        n->layout.width = Length::px(60.0f);
        n->layout.height = Length::px(60.0f);
        n->clipChildren = true;
    }
    const WidgetId clipped = widgets::createPanel(tree, innerClip, "ClippedFill");
    {
        WidgetNode* n = tree.get(clipped);
        n->layout.width = Length::px(60.0f);
        n->layout.height = Length::px(60.0f);
        n->inlineStyle.setBackground({1.0f, 1.0f, 1.0f, 1.0f});
    }
    // E. Counter-clockwise radial gauge (start = pi, end = 0 -> lower half ring, span < 0).
    const WidgetId gauge = widgets::createRadialGauge(tree, tree.root(), 1.0f, 8.0f, "CcwGauge");
    {
        WidgetNode* n = tree.get(gauge);
        n->layout.anchor = AnchorProps::topLeft(90.0f, 100.0f);
        n->layout.width = Length::px(60.0f);
        n->layout.height = Length::px(60.0f);
        n->payload.startAngleRad = 3.14159265f;
        n->payload.endAngleRad = 0.0f;
        n->inlineStyle.setBackground({0.0f, 1.0f, 0.0f, 1.0f});
    }
    // F. Textured Image (2x2 texture: red, green / blue, white) and a NineSlice using it.
    const TextureId tex = TextureId::make(7, 1);
    const WidgetId image = widgets::createImage(tree, tree.root(), tex);
    {
        WidgetNode* n = tree.get(image);
        n->layout.anchor = AnchorProps::topLeft(170.0f, 100.0f);
        n->layout.width = Length::px(40.0f);
        n->layout.height = Length::px(40.0f);
    }

    // G. NineSlice over a 4x4 texture (1-texel red frame, green center) stretched to 48x32 with 1-texel insets.
    const TextureId frameTex = TextureId::make(8, 1);
    const WidgetId slice = widgets::createNineSlice(tree, tree.root(), frameTex, Edges{1.0f, 1.0f, 1.0f, 1.0f});
    {
        WidgetNode* n = tree.get(slice);
        n->layout.anchor = AnchorProps::topLeft(200.0f, 150.0f);
        n->layout.width = Length::px(48.0f);
        n->layout.height = Length::px(32.0f);
    }

    // H. FrostedGlass over a thin white UI stripe: the blur must see UI drawn before it, not just the scene.
    const WidgetId stripe = widgets::createPanel(tree, tree.root(), "Stripe");
    {
        WidgetNode* n = tree.get(stripe);
        n->layout.anchor = AnchorProps::topLeft(220.0f, 10.0f);
        n->layout.width = Length::px(4.0f);
        n->layout.height = Length::px(70.0f);
        n->inlineStyle.setBackground({1.0f, 1.0f, 1.0f, 1.0f})
            .setBorder(0.0f, {0.0f, 0.0f, 0.0f, 0.0f})
            .setCornerRadii(CornerRadii::all(0.0f));
    }
    const WidgetId glass = widgets::createPanel(tree, tree.root(), "GlassOverStripe");
    {
        WidgetNode* n = tree.get(glass);
        n->layout.anchor = AnchorProps::topLeft(205.0f, 15.0f);
        n->layout.width = Length::px(45.0f);
        n->layout.height = Length::px(60.0f);
        n->inlineStyle.setBackground({0.0f, 0.0f, 0.0f, 0.0f})
            .setBorder(0.0f, {0.0f, 0.0f, 0.0f, 0.0f})
            .setCornerRadii(CornerRadii::all(0.0f));
        n->material = ctx.materials().instantiate(ctx.materials().frostedGlassId());
        n->material.setScalar(Name("noiseGrain"), 0.0f);
        n->material.setScalar(Name("edgeHighlight"), 0.0f);
        n->hasCustomMaterial = true;
    }

    ctx.update(1.0f / 60.0f);
    UiDrawList dl;
    ctx.buildDrawList(dl);

    vk::VulkanUiRunner runner;
    vk::GpuUiRunnerConfig cfg{};
    cfg.spvDir = CYVITRYX_SPV_DIR;
    cfg.enableValidation = true;
    if (!runner.initialize(cfg)) {
        std::printf("Feature scene: runner unavailable (%s)\n", runner.errorMessage().c_str());
        CHECK(!runner.vulkanAvailable());
        return;
    }

    vk::GpuUiRenderRequest req{};
    req.width = W;
    req.height = H;
    req.drawList = &dl;
    req.fontAtlas = &fontAtlas;
    req.backgroundRgba.assign(static_cast<usize>(W) * H * 4u, 0u);
    for (usize i = 3; i < req.backgroundRgba.size(); i += 4) req.backgroundRgba[i] = 255u;
    vk::GpuUiTexture t{};
    t.key = tex.raw();
    t.width = 2;
    t.height = 2;
    t.rgba = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    req.textures.push_back(t);
    vk::GpuUiTexture frame{};
    frame.key = frameTex.raw();
    frame.width = 4;
    frame.height = 4;
    for (u32 y = 0; y < 4; ++y) {
        for (u32 x = 0; x < 4; ++x) {
            const bool border = x == 0 || y == 0 || x == 3 || y == 3;
            frame.rgba.insert(frame.rgba.end(), {static_cast<u8>(border ? 255 : 0), static_cast<u8>(border ? 0 : 255), 0, 255});
        }
    }
    req.textures.push_back(frame);

    const vk::GpuUiRenderResult res = runner.render(req);
    std::printf("Feature scene: success=%d errors=%u tiles=%u binnedRefs=%u prims=%zu dispatches=%u %s\n",
                res.success ? 1 : 0, res.validationErrors, res.tileCount, res.binnedPrimitiveRefs,
                dl.primitives.size(), res.compositeDispatches, res.errorMessage.c_str());
    CHECK(res.success);
    CHECK(res.validationErrors == 0);
    CHECK(res.tileCount == ((W + 15u) / 16u) * ((H + 15u) / 16u));
    CHECK(res.binnedPrimitiveRefs < res.tileCount * dl.primitives.size()); // tiles skip most primitives
    CHECK(res.compositeDispatches == 2);    // segment before the glass + segment starting at its blur
    CHECK(res.backdropPassesExecuted == 1);
    if (!res.success || res.outputRgba.size() != static_cast<usize>(W) * H * 4u) {
        return;
    }
    const auto& px = res.outputRgba;

    // A. Outside the untransformed rect but inside the scaled one: drawn (coarse reject uses the transformed AABB).
    const Pixel scaledEdge = samplePixel(px, W, 4, 14);
    const Pixel scaledOut = samplePixel(px, W, 4, 46);
    std::printf("A scaledEdge=(%u,%u,%u) scaledOut=(%u,%u,%u)\n", scaledEdge.r, scaledEdge.g, scaledEdge.b,
                scaledOut.r, scaledOut.g, scaledOut.b);
    CHECK(scaledEdge.r > 240 && scaledEdge.g > 240 && scaledEdge.b > 240);
    CHECK(scaledOut.r < 10);

    // B. 50% white over black in linear light = sRGB 188 (double opacity would give 137).
    int sum = 0;
    for (u32 y = 24; y < 32; ++y) {
        for (u32 x = 114; x < 122; ++x) {
            sum += samplePixel(px, W, x, y).g;
        }
    }
    const int halfMean = sum / 64;
    std::printf("B halfOpacityMean=%d (expected %d)\n", halfMean, srgb8(0.5f));
    CHECK(closeTo(halfMean, srgb8(0.5f), 6));

    // C. Fully dissolved: background stays black.
    const Pixel dissolved = samplePixel(px, W, 170, 30);
    std::printf("C dissolved=(%u,%u,%u)\n", dissolved.r, dissolved.g, dissolved.b);
    CHECK(dissolved.r < 8 && dissolved.g < 8 && dissolved.b < 8);

    // D. Corner of the outer rounded clip is clipped even through the square inner clip; center is white.
    const Pixel clipCorner = samplePixel(px, W, 12, 102);
    const Pixel clipCenter = samplePixel(px, W, 40, 130);
    std::printf("D clipCorner=(%u,%u,%u) clipCenter=(%u,%u,%u)\n", clipCorner.r, clipCorner.g, clipCorner.b,
                clipCenter.r, clipCenter.g, clipCenter.b);
    CHECK(clipCorner.r < 10);
    CHECK(clipCenter.r > 240);

    // E. Counter-clockwise gauge: ring visible below its center (atan2 y-down: angle pi/2 is inside (0..pi)).
    const Pixel ringBottom = samplePixel(px, W, 120, 156);
    const Pixel ringTop = samplePixel(px, W, 120, 103);
    std::printf("E ringBottom=(%u,%u,%u) ringTop=(%u,%u,%u)\n", ringBottom.r, ringBottom.g, ringBottom.b, ringTop.r,
                ringTop.g, ringTop.b);
    CHECK(ringBottom.g > 200);
    CHECK(ringTop.g < 10);

    // F. Texture sampled: top-left quadrant red, bottom-right white (texel centers of the 2x2 texture).
    const Pixel texTl = samplePixel(px, W, 175, 105);
    const Pixel texBr = samplePixel(px, W, 205, 135);
    std::printf("F texTL=(%u,%u,%u) texBR=(%u,%u,%u)\n", texTl.r, texTl.g, texTl.b, texBr.r, texBr.g, texBr.b);
    CHECK(texTl.r > 200 && texTl.g < 60 && texTl.b < 60);
    CHECK(texBr.r > 200 && texBr.g > 200 && texBr.b > 200);

    // G. 9-slice: the 1-texel frame stays 1 pixel wide on screen, the center stretches.
    const Pixel sliceCenter = samplePixel(px, W, 224, 166);
    const Pixel sliceLeft = samplePixel(px, W, 200, 166);
    const Pixel sliceRight = samplePixel(px, W, 247, 166);
    const Pixel sliceInner = samplePixel(px, W, 214, 166); // stretched center, away from the bilinear frame seam
    std::printf("G slice center=(%u,%u,%u) left=(%u,%u,%u) right=(%u,%u,%u) inner=(%u,%u,%u)\n", sliceCenter.r,
                sliceCenter.g, sliceCenter.b, sliceLeft.r, sliceLeft.g, sliceLeft.b, sliceRight.r, sliceRight.g,
                sliceRight.b, sliceInner.r, sliceInner.g, sliceInner.b);
    CHECK(sliceCenter.g > 200 && sliceCenter.r < 40);
    CHECK(sliceLeft.r > 200 && sliceLeft.g < 40);
    CHECK(sliceRight.r > 200 && sliceRight.g < 40);
    CHECK(sliceInner.g > 200 && sliceInner.r < 40);

    // H. Inside the glass the stripe is blurred (not full white) and bleeds sideways, decreasing with distance.
    const Pixel glassOnStripe = samplePixel(px, W, 222, 45);
    const Pixel glassNear = samplePixel(px, W, 231, 45);
    const Pixel glassFar = samplePixel(px, W, 247, 45);
    std::printf("H glassOnStripe=(%u,%u,%u) near=(%u,%u,%u) far=(%u,%u,%u)\n", glassOnStripe.r, glassOnStripe.g,
                glassOnStripe.b, glassNear.r, glassNear.g, glassNear.b, glassFar.r, glassFar.g, glassFar.b);
    CHECK(glassOnStripe.g < 230);
    CHECK(glassNear.g > glassFar.g + 8);
    CHECK(glassNear.g > 20);

    // Persistent runner: a second frame reuses the same device/pipelines.
    const vk::GpuUiRenderResult again = runner.render(req);
    CHECK(again.success && again.validationErrors == 0 && again.outputRgba == res.outputRgba);
}

// Value-initialized primitive (identity transform, opaque fill, no border/shadow/clip) covering `r`.
cyvitryx::gpu::GpuUiPrimitive handBuiltRect(cyvitryx::gpu::float4 r, cyvitryx::gpu::float4 color) {
    cyvitryx::gpu::GpuUiPrimitive p{}; // transform0 all zero, bounds empty, meta0 = {ROUNDED_RECT, 0, 0, 0}
    p.rect = r;
    p.fillColor = color;
    p.params1 = {1.0f, 0.0f, 0.0f, 0.0f};
    p.meta0.z = cyvitryx::gpu::CYV_INVALID_INDEX; // no material
    return p;
}

// Hand-built FrostedGlass backdrop primitive that shows the backdrop unchanged (no tint, grain or rim).
void appendPassthroughGlass(cyvitryx::UiDrawList& dl, cyvitryx::gpu::float4 r, float blurRadius) {
    using namespace cyvitryx;
    gpu::GpuUiMaterialUniforms m{};
    m.header = {1u, gpu::CYV_EFFECT_FROSTED_GLASS, 0u, 0u};
    m.timeAndOpacity = {0.0f, 0.0f, 1.0f, 1.0f};
    m.backdropParams = {blurRadius, 0.0f, 1.0f, 0.0f}; // tintStrength 0, saturation 1
    m.tintColor = {0.0f, 0.0f, 0.0f, 1.0f};
    gpu::GpuUiPrimitive p = handBuiltRect(r, {1.0f, 1.0f, 1.0f, 1.0f});
    p.params1 = {1.0f, blurRadius, 0.0f, 0.0f};
    p.meta0 = {gpu::CYV_PRIM_BACKDROP_BLUR, gpu::CYV_INVALID_INDEX, static_cast<u32>(dl.materials.size()),
               gpu::CYV_INVALID_INDEX};
    dl.materials.push_back(m);
    dl.primitives.push_back(p);
}

// Primitives / clips appended by hand (value-initialized: zero matrix, clip parent 0) and a LINEAR
// (srgbTarget = false) target: passthrough backdrop is exact, Kawase blur works on linear values.
void runHandBuiltAndLinearTargetScene() {
    using namespace cyvitryx;
    const u32 W = 192;
    const u32 H = 64;

    vk::VulkanUiRunner runner;
    vk::GpuUiRunnerConfig cfg{};
    cfg.spvDir = CYVITRYX_SPV_DIR;
    cfg.enableValidation = true;
    if (!runner.initialize(cfg)) {
        std::printf("Hand-built scene: runner unavailable (%s)\n", runner.errorMessage().c_str());
        CHECK(!runner.vulkanAvailable());
        return;
    }

    vk::GpuUiRenderRequest req{};
    req.width = W;
    req.height = H;
    req.backgroundRgba.assign(static_cast<usize>(W) * H * 4u, 0u);
    for (usize i = 3; i < req.backgroundRgba.size(); i += 4) req.backgroundRgba[i] = 255u;

    // 1. Hand-built primitive (zero matrix) + hand-built clip (zero matrix, meta.x = 0 = itself).
    {
        UiDrawList dl;
        dl.primitives.push_back(handBuiltRect({8.0f, 8.0f, 16.0f, 16.0f}, {1.0f, 0.0f, 0.0f, 1.0f}));
        gpu::GpuUiPrimitive clipped = handBuiltRect({40.0f, 8.0f, 32.0f, 16.0f}, {0.0f, 1.0f, 0.0f, 1.0f});
        clipped.flags0.x = gpu::CYV_PRIM_FLAG_HAS_CLIP;
        clipped.meta0.y = 0u;
        dl.primitives.push_back(clipped);
        gpu::GpuUiClipRect clip{};
        clip.rect = {40.0f, 8.0f, 15.5f, 16.0f}; // left half of the green rect, fractional right edge
        dl.clipRects.push_back(clip);
        req.drawList = &dl;
        req.fontAtlas = nullptr; // no text: the runner binds a placeholder atlas
        const vk::GpuUiRenderResult res = runner.render(req);
        CHECK(res.success && res.validationErrors == 0);
        if (res.success && res.outputRgba.size() == static_cast<usize>(W) * H * 4u) {
            const Pixel red = samplePixel(res.outputRgba, W, 16, 16);
            const Pixel inClip = samplePixel(res.outputRgba, W, 48, 16);
            const Pixel clipEdge = samplePixel(res.outputRgba, W, 55, 16); // center 55.5 on the clip edge
            const Pixel outClip = samplePixel(res.outputRgba, W, 64, 16);
            std::printf("Hand-built: red=(%u,%u,%u) inClip=(%u,%u,%u) clipEdge=(%u,%u,%u) outClip=(%u,%u,%u)\n", red.r,
                        red.g, red.b, inClip.r, inClip.g, inClip.b, clipEdge.r, clipEdge.g, clipEdge.b, outClip.r,
                        outClip.g, outClip.b);
            CHECK(red.r > 250 && red.g < 5);
            CHECK(inClip.g > 250 && inClip.r < 5);
            // One clip evaluation (not 32 of the same clip): the AA edge pixel has 50% coverage.
            CHECK(closeTo(clipEdge.g, srgb8(0.5f), 4));
            CHECK(outClip.g < 5);
        }
    }

    // 2. Passthrough backdrop on a gradient: exact copy, for an sRGB-encoded AND a linear target.
    for (usize i = 0; i < req.backgroundRgba.size(); i += 4) {
        const usize pix = i / 4u;
        const u32 x = static_cast<u32>(pix % W);
        const u32 y = static_cast<u32>(pix / W);
        req.backgroundRgba[i + 0] = static_cast<u8>((x * 5u + y) & 255u);
        req.backgroundRgba[i + 1] = static_cast<u8>((x + y * 3u) & 255u);
        req.backgroundRgba[i + 2] = static_cast<u8>((255u - x) & 255u);
    }
    for (int srgb = 0; srgb < 2; ++srgb) {
        UiDrawList dl;
        appendPassthroughGlass(dl, {16.0f, 8.0f, 160.0f, 48.0f}, 0.0f);
        req.drawList = &dl;
        req.srgbTarget = srgb != 0;
        req.runKawaseBackdropBlur = false;
        const vk::GpuUiRenderResult res = runner.render(req);
        CHECK(res.success && res.validationErrors == 0 && res.backdropPassesExecuted == 1);
        if (!res.success || res.outputRgba.size() != req.backgroundRgba.size()) {
            continue;
        }
        int maxDiff = 0;
        for (u32 y = 10; y < 54; ++y) {
            for (u32 x = 18; x < 174; ++x) {
                const usize idx = (static_cast<usize>(y) * W + x) * 4u;
                for (usize c = 0; c < 3; ++c) {
                    maxDiff = std::max(maxDiff, std::abs(static_cast<int>(res.outputRgba[idx + c]) -
                                                         static_cast<int>(req.backgroundRgba[idx + c])));
                }
            }
        }
        std::printf("Passthrough backdrop (srgbTarget=%d): max channel diff %d\n", srgb, maxDiff);
        CHECK(maxDiff <= 1);
    }

    // 3. Kawase blur on a LINEAR target: a 64 | 192 step is smoothed across the edge, flat areas keep their value.
    for (usize i = 0; i < req.backgroundRgba.size(); i += 4) {
        const u32 x = static_cast<u32>((i / 4u) % W);
        const u8 v = static_cast<u8>(x < W / 2u ? 64u : 192u);
        req.backgroundRgba[i + 0] = v;
        req.backgroundRgba[i + 1] = v;
        req.backgroundRgba[i + 2] = v;
    }
    {
        UiDrawList dl;
        appendPassthroughGlass(dl, {16.0f, 8.0f, 160.0f, 48.0f}, 6.0f);
        req.drawList = &dl;
        req.srgbTarget = false;
        req.runKawaseBackdropBlur = true;
        const vk::GpuUiRenderResult res = runner.render(req);
        CHECK(res.success && res.validationErrors == 0 && res.backdropPassesExecuted == 1);
        if (res.success && res.outputRgba.size() == req.backgroundRgba.size()) {
            const Pixel farLeft = samplePixel(res.outputRgba, W, 24, 32);
            const Pixel nearLeft = samplePixel(res.outputRgba, W, 93, 32);
            const Pixel nearRight = samplePixel(res.outputRgba, W, 98, 32);
            const Pixel farRight = samplePixel(res.outputRgba, W, 168, 32);
            std::printf("Linear-target blur: farLeft=%u nearLeft=%u nearRight=%u farRight=%u\n", farLeft.g, nearLeft.g,
                        nearRight.g, farRight.g);
            CHECK(closeTo(farLeft.g, 64, 3));   // an sRGB-decoded scene would give ~13
            CHECK(closeTo(farRight.g, 192, 3)); // ... and ~134 here
            CHECK(nearLeft.g > 70 && nearLeft.g < nearRight.g && nearRight.g < 186);
        }
    }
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
        // 1. Center of green SDF circle (56, 226): linear (0.1, 0.95, 0.25) stored sRGB-encoded in the target.
        const Pixel dotPx = samplePixel(res.outputRgba, W, 56, 226);
        CHECK(closeTo(dotPx.r, srgb8(0.1f), 2) && closeTo(dotPx.g, srgb8(0.95f), 2) && closeTo(dotPx.b, srgb8(0.25f), 2));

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

    runFeatureScene(fontAtlas);
    runHandBuiltAndLinearTargetScene();

    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx GpuUiParityRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx GpuUiParityRegression PASSED (SDF + MSDF + Kawase BackdropBlur + Custom Materials + 0 VVL errors)\n");
    return EXIT_SUCCESS;
}
