// CyVitryx - src/layout/LayoutEngine.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/layout/LayoutEngine.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>

namespace cyvitryx {

LayoutEngine::LayoutEngine() {
    flexScratch_.reserve(256);
    flexLinesScratch_.reserve(64);
    gridColSizes_.reserve(64);
    gridRowSizes_.reserve(64);
    gridColOffsets_.reserve(64);
    gridRowOffsets_.reserve(64);
    gridOccupancy_.reserve(256);
}

f32 LayoutEngine::snapToPixel(f32 logicalPx, f32 dpiScale) noexcept {
    if (!(dpiScale > 0.0f)) {
        return logicalPx;
    }
    return cyskalyr::round(logicalPx * dpiScale) / dpiScale;
}

f32 LayoutEngine::resolveLength(Length len, f32 parentSpan, f32 intrinsic, f32 minVal, f32 maxVal) const noexcept {
    f32 v = intrinsic;
    switch (len.unit) {
    case LengthUnit::Auto: v = intrinsic; break;
    case LengthUnit::Pixels: v = len.value; break;
    case LengthUnit::Percent: v = parentSpan * (len.value * 0.01f); break;
    case LengthUnit::Fraction: v = parentSpan; break;
    }
    return cyskalyr::clamp(v, minVal, maxVal);
}

Vec2 LayoutEngine::measurePreferredSize(const WidgetTree& tree, WidgetId id, f32 availW, f32 availH) const noexcept {
    const WidgetNode* node = tree.get(id);
    if (!node || node->resolvedStyle.visibility == Visibility::Collapsed) {
        return {0.0f, 0.0f};
    }
    const LayoutProps& lp = node->layout;
    f32 w = node->intrinsicSize.x;
    f32 h = node->intrinsicSize.y;

    // Heuristic intrinsic size for text / controls if intrinsicSize wasn't explicitly populated
    if (w <= 0.0f && !node->payload.text.empty()) {
        w = static_cast<f32>(node->payload.text.size()) * (node->resolvedStyle.fontSize * 0.55f);
    }
    if (h <= 0.0f && (!node->payload.text.empty() || node->kind == WidgetKind::Text ||
                      node->kind == WidgetKind::RichText || node->kind == WidgetKind::Button ||
                      node->kind == WidgetKind::TextInput)) {
        h = node->resolvedStyle.fontSize * node->resolvedStyle.lineHeight;
    }
    w += lp.padding.horizontal();
    h += lp.padding.vertical();

    const f32 finalW = resolveLength(lp.width, availW, w, lp.minWidth, lp.maxWidth);
    const f32 finalH = resolveLength(lp.height, availH, h, lp.minHeight, lp.maxHeight);
    return {finalW, finalH};
}

void LayoutEngine::layout(WidgetTree& tree, const DisplayMetrics& metrics) {
    stats_ = LayoutStats{};
    const bool metricsChanged = !hasLastMetrics_ || lastMetrics_.viewportWidth != metrics.viewportWidth ||
                                lastMetrics_.viewportHeight != metrics.viewportHeight ||
                                lastMetrics_.dpiScale != metrics.dpiScale ||
                                !(lastMetrics_.safeArea == metrics.safeArea);
    lastMetrics_ = metrics;
    hasLastMetrics_ = true;

    const Rect2f viewport = metrics.logicalViewport();
    layoutNode(tree, tree.root(), viewport, viewport, metrics, metricsChanged);
}

void LayoutEngine::layoutNode(WidgetTree& tree, WidgetId id, const Rect2f& assignedRect, const Rect2f& parentClip,
                              const DisplayMetrics& metrics, bool forceLayout) {
    WidgetNode* node = tree.get(id);
    if (!node) {
        return;
    }
    ++stats_.nodesVisited;

    if (node->resolvedStyle.visibility == Visibility::Collapsed) {
        node->layoutRect = {assignedRect.x, assignedRect.y, 0.0f, 0.0f};
        node->contentRect = node->layoutRect;
        node->clipRect = parentClip;
        node->dirty = static_cast<WidgetDirtyFlags>(
            static_cast<u32>(node->dirty) & ~static_cast<u32>(WidgetDirtyFlags::Layout | WidgetDirtyFlags::SubtreeLayout));
        return;
    }

    Rect2f effectiveRect = assignedRect;
    if (node->layout.respectSafeArea || node->layout.anchor.respectSafeArea) {
        effectiveRect = effectiveRect.intersect(metrics.safeViewport());
    }

    // High-DPI pixel snapping
    effectiveRect.x = snapToPixel(effectiveRect.x, metrics.dpiScale);
    effectiveRect.y = snapToPixel(effectiveRect.y, metrics.dpiScale);
    effectiveRect.width = snapToPixel(effectiveRect.width, metrics.dpiScale);
    effectiveRect.height = snapToPixel(effectiveRect.height, metrics.dpiScale);

    const bool rectChanged = !(effectiveRect == node->layoutRect);
    const bool selfDirty = forceLayout || rectChanged || cysokl::hasAny(node->dirty, WidgetDirtyFlags::Layout);
    const bool subtreeDirty = selfDirty || cysokl::hasAny(node->dirty, WidgetDirtyFlags::SubtreeLayout);

    if (!subtreeDirty) {
        ++stats_.cleanSubtreesSkipped;
        return;
    }

    ++stats_.nodesLaidOut;
    node->layoutRect = effectiveRect;

    const Edges& pad = node->layout.padding;
    const f32 cw = effectiveRect.width - pad.horizontal();
    const f32 ch = effectiveRect.height - pad.vertical();
    node->contentRect = {effectiveRect.x + pad.left, effectiveRect.y + pad.top, cw > 0.0f ? cw : 0.0f,
                         ch > 0.0f ? ch : 0.0f};

    node->clipRect = node->clipChildren ? parentClip.intersect(effectiveRect) : parentClip;

    if (!node->children.empty()) {
        // ScrollView shifts children by -scrollOffset
        Rect2f childArea = node->contentRect;
        if (node->kind == WidgetKind::ScrollView || node->kind == WidgetKind::VirtualList ||
            node->kind == WidgetKind::VirtualGrid) {
            childArea.x -= node->payload.scrollOffset.x;
            childArea.y -= node->payload.scrollOffset.y;
        }

        switch (node->layout.mode) {
        case LayoutMode::Flex:
            layoutFlexChildren(tree, *node, childArea, node->clipRect, metrics, selfDirty);
            break;
        case LayoutMode::Grid:
            layoutGridChildren(tree, *node, childArea, node->clipRect, metrics, selfDirty);
            break;
        case LayoutMode::Canvas:
            layoutCanvasChildren(tree, *node, childArea, node->clipRect, metrics, selfDirty);
            break;
        }

        // Update ScrollView contentSize from laid out children (VirtualList/VirtualGrid manage contentSize themselves)
        if (node->kind == WidgetKind::ScrollView) {
            f32 maxR = 0.0f;
            f32 maxB = 0.0f;
            for (WidgetId cid : node->children) {
                const WidgetNode* child = tree.get(cid);
                if (!child || child->resolvedStyle.visibility == Visibility::Collapsed) {
                    continue;
                }
                const f32 relR = (child->layoutRect.right() + child->layout.margin.right) - childArea.x;
                const f32 relB = (child->layoutRect.bottom() + child->layout.margin.bottom) - childArea.y;
                if (relR > maxR) maxR = relR;
                if (relB > maxB) maxB = relB;
            }
            node->payload.contentSize = {maxR, maxB};
        }
    }

    node->dirty = static_cast<WidgetDirtyFlags>(
        static_cast<u32>(node->dirty) & ~static_cast<u32>(WidgetDirtyFlags::Layout | WidgetDirtyFlags::SubtreeLayout));
}

void LayoutEngine::layoutFlexChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                                      const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout) {
    const FlexProps& fp = container.layout.flex;
    const bool isRow = (fp.direction == FlexDirection::Row || fp.direction == FlexDirection::RowReverse);
    const bool isReverse = (fp.direction == FlexDirection::RowReverse || fp.direction == FlexDirection::ColumnReverse);

    const f32 mainAvail = isRow ? contentRect.width : contentRect.height;
    const f32 crossAvail = isRow ? contentRect.height : contentRect.width;
    const f32 mainGap = isRow ? fp.columnGap : fp.rowGap;
    const f32 crossGap = isRow ? fp.rowGap : fp.columnGap;

    // Push frame onto scratch vectors so recursion stays 0-alloc
    const usize itemBase = flexScratch_.size();
    const usize lineBase = flexLinesScratch_.size();

    const usize childCount = container.children.size();
    for (usize i = 0; i < childCount; ++i) {
        const WidgetId cid = container.children[i];
        const WidgetNode* child = tree.get(cid);
        if (!child || child->resolvedStyle.visibility == Visibility::Collapsed) {
            continue;
        }
        if (child->layout.positionAbsolute) {
            // Absolute child placed via anchor within contentRect
            const AnchorProps& a = child->layout.anchor;
            const Vec2 pref = measurePreferredSize(tree, cid, contentRect.width, contentRect.height);
            f32 ax = contentRect.x + a.minX * contentRect.width + a.offsetLeft - a.pivot.x * pref.x;
            f32 ay = contentRect.y + a.minY * contentRect.height + a.offsetTop - a.pivot.y * pref.y;
            f32 aw = pref.x;
            f32 ah = pref.y;
            if (a.maxX > a.minX) {
                ax = contentRect.x + a.minX * contentRect.width + a.offsetLeft;
                aw = (contentRect.x + a.maxX * contentRect.width - a.offsetRight) - ax;
                if (aw < 0.0f) aw = 0.0f;
            }
            if (a.maxY > a.minY) {
                ay = contentRect.y + a.minY * contentRect.height + a.offsetTop;
                ah = (contentRect.y + a.maxY * contentRect.height - a.offsetBottom) - ay;
                if (ah < 0.0f) ah = 0.0f;
            }
            layoutNode(tree, cid, {ax, ay, aw, ah}, childClip, metrics, forceLayout);
            continue;
        }

        const Vec2 pref = measurePreferredSize(tree, cid, contentRect.width, contentRect.height);
        const LayoutProps& clp = child->layout;

        FlexChildScratch item{};
        item.id = cid;
        item.flexGrow = clp.flexGrow > 0.0f ? clp.flexGrow : 0.0f;
        item.flexShrink = clp.flexShrink >= 0.0f ? clp.flexShrink : 0.0f;
        item.align = clp.alignSelf;

        if (isRow) {
            item.minMain = clp.minWidth;
            item.maxMain = clp.maxWidth;
            item.minCross = clp.minHeight;
            item.maxCross = clp.maxHeight;
            item.mainMarginStart = clp.margin.left;
            item.mainMarginEnd = clp.margin.right;
            item.crossMarginStart = clp.margin.top;
            item.crossMarginEnd = clp.margin.bottom;
            item.mainBase = !clp.flexBasis.isAuto()
                                ? resolveLength(clp.flexBasis, mainAvail, pref.x, item.minMain, item.maxMain)
                                : pref.x;
            item.crossSize = pref.y;
            item.crossAuto = clp.height.isAuto();
        } else {
            item.minMain = clp.minHeight;
            item.maxMain = clp.maxHeight;
            item.minCross = clp.minWidth;
            item.maxCross = clp.maxWidth;
            item.mainMarginStart = clp.margin.top;
            item.mainMarginEnd = clp.margin.bottom;
            item.crossMarginStart = clp.margin.left;
            item.crossMarginEnd = clp.margin.right;
            item.mainBase = !clp.flexBasis.isAuto()
                                ? resolveLength(clp.flexBasis, mainAvail, pref.y, item.minMain, item.maxMain)
                                : pref.y;
            item.crossSize = pref.x;
            item.crossAuto = clp.width.isAuto();
        }
        item.mainSize = item.mainBase;
        flexScratch_.push_back(item);
    }

    const usize itemCount = flexScratch_.size() - itemBase;
    if (itemCount == 0) {
        flexScratch_.resize(itemBase);
        flexLinesScratch_.resize(lineBase);
        return;
    }

    // Partition items into flex lines (single line for NoWrap, multi-line for Wrap)
    {
        usize curStart = 0;
        f32 curMain = 0.0f;
        f32 curCross = 0.0f;
        for (usize i = 0; i < itemCount; ++i) {
            const FlexChildScratch& it = flexScratch_[itemBase + i];
            const f32 itemOuterMain = it.mainBase + it.mainMarginStart + it.mainMarginEnd;
            const f32 gapAdd = (i > curStart) ? mainGap : 0.0f;
            if (fp.wrap == FlexWrap::Wrap && i > curStart && (curMain + gapAdd + itemOuterMain) > mainAvail + 1e-3f) {
                flexLinesScratch_.push_back({curStart, i - curStart, curMain, curCross});
                curStart = i;
                curMain = itemOuterMain;
                curCross = it.crossSize + it.crossMarginStart + it.crossMarginEnd;
            } else {
                curMain += gapAdd + itemOuterMain;
                const f32 outerCross = it.crossSize + it.crossMarginStart + it.crossMarginEnd;
                if (outerCross > curCross) {
                    curCross = outerCross;
                }
            }
        }
        flexLinesScratch_.push_back({curStart, itemCount - curStart, curMain, curCross});
    }

    const usize lineCount = flexLinesScratch_.size() - lineBase;
    // For single line, line cross size spans container crossAvail so Stretch works as expected.
    if (lineCount == 1 && crossAvail > flexLinesScratch_[lineBase].crossSize) {
        flexLinesScratch_[lineBase].crossSize = crossAvail;
    }

    f32 crossCursor = 0.0f;
    for (usize li = 0; li < lineCount; ++li) {
        const FlexLineScratch line = flexLinesScratch_[lineBase + li];
        const f32 gapsTotal = (line.count > 1) ? mainGap * static_cast<f32>(line.count - 1) : 0.0f;

        // Compute total base + margins and grow/shrink sums
        f32 baseSum = gapsTotal;
        f32 totalGrow = 0.0f;
        f32 totalShrinkWeighted = 0.0f;
        for (usize k = 0; k < line.count; ++k) {
            const FlexChildScratch& it = flexScratch_[itemBase + line.startIndex + k];
            baseSum += it.mainBase + it.mainMarginStart + it.mainMarginEnd;
            totalGrow += it.flexGrow;
            totalShrinkWeighted += it.flexShrink * (it.mainBase > 0.0f ? it.mainBase : 1.0f);
        }

        const f32 freeSpace = mainAvail - baseSum;
        if (freeSpace > 0.0f && totalGrow > 0.0f) {
            for (usize k = 0; k < line.count; ++k) {
                FlexChildScratch& it = flexScratch_[itemBase + line.startIndex + k];
                if (it.flexGrow > 0.0f) {
                    it.mainSize = cyskalyr::clamp(it.mainBase + freeSpace * (it.flexGrow / totalGrow), it.minMain,
                                                  it.maxMain);
                }
            }
        } else if (freeSpace < 0.0f && totalShrinkWeighted > 0.0f) {
            for (usize k = 0; k < line.count; ++k) {
                FlexChildScratch& it = flexScratch_[itemBase + line.startIndex + k];
                if (it.flexShrink > 0.0f) {
                    const f32 weight = it.flexShrink * (it.mainBase > 0.0f ? it.mainBase : 1.0f);
                    it.mainSize = cyskalyr::clamp(it.mainBase + freeSpace * (weight / totalShrinkWeighted), it.minMain,
                                                  it.maxMain);
                }
            }
        }

        // Recompute remaining space after flex grow/shrink for JustifyContent
        f32 finalUsedMain = gapsTotal;
        for (usize k = 0; k < line.count; ++k) {
            const FlexChildScratch& it = flexScratch_[itemBase + line.startIndex + k];
            finalUsedMain += it.mainSize + it.mainMarginStart + it.mainMarginEnd;
        }
        const f32 leftover = (mainAvail > finalUsedMain) ? (mainAvail - finalUsedMain) : 0.0f;

        f32 mainOffset = 0.0f;
        f32 extraGap = 0.0f;
        switch (fp.justify) {
        case JustifyContent::FlexStart: break;
        case JustifyContent::Center: mainOffset = leftover * 0.5f; break;
        case JustifyContent::FlexEnd: mainOffset = leftover; break;
        case JustifyContent::SpaceBetween:
            if (line.count > 1) {
                extraGap = leftover / static_cast<f32>(line.count - 1);
            }
            break;
        case JustifyContent::SpaceAround:
            if (line.count > 0) {
                extraGap = leftover / static_cast<f32>(line.count);
                mainOffset = extraGap * 0.5f;
            }
            break;
        case JustifyContent::SpaceEvenly:
            if (line.count > 0) {
                extraGap = leftover / static_cast<f32>(line.count + 1);
                mainOffset = extraGap;
            }
            break;
        }

        f32 mainCursor = mainOffset;
        for (usize k = 0; k < line.count; ++k) {
            const usize idx = isReverse ? (line.startIndex + line.count - 1 - k) : (line.startIndex + k);
            const FlexChildScratch it = flexScratch_[itemBase + idx];

            const AlignItems effectiveAlign =
                (it.align == AlignSelf::Auto) ? fp.alignItems : static_cast<AlignItems>(static_cast<u8>(it.align) - 1);

            f32 crossPos = crossCursor + it.crossMarginStart;
            f32 crossLen = it.crossSize;
            const f32 availLineCross =
                (line.crossSize > (it.crossMarginStart + it.crossMarginEnd))
                    ? (line.crossSize - it.crossMarginStart - it.crossMarginEnd)
                    : 0.0f;

            switch (effectiveAlign) {
            case AlignItems::Stretch:
                if (it.crossAuto) {
                    crossLen = cyskalyr::clamp(availLineCross, it.minCross, it.maxCross);
                }
                break;
            case AlignItems::FlexStart: break;
            case AlignItems::Center: crossPos += (availLineCross - crossLen) * 0.5f; break;
            case AlignItems::FlexEnd: crossPos += (availLineCross - crossLen); break;
            }

            mainCursor += it.mainMarginStart;
            Rect2f childRect{};
            if (isRow) {
                childRect = {contentRect.x + mainCursor, contentRect.y + crossPos, it.mainSize, crossLen};
            } else {
                childRect = {contentRect.x + crossPos, contentRect.y + mainCursor, crossLen, it.mainSize};
            }
            layoutNode(tree, it.id, childRect, childClip, metrics, forceLayout);
            mainCursor += it.mainSize + it.mainMarginEnd + mainGap + extraGap;
        }

        crossCursor += line.crossSize + crossGap;
    }

    // Pop scratch frames
    flexScratch_.resize(itemBase);
    flexLinesScratch_.resize(lineBase);
}

