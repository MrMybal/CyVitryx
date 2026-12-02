// CyVitryx - render/DrawListBuilder.h
// API-agnostic batched UiDrawList builder (zero Vulkan headers, zero per-frame allocations in steady state).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/layout/LayoutTypes.h"
#include "cyvitryx/shared/GpuUiDraw.h"
#include "cyvitryx/widgets/Widget.h"

#include <vector>

namespace cyvitryx {

class FontAtlas;

struct UiDrawBatch {
    u32 firstPrimitive = 0;
    u32 primitiveCount = 0;
    u32 clipRectIndex = gpu::CYV_INVALID_INDEX;
    u32 materialIndex = gpu::CYV_INVALID_INDEX;
    u32 textureOrFontIndex = 0;
    UiLayer layer = UiLayer::Default;
    bool requiresBackdropPass = false;
    u32 backdropPassIndex = gpu::CYV_INVALID_INDEX;
};

struct UiDrawList {
    gpu::GpuUiFrameUniforms frameUniforms{};
    std::vector<gpu::GpuUiPrimitive> primitives;
    std::vector<gpu::GpuUiClipRect> clipRects;
    std::vector<gpu::GpuUiMaterialUniforms> materials;
    std::vector<gpu::GpuUiBackdropPassDesc> backdropPasses;
    std::vector<UiDrawBatch> batches;

    // Preserves allocated capacity so steady-state frames allocate 0 bytes.
    void clear() noexcept {
        primitives.clear();
        clipRects.clear();
        materials.clear();
        backdropPasses.clear();
        batches.clear();
    }

    void reserve(usize primCap, usize clipCap = 64, usize matCap = 64, usize batchCap = 64) {
        primitives.reserve(primCap);
        clipRects.reserve(clipCap);
        materials.reserve(matCap);
        batches.reserve(batchCap);
    }
};

struct DrawBuildContext {
    DisplayMetrics metrics{};
    f32 elapsedTime = 0.0f;
    f32 deltaTime = 0.0f;
    u32 frameIndex = 0;
    f32 hdrPeakNits = 80.0f;
    UiColorblindMode colorblindMode = UiColorblindMode::None;
    bool highContrast = false;
    bool reducedMotion = false;
    const FontAtlas* fontAtlas = nullptr; // optional: populates real MSDF/SDF glyph quads when provided
};

class DrawListBuilder {
public:
    DrawListBuilder();

    // Walks `tree` in layer / zOrder / tree order and fills `outList` with minimal batches.
    // Zero heap allocations in steady state when `outList` and internal scratch have capacity.
    void build(const WidgetTree& tree, const DrawBuildContext& ctx, UiDrawList& outList);

private:
    struct DrawItemRef {
        WidgetId id{};
        u16 layer = 0;
        i32 zOrder = 0;
        u32 treeOrder = 0;
        u32 clipIndex = gpu::CYV_INVALID_INDEX;
    };

    void collectRecursive(const WidgetTree& tree, WidgetId id, u32 activeClipIndex, UiDrawList& outList);
    void emitWidget(const WidgetNode& node, u32 clipIndex, const DrawBuildContext& ctx, UiDrawList& outList);
    void pushPrimitive(const gpu::GpuUiPrimitive& prim, UiLayer layer, bool isBackdrop, u32 backdropIdx,
                       UiDrawList& outList);

    std::vector<DrawItemRef> items_;
};

} // namespace cyvitryx
