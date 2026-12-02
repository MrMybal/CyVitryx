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
};

class LayoutEngine {
public:
    LayoutEngine();

    // Performs a full or incremental layout pass over `tree` for `metrics`.
    // Zero heap allocations in steady state (pre-allocated scratch buffers).
    void layout(WidgetTree& tree, const DisplayMetrics& metrics);

    [[nodiscard]] const LayoutStats& lastStats() const noexcept { return stats_; }

    // Snaps a logical coordinate to the nearest physical pixel grid for crisp rendering.
    [[nodiscard]] static f32 snapToPixel(f32 logicalPx, f32 dpiScale) noexcept;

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
        AlignSelf align = AlignSelf::Auto;
        bool crossAuto = false;
    };

    struct FlexLineScratch {
        usize startIndex = 0;
        usize count = 0;
        f32 usedMain = 0.0f;
        f32 crossSize = 0.0f;
    };

    void layoutNode(WidgetTree& tree, WidgetId id, const Rect2f& assignedRect, const Rect2f& parentClip,
                    const DisplayMetrics& metrics, bool forceLayout);
    void layoutFlexChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect, const Rect2f& childClip,
                            const DisplayMetrics& metrics, bool forceLayout);
    void layoutGridChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect, const Rect2f& childClip,
                            const DisplayMetrics& metrics, bool forceLayout);
    void layoutCanvasChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                              const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout);

    [[nodiscard]] f32 resolveLength(Length len, f32 parentSpan, f32 intrinsic, f32 minVal, f32 maxVal) const noexcept;
    [[nodiscard]] Vec2 measurePreferredSize(const WidgetTree& tree, WidgetId id, f32 availW, f32 availH) const noexcept;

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
};

} // namespace cyvitryx