void LayoutEngine::layoutGridChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                                      const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout) {
    const GridProps& gp = container.layout.grid;
    const usize colCount = !gp.columns.empty() ? gp.columns.size()
                                               : (gp.autoColumnCount > 0 ? static_cast<usize>(gp.autoColumnCount) : 1);

    // Count visible children to determine implicit row count
    usize visibleChildren = 0;
    usize maxExplicitRow = 0;
    for (WidgetId cid : container.children) {
        const WidgetNode* c = tree.get(cid);
        if (!c || c->resolvedStyle.visibility == Visibility::Collapsed) {
            continue;
        }
        ++visibleChildren;
        if (c->layout.gridPlacement.row >= 0) {
            const usize endR = static_cast<usize>(c->layout.gridPlacement.row) +
                               (c->layout.gridPlacement.rowSpan > 0 ? c->layout.gridPlacement.rowSpan : 1);
            if (endR > maxExplicitRow) maxExplicitRow = endR;
        }
    }
    if (visibleChildren == 0) {
        return;
    }

    usize rowCount = gp.rows.size();
    const usize autoRows = (visibleChildren + colCount - 1) / colCount;
    if (autoRows > rowCount) rowCount = autoRows;
    if (maxExplicitRow > rowCount) rowCount = maxExplicitRow;
    if (rowCount == 0) rowCount = 1;

    const usize colBase = gridColSizes_.size();
    const usize rowBase = gridRowSizes_.size();
    const usize colOffBase = gridColOffsets_.size();
    const usize rowOffBase = gridRowOffsets_.size();
    const usize occBase = gridOccupancy_.size();

    gridColSizes_.resize(colBase + colCount, 0.0f);
    gridRowSizes_.resize(rowBase + rowCount, 0.0f);
    gridColOffsets_.resize(colOffBase + colCount, 0.0f);
    gridRowOffsets_.resize(rowOffBase + rowCount, 0.0f);
    gridOccupancy_.resize(occBase + colCount * rowCount, 0u);

    auto resolveTracks = [](const cysokl::SmallVector<GridTrack, 8>& tracks, usize count, f32 totalAvail, f32 gap,
                            f32* outSizes, f32* outOffsets) {
        const f32 gaps = (count > 1) ? gap * static_cast<f32>(count - 1) : 0.0f;
        const f32 usable = (totalAvail > gaps) ? (totalAvail - gaps) : 0.0f;
        f32 fixedSum = 0.0f;
        f32 frSum = 0.0f;
        for (usize i = 0; i < count; ++i) {
            const GridTrack tr = (i < tracks.size()) ? tracks[i] : GridTrack{Length::fr(1.0f), 0.0f, 1.0e9f};
            if (tr.size.isPixels()) {
                outSizes[i] = cyskalyr::clamp(tr.size.value, tr.minPx, tr.maxPx);
                fixedSum += outSizes[i];
            } else if (tr.size.isPercent()) {
                outSizes[i] = cyskalyr::clamp(usable * (tr.size.value * 0.01f), tr.minPx, tr.maxPx);
                fixedSum += outSizes[i];
            } else if (tr.size.isFraction()) {
                frSum += (tr.size.value > 0.0f ? tr.size.value : 1.0f);
            } else {
                frSum += 1.0f;
            }
        }
        const f32 rem = (usable > fixedSum) ? (usable - fixedSum) : 0.0f;
        for (usize i = 0; i < count; ++i) {
            const GridTrack tr = (i < tracks.size()) ? tracks[i] : GridTrack{Length::fr(1.0f), 0.0f, 1.0e9f};
            if (tr.size.isFraction() || tr.size.isAuto()) {
                const f32 w = (tr.size.isFraction() && tr.size.value > 0.0f) ? tr.size.value : 1.0f;
                const f32 sz = (frSum > 0.0f) ? (rem * (w / frSum)) : 0.0f;
                outSizes[i] = cyskalyr::clamp(sz, tr.minPx, tr.maxPx);
            }
        }
        f32 pos = 0.0f;
        for (usize i = 0; i < count; ++i) {
            outOffsets[i] = pos;
            pos += outSizes[i] + gap;
        }
    };

    resolveTracks(gp.columns, colCount, contentRect.width, gp.columnGap, &gridColSizes_[colBase],
                  &gridColOffsets_[colOffBase]);
    resolveTracks(gp.rows, rowCount, contentRect.height, gp.rowGap, &gridRowSizes_[rowBase],
                  &gridRowOffsets_[rowOffBase]);

    usize autoCursor = 0;
    for (usize i = 0; i < container.children.size(); ++i) {
        const WidgetId cid = container.children[i];
        const WidgetNode* child = tree.get(cid);
        if (!child || child->resolvedStyle.visibility == Visibility::Collapsed) {
            continue;
        }
        const GridPlacement& pl = child->layout.gridPlacement;
        const usize colSpan = std::clamp<usize>(pl.columnSpan > 0 ? pl.columnSpan : 1, 1, colCount);
        const usize rowSpan = std::clamp<usize>(pl.rowSpan > 0 ? pl.rowSpan : 1, 1, rowCount);

        usize c = 0;
        usize r = 0;
        if (pl.column >= 0 && pl.row >= 0) {
            c = std::min<usize>(static_cast<usize>(pl.column), colCount - 1);
            r = std::min<usize>(static_cast<usize>(pl.row), rowCount - 1);
        } else {
            while (autoCursor < colCount * rowCount && gridOccupancy_[occBase + autoCursor] != 0) {
                ++autoCursor;
            }
            if (autoCursor >= colCount * rowCount) {
                c = colCount - 1;
                r = rowCount - 1;
            } else {
                r = autoCursor / colCount;
                c = autoCursor % colCount;
            }
        }

        const usize cEnd = std::min(colCount, c + colSpan);
        const usize rEnd = std::min(rowCount, r + rowSpan);
        for (usize rr = r; rr < rEnd; ++rr) {
            for (usize cc = c; cc < cEnd; ++cc) {
                gridOccupancy_[occBase + rr * colCount + cc] = 1;
            }
        }

        const f32 x = contentRect.x + gridColOffsets_[colOffBase + c] + child->layout.margin.left;
        const f32 y = contentRect.y + gridRowOffsets_[rowOffBase + r] + child->layout.margin.top;
        f32 cellW = 0.0f;
        for (usize cc = c; cc < cEnd; ++cc) {
            cellW += gridColSizes_[colBase + cc];
            if (cc + 1 < cEnd) cellW += gp.columnGap;
        }
        f32 cellH = 0.0f;
        for (usize rr = r; rr < rEnd; ++rr) {
            cellH += gridRowSizes_[rowBase + rr];
            if (rr + 1 < rEnd) cellH += gp.rowGap;
        }
        cellW -= child->layout.margin.horizontal();
        cellH -= child->layout.margin.vertical();
        if (cellW < 0.0f) cellW = 0.0f;
        if (cellH < 0.0f) cellH = 0.0f;

        const f32 finalW = child->layout.width.isAuto()
                               ? cyskalyr::clamp(cellW, child->layout.minWidth, child->layout.maxWidth)
                               : resolveLength(child->layout.width, cellW, cellW, child->layout.minWidth,
                                               child->layout.maxWidth);
        const f32 finalH = child->layout.height.isAuto()
                               ? cyskalyr::clamp(cellH, child->layout.minHeight, child->layout.maxHeight)
                               : resolveLength(child->layout.height, cellH, cellH, child->layout.minHeight,
                                               child->layout.maxHeight);

        layoutNode(tree, cid, {x, y, finalW, finalH}, childClip, metrics, forceLayout);
    }

    gridColSizes_.resize(colBase);
    gridRowSizes_.resize(rowBase);
    gridColOffsets_.resize(colOffBase);
    gridRowOffsets_.resize(rowOffBase);
    gridOccupancy_.resize(occBase);
}

