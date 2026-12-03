// CyVitryx - layout/LayoutEngine.h
// Complete zero-allocation steady-state layout engine: Flexbox, Grid, Canvas/Anchors,
// Safe Area, High-DPI snapping, ScrollView content sizing, and dirty subtree pruning.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/layout/LayoutTypes.h"
#include "cyvitryx/widgets/Widget.h"

#include <vector>

namespace cyvitryx {

struct LayoutStats {
    u32 nodesVisited = 0;
    u32 nodesLaidOut = 0;
    u32 cleanSubtreesSkipped = 0;
    u32 subtreesTranslated = 0; // clean subtrees only moved (e.g. scrolled): rects shifted, nothing re-measured
};

// Layout model notes:
// - Auto-sized widgets use a bottom-up natural size (content + padding): text heuristic (UTF-8 codepoints,
//   RichText tags stripped, wide CJK glyphs), or the children arranged by the widget's layout mode. The result
//   is cached per node (WidgetNode::naturalSize) and invalidated by WidgetTree::markDirty(Layout).
// - Only dirty nodes are re-laid out. A clean child whose assigned size is unchanged but which moved (scroll,
//   sibling resize) is translated with its subtree instead of being laid out again.
// - ScrollView (and an uncontrolled VirtualList) lays its children out with unbounded space on the scroll axis:
//   no flex shrink, no wrapping, and implicit grid tracks on that axis are content-sized.
// - VirtualList / VirtualGrid in Canvas mode are driven by their controllers, which position the pooled items
//   relative to the viewport in double precision; the engine does not apply scrollOffset to them.
// - Edges (not x/width separately) are snapped to the physical pixel grid, so adjacent widgets never leave gaps.
class LayoutEngine {
public:
    LayoutEngine();

    // Performs a full or incremental layout pass over `tree` for `metrics`.
    // Zero heap allocations in steady state (pre-allocated scratch buffers).
    void layout(WidgetTree& tree, const DisplayMetrics& metrics);

    [[nodiscard]] const LayoutStats& lastStats() const noexcept { return stats_; }

    // Snaps a logical coordinate to the nearest physical pixel grid for crisp rendering.
    [[nodiscard]] static f32 snapToPixel(f32 logicalPx, f32 dpiScale) noexcept;

    // Natural (content-based) border-box size of a widget, as used for `auto` width/height. Cached.
    [[nodiscard]] Vec2 measureNaturalSize(WidgetTree& tree, WidgetId id);

    // Width/line-count heuristic used for text without a font atlas: width in em units of the longest line
    // (UTF-8 codepoints, wide East Asian glyphs count 1 em, others 0.55 em) and number of lines.
    // When `richText` is true, RichText markup tags are not counted ([icon=..] counts as one em).
    struct TextExtent {
        f32 widthEm = 0.0f;
        u32 lines = 1;
    };
    [[nodiscard]] static TextExtent estimateTextExtent(std::string_view utf8, bool richText) noexcept;

private:
    struct FlexChildScratch {
        WidgetId id{};
        f32 mainBase = 0.0f;
        f32 crossSize = 0.0f;
        f32 mainSize = 0.0f;
        f32 flexGrow = 0.0f;
        f32 flexShrink = 1.0f;
        f32 mainMarginStart = 0.0f;
        f32 mainMarginEnd = 0.0f;
        f32 crossMarginStart = 0.0f;
        f32 crossMarginEnd = 0.0f;
        f32 minMain = 0.0f;
        f32 maxMain = 1.0e9f;
        f32 minCross = 0.0f;
        f32 maxCross = 1.0e9f;
        f32 unclamped = 0.0f; // flex target before min/max clamping (freeze loop)
        AlignSelf align = AlignSelf::Auto;
        bool crossAuto = false;
        bool frozen = false;
    };

    struct FlexLineScratch {
        usize startIndex = 0;
        usize count = 0;
        f32 usedMain = 0.0f;
        f32 crossSize = 0.0f;
    };

    struct GridItemScratch {
        WidgetId id{};
        u32 col = 0;
        u32 row = 0;
        u32 colSpan = 1;
        u32 rowSpan = 1;
        Vec2 outer{0.0f, 0.0f}; // natural outer size (with margins), filled when tracks need content sizes
    };

    void layoutNode(WidgetTree& tree, WidgetId id, const Rect2f& assignedRect, const Rect2f& parentClip,
                    const DisplayMetrics& metrics, bool forceLayout);
    void translateSubtree(WidgetTree& tree, WidgetId id, f32 dx, f32 dy, const Rect2f& parentClip);
    void layoutFlexChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect, const Rect2f& childClip,
                            const DisplayMetrics& metrics, bool forceLayout);
    void layoutGridChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect, const Rect2f& childClip,
                            const DisplayMetrics& metrics, bool forceLayout);
    void layoutCanvasChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                              const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout);

    // Grid helpers (frame-based scratch: entries pushed from gridItems_.size() at call time).
    [[nodiscard]] usize gridColumnCount(const GridProps& gp) const noexcept;
    usize placeGridItems(const WidgetTree& tree, const WidgetNode& container, usize colCount);
    void gridTrackContentSizes(usize itemBase, usize itemCount, bool columns, usize trackCount, f32 gap,
                               f32* outSizes) const noexcept;

    [[nodiscard]] Vec2 measureContent(WidgetTree& tree, WidgetNode& node);
    [[nodiscard]] Vec2 childOuterContribution(WidgetTree& tree, WidgetId childId);

    [[nodiscard]] f32 resolveLength(Length len, f32 parentSpan, f32 intrinsic, f32 minVal, f32 maxVal) const noexcept;
    [[nodiscard]] Vec2 measurePreferredSize(WidgetTree& tree, WidgetId id, f32 availW, f32 availH);

    LayoutStats stats_{};
    DisplayMetrics lastMetrics_{};
    bool hasLastMetrics_ = false;

    // Reusable scratch buffers (zero allocations in steady state)
    std::vector<FlexChildScratch> flexScratch_;
    std::vector<FlexLineScratch> flexLinesScratch_;
    std::vector<f32> gridColSizes_;
    std::vector<f32> gridRowSizes_;
    std::vector<f32> gridColOffsets_;
    std::vector<f32> gridRowOffsets_;
    std::vector<u8> gridOccupancy_;
    std::vector<GridItemScratch> gridItems_;
};

} // namespace cyvitryx
