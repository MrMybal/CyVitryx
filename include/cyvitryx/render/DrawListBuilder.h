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

// A contiguous range of primitives that a backend can submit without a pass break.
// The compute compositor evaluates clip, material and texture state per primitive, so batches only break
// on a layer change or on a backdrop-blur primitive (which needs the blur pass to run first).
// clipRectIndex / materialIndex / textureOrFontIndex hold the shared value of every primitive of the batch,
// or gpu::CYV_INVALID_INDEX when the batch mixes several values.
struct UiDrawBatch {
    u32 firstPrimitive = 0;
    u32 primitiveCount = 0;
    u32 clipRectIndex = gpu::CYV_INVALID_INDEX;
    u32 materialIndex = gpu::CYV_INVALID_INDEX;
    u32 textureOrFontIndex = gpu::CYV_INVALID_INDEX;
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

// 2D affine transform: screen = M * p + t (row-major M = [m00 m01; m10 m11]).
struct UiAffine2D {
    f32 m00 = 1.0f, m01 = 0.0f, m10 = 0.0f, m11 = 1.0f;
    f32 tx = 0.0f, ty = 0.0f;

    [[nodiscard]] static constexpr UiAffine2D identity() noexcept { return {}; }
    [[nodiscard]] constexpr Vec2 apply(Vec2 p) const noexcept {
        return {m00 * p.x + m01 * p.y + tx, m10 * p.x + m11 * p.y + ty};
    }
    // Returns parent ∘ local (local applied first).
    [[nodiscard]] static constexpr UiAffine2D compose(const UiAffine2D& parent, const UiAffine2D& local) noexcept {
        UiAffine2D r{};
        r.m00 = parent.m00 * local.m00 + parent.m01 * local.m10;
        r.m01 = parent.m00 * local.m01 + parent.m01 * local.m11;
        r.m10 = parent.m10 * local.m00 + parent.m11 * local.m10;
        r.m11 = parent.m10 * local.m01 + parent.m11 * local.m11;
        r.tx = parent.m00 * local.tx + parent.m01 * local.ty + parent.tx;
        r.ty = parent.m10 * local.tx + parent.m11 * local.ty + parent.ty;
        return r;
    }
    // Maps a screen point back through this transform. Returns false for a degenerate (zero-area) matrix.
    [[nodiscard]] bool inverseApply(Vec2 p, Vec2& out) const noexcept {
        const f32 det = m00 * m11 - m01 * m10;
        if (!(det > 1e-12f || det < -1e-12f)) {
            return false;
        }
        const f32 qx = p.x - tx;
        const f32 qy = p.y - ty;
        const f32 invDet = 1.0f / det;
        out = {(m11 * qx - m01 * qy) * invDet, (-m10 * qx + m00 * qy) * invDet};
        return true;
    }
    // Local transform of a widget: rotation/scale around its pivot, then translation.
    [[nodiscard]] static UiAffine2D fromWidget(const Transform2D& t, const Rect2f& layoutRect) noexcept;
    // Screen AABB (x0, y0, x1, y1) of `r` transformed by this matrix.
    [[nodiscard]] gpu::float4 transformAabb(f32 x0, f32 y0, f32 x1, f32 y1) const noexcept;
};

// Conservative screen-space AABB (x0, y0, x1, y1) of a primitive, including drop shadow, glyph outline,
// Bezier hull and 1px anti-aliasing, after its world transform. This is what DrawListBuilder stores in
// GpuUiPrimitive::bounds; backends call it for primitives appended by hand with empty bounds.
[[nodiscard]] gpu::float4 computePrimitiveBounds(const gpu::GpuUiPrimitive& prim) noexcept;
[[nodiscard]] constexpr bool boundsEmpty(const gpu::float4& b) noexcept { return !(b.z > b.x && b.w > b.y); }

// Normalizes entries appended by hand after DrawListBuilder (value-initialized `GpuUiPrimitive p{}` /
// `GpuUiClipRect c{}`) before they reach the GPU:
//   * an entry with EMPTY bounds and an all-zero 2x2 matrix gets the identity matrix (DrawListBuilder always
//     stores non-empty bounds, so a genuine scale-0 widget keeps its degenerate, invisible transform);
//   * primitives with empty bounds get computePrimitiveBounds();
//   * a clip whose parent index does not point to an EARLIER clip (meta.x >= own index, e.g. 0 for clip 0)
//     becomes a root clip (meta.x = CYV_INVALID_INDEX): parents are always emitted before their children.
void normalizeHandBuiltEntries(std::vector<gpu::GpuUiPrimitive>& primitives,
                               std::vector<gpu::GpuUiClipRect>& clipRects) noexcept;

// Per-tile primitive lists for the tiled UiComposite shader. Tile t covers pixels
// [tx*tileSize, (tx+1)*tileSize) x [ty*tileSize, (ty+1)*tileSize) with t = ty*tilesX + tx; its primitives are
// primIndices[tileRanges[2t] .. tileRanges[2t] + tileRanges[2t+1]) in ascending draw order.
struct UiTileBins {
    u32 tileSize = gpu::CYV_UI_TILE_SIZE;
    u32 tilesX = 0;
    u32 tilesY = 0;
    std::vector<u32> tileRanges;  // 2 entries per tile: first, count
    std::vector<u32> primIndices; // concatenated per-tile lists

    void clear() noexcept {
        tilesX = tilesY = 0;
        tileRanges.clear();
        primIndices.clear();
    }
};

// Bins every primitive of `list` (bounds ∩ clip-chain bounds) into tiles of a width x height target.
// Allocation-free once `out` has reached its steady-state capacity.
void buildTileBins(const UiDrawList& list, u32 width, u32 height, u32 tileSize, UiTileBins& out);

class DrawListBuilder {
public:
    DrawListBuilder();

    // Walks `tree` in layer / zOrder / tree order and fills `outList` with minimal batches.
    // Primitives entirely outside their clip chain or the viewport are culled on the CPU.
    // Zero heap allocations in steady state when `outList` and internal scratch have capacity.
    void build(const WidgetTree& tree, const DrawBuildContext& ctx, UiDrawList& outList);

private:
    struct DrawItemRef {
        WidgetId id{};
        u16 layer = 0;
        i32 zOrder = 0;
        u32 treeOrder = 0;
        u32 clipIndex = gpu::CYV_INVALID_INDEX;
        UiAffine2D world{};
    };

    void collectRecursive(const WidgetTree& tree, WidgetId id, u32 activeClipIndex, const UiAffine2D& parentWorld,
                          UiDrawList& outList);
    void emitWidget(const WidgetNode& node, u32 clipIndex, const UiAffine2D& world, const DrawBuildContext& ctx,
                    UiDrawList& outList);
    // Computes the primitive bounds, culls it against its clip chain / viewport and appends it.
    bool pushPrimitive(gpu::GpuUiPrimitive& prim, UiLayer layer, bool isBackdrop, u32 backdropIdx,
                       UiDrawList& outList);
    [[nodiscard]] bool isCulled(const gpu::GpuUiPrimitive& prim, const UiDrawList& outList) const noexcept;

    std::vector<DrawItemRef> items_;
    gpu::float4 viewportBounds_{};
};

} // namespace cyvitryx