void LayoutEngine::layoutCanvasChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                                        const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout) {
    for (usize i = 0; i < container.children.size(); ++i) {
        const WidgetId cid = container.children[i];
        const WidgetNode* child = tree.get(cid);
        if (!child || child->resolvedStyle.visibility == Visibility::Collapsed) {
            continue;
        }
        const AnchorProps& a = child->layout.anchor;
        const Rect2f baseRect =
            (a.respectSafeArea || child->layout.respectSafeArea) ? contentRect.intersect(metrics.safeViewport()) : contentRect;
        const Vec2 pref = measurePreferredSize(tree, cid, baseRect.width, baseRect.height);

        f32 x = 0.0f;
        f32 w = pref.x;
        if (a.maxX > a.minX) {
            x = baseRect.x + a.minX * baseRect.width + a.offsetLeft;
            const f32 r = baseRect.x + a.maxX * baseRect.width - a.offsetRight;
            w = cyskalyr::clamp(r > x ? (r - x) : 0.0f, child->layout.minWidth, child->layout.maxWidth);
        } else {
            x = baseRect.x + a.minX * baseRect.width + a.offsetLeft - a.pivot.x * w;
        }

        f32 y = 0.0f;
        f32 h = pref.y;
        if (a.maxY > a.minY) {
            y = baseRect.y + a.minY * baseRect.height + a.offsetTop;
            const f32 b = baseRect.y + a.maxY * baseRect.height - a.offsetBottom;
            h = cyskalyr::clamp(b > y ? (b - y) : 0.0f, child->layout.minHeight, child->layout.maxHeight);
        } else {
            y = baseRect.y + a.minY * baseRect.height + a.offsetTop - a.pivot.y * h;
        }

        layoutNode(tree, cid, {x, y, w, h}, childClip, metrics, forceLayout);
    }
}

} // namespace cyvitryx
