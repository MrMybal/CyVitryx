// CyVitryx - src/layout/LayoutEngine.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/layout/LayoutEngine.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>

namespace cyvitryx {

namespace {

constexpr usize kMaxGridSpan = 1024;  // defensive bound for row spans (occupancy grid growth)
constexpr usize kMaxRichTagLength = 64; // RichText tags are short: bounded lookahead keeps scanning linear

[[nodiscard]] bool isCollapsed(const WidgetNode* n) noexcept {
    return !n || n->resolvedStyle.visibility == Visibility::Collapsed;
}

[[nodiscard]] bool isScrollContainer(const WidgetNode& n) noexcept {
    return n.kind == WidgetKind::ScrollView || n.kind == WidgetKind::VirtualList || n.kind == WidgetKind::VirtualGrid;
}

// VirtualList / VirtualGrid controllers switch their container to Canvas and position pooled items
// themselves, relative to the viewport (scroll already applied, in double precision).
[[nodiscard]] bool isControllerDriven(const WidgetNode& n) noexcept {
    return (n.kind == WidgetKind::VirtualList || n.kind == WidgetKind::VirtualGrid) &&
           n.layout.mode == LayoutMode::Canvas;
}

[[nodiscard]] bool scrollsX(const WidgetNode& n) noexcept {
    return isScrollContainer(n) && !isControllerDriven(n) && n.payload.scrollHorizontal;
}

[[nodiscard]] bool scrollsY(const WidgetNode& n) noexcept {
    return isScrollContainer(n) && !isControllerDriven(n) && n.payload.scrollVertical;
}

// Tolerant UTF-8 decoder: invalid sequences consume one byte and yield U+FFFD.
[[nodiscard]] u32 decodeUtf8(std::string_view s, usize& i) noexcept {
    const u8 b0 = static_cast<u8>(s[i]);
    if (b0 < 0x80u) {
        ++i;
        return b0;
    }
    usize len = 0;
    u32 cp = 0;
    if ((b0 & 0xE0u) == 0xC0u) {
        len = 2;
        cp = b0 & 0x1Fu;
    } else if ((b0 & 0xF0u) == 0xE0u) {
        len = 3;
        cp = b0 & 0x0Fu;
    } else if ((b0 & 0xF8u) == 0xF0u) {
        len = 4;
        cp = b0 & 0x07u;
    } else {
        ++i;
        return 0xFFFDu;
    }
    if (i + len > s.size()) {
        ++i;
        return 0xFFFDu;
    }
    for (usize k = 1; k < len; ++k) {
        const u8 b = static_cast<u8>(s[i + k]);
        if ((b & 0xC0u) != 0x80u) {
            ++i;
            return 0xFFFDu;
        }
        cp = (cp << 6) | (b & 0x3Fu);
    }
    i += len;
    return cp;
}

[[nodiscard]] bool isZeroWidthCodepoint(u32 cp) noexcept {
    return (cp >= 0x0300u && cp <= 0x036Fu) || // combining diacritics
           (cp >= 0x200Bu && cp <= 0x200Fu) || // ZW space / joiners / marks
           (cp >= 0x20D0u && cp <= 0x20FFu) || // combining marks for symbols
           (cp >= 0xFE00u && cp <= 0xFE0Fu) || // variation selectors
           cp == 0xFEFFu || cp == '\r';
}

// East Asian wide / fullwidth ranges and emoji: rendered roughly one em wide.
[[nodiscard]] bool isWideCodepoint(u32 cp) noexcept {
    return (cp >= 0x1100u && cp <= 0x115Fu) || (cp >= 0x2E80u && cp <= 0xA4CFu) ||
           (cp >= 0xAC00u && cp <= 0xD7A3u) || (cp >= 0xF900u && cp <= 0xFAFFu) ||
           (cp >= 0xFE30u && cp <= 0xFE4Fu) || (cp >= 0xFF00u && cp <= 0xFF60u) ||
           (cp >= 0xFFE0u && cp <= 0xFFE6u) || (cp >= 0x1F300u && cp <= 0x1F64Fu) ||
           (cp >= 0x1F900u && cp <= 0x1F9FFu) || (cp >= 0x20000u && cp <= 0x3FFFDu);
}

[[nodiscard]] bool isHexColor(std::string_view hex) noexcept {
    if (!hex.empty() && hex[0] == '#') {
        hex.remove_prefix(1);
    }
    if (hex.size() != 6 && hex.size() != 8) {
        return false;
    }
    for (const char c : hex) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) {
            return false;
        }
    }
    return true;
}

// Mirrors the tags understood by parseRichText (unknown tags are rendered literally there too).
[[nodiscard]] bool isRichTextTag(std::string_view tag, bool& isIcon) noexcept {
    isIcon = false;
    static constexpr std::string_view kSimple[] = {"b",     "/b",     "i",     "/i",      "u",
                                                   "/u",    "wave",   "/wave", "shake",   "/shake",
                                                   "pulse", "/pulse", "/color"};
    for (const std::string_view s : kSimple) {
        if (tag == s) {
            return true;
        }
    }
    if (tag.starts_with("color=")) {
        return isHexColor(tag.substr(6));
    }
    if (tag.starts_with("icon=")) {
        isIcon = true;
        return true;
    }
    return false;
}

} // namespace

LayoutEngine::LayoutEngine() {
    flexScratch_.reserve(256);
    flexLinesScratch_.reserve(64);
    gridColSizes_.reserve(64);
    gridRowSizes_.reserve(64);
    gridColOffsets_.reserve(64);
    gridRowOffsets_.reserve(64);
    gridOccupancy_.reserve(256);
    gridItems_.reserve(128);
}

f32 LayoutEngine::snapToPixel(f32 logicalPx, f32 dpiScale) noexcept {
    if (!(dpiScale > 0.0f)) {
        return logicalPx;
    }
    return cyskalyr::round(logicalPx * dpiScale) / dpiScale;
}

LayoutEngine::TextExtent LayoutEngine::estimateTextExtent(std::string_view utf8, bool richText) noexcept {
    TextExtent out{};
    f32 lineEm = 0.0f;
    usize i = 0;
    while (i < utf8.size()) {
        const char c = utf8[i];
        if (c == '\n') {
            out.widthEm = std::max(out.widthEm, lineEm);
            lineEm = 0.0f;
            ++out.lines;
            ++i;
            continue;
        }
        if (richText && c == '[') {
            const usize limit = std::min(utf8.size(), i + 2 + kMaxRichTagLength);
            usize close = std::string_view::npos;
            for (usize j = i + 1; j < limit; ++j) {
                if (utf8[j] == ']') {
                    close = j;
                    break;
                }
            }
            bool isIcon = false;
            if (close != std::string_view::npos && isRichTextTag(utf8.substr(i + 1, close - i - 1), isIcon)) {
                if (isIcon) {
                    lineEm += 1.0f;
                }
                i = close + 1;
                continue;
            }
        }
        const u32 cp = decodeUtf8(utf8, i);
        if (cp == '\t') {
            lineEm += 4.0f * 0.55f;
        } else if (isZeroWidthCodepoint(cp)) {
            // no advance
        } else if (isWideCodepoint(cp)) {
            lineEm += 1.0f;
        } else {
            lineEm += 0.55f;
        }
    }
    out.widthEm = std::max(out.widthEm, lineEm);
    return out;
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

// ---------------------------------------------------------------------------
// Bottom-up natural size measurement (cached per node)
// ---------------------------------------------------------------------------
Vec2 LayoutEngine::measureNaturalSize(WidgetTree& tree, WidgetId id) {
    WidgetNode* node = tree.get(id);
    if (isCollapsed(node)) {
        return {0.0f, 0.0f};
    }
    if (node->naturalSizeValid) {
        return node->naturalSize;
    }
    // Measurement never mutates the SlotMap, so `node` stays valid across the recursion.
    Vec2 content = measureContent(tree, *node);
    if (node->intrinsicSize.x > 0.0f) {
        content.x = node->intrinsicSize.x;
    }
    if (node->intrinsicSize.y > 0.0f) {
        content.y = node->intrinsicSize.y;
    }
    const Vec2 result{content.x + node->layout.padding.horizontal(), content.y + node->layout.padding.vertical()};
    node->naturalSize = result;
    node->naturalSizeValid = true;
    return result;
}

Vec2 LayoutEngine::childOuterContribution(WidgetTree& tree, WidgetId childId) {
    const WidgetNode* c = tree.get(childId);
    if (isCollapsed(c)) {
        return {0.0f, 0.0f};
    }
    const LayoutProps& lp = c->layout;
    Vec2 nat{0.0f, 0.0f};
    if (!lp.width.isPixels() || !lp.height.isPixels()) {
        nat = measureNaturalSize(tree, childId);
    }
    // Percent / fraction sizes depend on the container being measured: they contribute their natural size.
    const f32 w = cyskalyr::clamp(lp.width.isPixels() ? lp.width.value : nat.x, lp.minWidth, lp.maxWidth);
    const f32 h = cyskalyr::clamp(lp.height.isPixels() ? lp.height.value : nat.y, lp.minHeight, lp.maxHeight);
    return {w + lp.margin.horizontal(), h + lp.margin.vertical()};
}

Vec2 LayoutEngine::measureContent(WidgetTree& tree, WidgetNode& node) {
    f32 w = 0.0f;
    f32 h = 0.0f;
    const f32 fontSize = node.resolvedStyle.fontSize;
    const f32 lineH = fontSize * node.resolvedStyle.lineHeight;
    const bool textKind = node.kind == WidgetKind::Text || node.kind == WidgetKind::RichText ||
                          node.kind == WidgetKind::Button || node.kind == WidgetKind::TextInput;
    if (!node.payload.text.empty()) {
        const TextExtent te = estimateTextExtent(node.payload.text, node.kind == WidgetKind::RichText);
        w = te.widthEm * fontSize;
        h = static_cast<f32>(te.lines) * lineH;
    } else if (textKind) {
        h = lineH;
        if (node.kind == WidgetKind::TextInput && !node.payload.placeholder.empty()) {
            w = estimateTextExtent(node.payload.placeholder, false).widthEm * fontSize;
        }
    }

    if (node.children.empty() || isControllerDriven(node)) {
        return {w, h};
    }

    Vec2 c{0.0f, 0.0f};
    switch (node.layout.mode) {
    case LayoutMode::Flex: {
        const FlexProps& fp = node.layout.flex;
        const bool isRow = (fp.direction == FlexDirection::Row || fp.direction == FlexDirection::RowReverse);
        const f32 mainGap = isRow ? fp.columnGap : fp.rowGap;
        f32 mainSum = 0.0f;
        f32 crossMax = 0.0f;
        usize count = 0;
        for (usize i = 0; i < node.children.size(); ++i) {
            const WidgetId cid = node.children[i];
            const WidgetNode* child = tree.get(cid);
            if (isCollapsed(child) || child->layout.positionAbsolute) {
                continue;
            }
            const Vec2 o = childOuterContribution(tree, cid);
            f32 m = isRow ? o.x : o.y;
            const f32 cr = isRow ? o.y : o.x;
            const LayoutProps& clp = child->layout;
            if (clp.flexBasis.isPixels()) {
                const f32 margins = isRow ? clp.margin.horizontal() : clp.margin.vertical();
                const f32 minMain = isRow ? clp.minWidth : clp.minHeight;
                const f32 maxMain = isRow ? clp.maxWidth : clp.maxHeight;
                m = cyskalyr::clamp(clp.flexBasis.value, minMain, maxMain) + margins;
            }
            mainSum += m;
            crossMax = std::max(crossMax, cr);
            ++count;
        }
        if (count > 1) {
            mainSum += mainGap * static_cast<f32>(count - 1);
        }
        c = isRow ? Vec2{mainSum, crossMax} : Vec2{crossMax, mainSum};
        break;
    }
    case LayoutMode::Grid: {
        const GridProps& gp = node.layout.grid;
        const usize colCount = gridColumnCount(gp);
        const usize itemBase = gridItems_.size();
        usize rowCount = placeGridItems(tree, node, colCount);
        const usize itemCount = gridItems_.size() - itemBase;
        if (itemCount == 0) {
            gridItems_.resize(itemBase);
            break;
        }
        for (usize k = 0; k < itemCount; ++k) {
            // Nested measurement may grow gridItems_: index after the call, never keep a reference across it.
            const Vec2 o = childOuterContribution(tree, gridItems_[itemBase + k].id);
            gridItems_[itemBase + k].outer = o;
        }
        rowCount = std::max(rowCount, static_cast<usize>(gp.rows.size()));
        const usize colBase = gridColSizes_.size();
        const usize rowBase = gridRowSizes_.size();
        gridColSizes_.resize(colBase + colCount, 0.0f);
        gridRowSizes_.resize(rowBase + rowCount, 0.0f);
        gridTrackContentSizes(itemBase, itemCount, true, colCount, gp.columnGap, &gridColSizes_[colBase]);
        gridTrackContentSizes(itemBase, itemCount, false, rowCount, gp.rowGap, &gridRowSizes_[rowBase]);
        auto sumTracks = [](const cysokl::SmallVector<GridTrack, 8>& tracks, const f32* sizes, usize count, f32 gap) {
            f32 total = (count > 1) ? gap * static_cast<f32>(count - 1) : 0.0f;
            for (usize i = 0; i < count; ++i) {
                f32 s = sizes[i];
                if (i < tracks.size()) {
                    s = tracks[i].size.isPixels() ? tracks[i].size.value : s;
                    s = cyskalyr::clamp(s, tracks[i].minPx, tracks[i].maxPx);
                }
                total += s;
            }
            return total;
        };
        c.x = sumTracks(gp.columns, &gridColSizes_[colBase], colCount, gp.columnGap);
        c.y = sumTracks(gp.rows, &gridRowSizes_[rowBase], rowCount, gp.rowGap);
        gridColSizes_.resize(colBase);
        gridRowSizes_.resize(rowBase);
        gridItems_.resize(itemBase);
        break;
    }
    case LayoutMode::Canvas: {
        for (usize i = 0; i < node.children.size(); ++i) {
            const WidgetId cid = node.children[i];
            const WidgetNode* child = tree.get(cid);
            if (isCollapsed(child)) {
                continue;
            }
            const Vec2 o = childOuterContribution(tree, cid);
            const Vec2 s{o.x - child->layout.margin.horizontal(), o.y - child->layout.margin.vertical()};
            const AnchorProps& a = child->layout.anchor;
            const f32 ex = (a.maxX > a.minX) ? (a.offsetLeft + s.x + a.offsetRight)
                           : (a.minX <= 0.0f)  ? std::max(0.0f, a.offsetLeft + (1.0f - a.pivot.x) * s.x)
                                               : s.x + cyskalyr::abs(a.offsetLeft);
            const f32 ey = (a.maxY > a.minY) ? (a.offsetTop + s.y + a.offsetBottom)
                           : (a.minY <= 0.0f)  ? std::max(0.0f, a.offsetTop + (1.0f - a.pivot.y) * s.y)
                                               : s.y + cyskalyr::abs(a.offsetTop);
            c.x = std::max(c.x, ex);
            c.y = std::max(c.y, ey);
        }
        break;
    }
    }
    return {std::max(w, c.x), std::max(h, c.y)};
}

Vec2 LayoutEngine::measurePreferredSize(WidgetTree& tree, WidgetId id, f32 availW, f32 availH) {
    const WidgetNode* node = tree.get(id);
    if (isCollapsed(node)) {
        return {0.0f, 0.0f};
    }
    const LayoutProps& lp = node->layout;
    Vec2 nat{0.0f, 0.0f};
    if (!lp.width.isPixels() || !lp.height.isPixels()) {
        nat = measureNaturalSize(tree, id);
    }
    const f32 finalW = resolveLength(lp.width, availW, nat.x, lp.minWidth, lp.maxWidth);
    const f32 finalH = resolveLength(lp.height, availH, nat.y, lp.minHeight, lp.maxHeight);
    return {finalW, finalH};
}

// ---------------------------------------------------------------------------
// Layout pass
// ---------------------------------------------------------------------------
void LayoutEngine::layout(WidgetTree& tree, const DisplayMetrics& metrics) {
    CYV_TRACE_SCOPE("CyVitryx.LayoutEngine.layout");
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

void LayoutEngine::translateSubtree(WidgetTree& tree, WidgetId id, f32 dx, f32 dy, const Rect2f& parentClip) {
    WidgetNode* node = tree.get(id);
    if (!node) {
        return;
    }
    node->layoutRect.x += dx;
    node->layoutRect.y += dy;
    node->contentRect.x += dx;
    node->contentRect.y += dy;
    if (node->resolvedStyle.visibility == Visibility::Collapsed) {
        node->clipRect = parentClip;
        return;
    }
    node->clipRect = node->clipChildren ? parentClip.intersect(node->layoutRect) : parentClip;
    const Rect2f clip = node->clipRect;
    for (usize i = 0; i < node->children.size(); ++i) {
        translateSubtree(tree, node->children[i], dx, dy, clip);
    }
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

    // High-DPI pixel snapping of the edges (snapping x and width separately leaves 1px gaps between neighbours)
    {
        const f32 l = snapToPixel(effectiveRect.x, metrics.dpiScale);
        const f32 t = snapToPixel(effectiveRect.y, metrics.dpiScale);
        const f32 r = snapToPixel(effectiveRect.x + effectiveRect.width, metrics.dpiScale);
        const f32 b = snapToPixel(effectiveRect.y + effectiveRect.height, metrics.dpiScale);
        effectiveRect = {l, t, r > l ? (r - l) : 0.0f, b > t ? (b - t) : 0.0f};
    }

    const Rect2f clip = node->clipChildren ? parentClip.intersect(effectiveRect) : parentClip;
    const Rect2f oldRect = node->layoutRect;
    const bool selfDirty = forceLayout || cysokl::hasAny(node->dirty, WidgetDirtyFlags::Layout);
    const bool subtreeDirty = cysokl::hasAny(node->dirty, WidgetDirtyFlags::SubtreeLayout);
    const bool sizeChanged = oldRect.width != effectiveRect.width || oldRect.height != effectiveRect.height;

    if (!selfDirty && !subtreeDirty && !sizeChanged) {
        const bool moved = oldRect.x != effectiveRect.x || oldRect.y != effectiveRect.y;
        if (moved || !(clip == node->clipRect)) {
            // Clean subtree that only moved (scroll, sibling resize): shift it, no re-measure / re-layout.
            const f32 dx = effectiveRect.x - oldRect.x;
            const f32 dy = effectiveRect.y - oldRect.y;
            node->layoutRect = effectiveRect;
            node->contentRect.x += dx;
            node->contentRect.y += dy;
            node->clipRect = clip;
            for (usize i = 0; i < node->children.size(); ++i) {
                translateSubtree(tree, node->children[i], dx, dy, clip);
            }
            ++stats_.subtreesTranslated;
        } else {
            ++stats_.cleanSubtreesSkipped;
        }
        return;
    }

    ++stats_.nodesLaidOut;
    node->layoutRect = effectiveRect;

    const Edges& pad = node->layout.padding;
    const f32 cw = effectiveRect.width - pad.horizontal();
    const f32 ch = effectiveRect.height - pad.vertical();
    node->contentRect = {effectiveRect.x + pad.left, effectiveRect.y + pad.top, cw > 0.0f ? cw : 0.0f,
                         ch > 0.0f ? ch : 0.0f};
    node->clipRect = clip;

    if (!node->children.empty()) {
        // ScrollView shifts children by -scrollOffset (controller-driven virtual containers position their
        // items relative to the viewport already).
        Rect2f childArea = node->contentRect;
        const bool scrolling = isScrollContainer(*node) && !isControllerDriven(*node);
        if (scrolling) {
            childArea.x -= node->payload.scrollOffset.x;
            childArea.y -= node->payload.scrollOffset.y;
        }

        // Only the metrics-level force propagates: children relayout when their own rect or flags changed.
        switch (node->layout.mode) {
        case LayoutMode::Flex:
            layoutFlexChildren(tree, *node, childArea, node->clipRect, metrics, forceLayout);
            break;
        case LayoutMode::Grid:
            layoutGridChildren(tree, *node, childArea, node->clipRect, metrics, forceLayout);
            break;
        case LayoutMode::Canvas:
            layoutCanvasChildren(tree, *node, childArea, node->clipRect, metrics, forceLayout);
            break;
        }

        // Update scroll content size from laid out children (controllers manage contentSize themselves)
        if (scrolling) {
            f32 maxR = 0.0f;
            f32 maxB = 0.0f;
            for (WidgetId cid : node->children) {
                const WidgetNode* child = tree.get(cid);
                if (isCollapsed(child)) {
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

// ---------------------------------------------------------------------------
// Flexbox
// ---------------------------------------------------------------------------
void LayoutEngine::layoutFlexChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                                      const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout) {
    const FlexProps fp = container.layout.flex;
    const bool isRow = (fp.direction == FlexDirection::Row || fp.direction == FlexDirection::RowReverse);
    const bool isReverse = (fp.direction == FlexDirection::RowReverse || fp.direction == FlexDirection::ColumnReverse);
    // Scroll axis: children may overflow (no shrink, no wrap); the viewport still drives grow/justify.
    const bool scrollMain = isRow ? scrollsX(container) : scrollsY(container);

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
        if (isCollapsed(child)) {
            continue;
        }
        if (child->layout.positionAbsolute) {
            // Absolute child placed via anchor within contentRect
            const AnchorProps a = child->layout.anchor;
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
        item.flexShrink = (clp.flexShrink >= 0.0f && !scrollMain) ? clp.flexShrink : 0.0f;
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

    // Partition items into flex lines (single line for NoWrap or on a scroll axis, multi-line for Wrap)
    const bool canWrap = (fp.wrap == FlexWrap::Wrap) && !scrollMain;
    {
        usize curStart = 0;
        f32 curMain = 0.0f;
        f32 curCross = 0.0f;
        for (usize i = 0; i < itemCount; ++i) {
            const FlexChildScratch& it = flexScratch_[itemBase + i];
            const f32 itemOuterMain = it.mainBase + it.mainMarginStart + it.mainMarginEnd;
            const f32 gapAdd = (i > curStart) ? mainGap : 0.0f;
            if (canWrap && i > curStart && (curMain + gapAdd + itemOuterMain) > mainAvail + 1e-3f) {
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
        const usize first = itemBase + line.startIndex;
        const f32 gapsTotal = (line.count > 1) ? mainGap * static_cast<f32>(line.count - 1) : 0.0f;

        // --- Resolve flexible lengths (CSS Flexbox §9.7: freeze items that hit min/max and redistribute) ---
        f32 hypotheticalUsed = gapsTotal;
        for (usize k = 0; k < line.count; ++k) {
            FlexChildScratch& it = flexScratch_[first + k];
            it.mainSize = cyskalyr::clamp(it.mainBase, it.minMain, it.maxMain);
            it.frozen = false;
            hypotheticalUsed += it.mainSize + it.mainMarginStart + it.mainMarginEnd;
        }
        const bool growing = hypotheticalUsed < mainAvail;
        for (usize k = 0; k < line.count; ++k) {
            FlexChildScratch& it = flexScratch_[first + k];
            const f32 factor = growing ? it.flexGrow : it.flexShrink;
            if (!(factor > 0.0f) || (growing && it.mainBase > it.mainSize) || (!growing && it.mainBase < it.mainSize)) {
                it.frozen = true;
            }
        }
        for (usize iter = 0; iter <= line.count; ++iter) {
            f32 used = gapsTotal;
            f32 sumFactors = 0.0f;
            bool anyUnfrozen = false;
            for (usize k = 0; k < line.count; ++k) {
                const FlexChildScratch& it = flexScratch_[first + k];
                used += it.mainMarginStart + it.mainMarginEnd + (it.frozen ? it.mainSize : it.mainBase);
                if (!it.frozen) {
                    anyUnfrozen = true;
                    sumFactors += growing ? it.flexGrow : it.flexShrink * it.mainBase;
                }
            }
            if (!anyUnfrozen) {
                break;
            }
            const f32 freeSpace = mainAvail - used;
            f32 totalViolation = 0.0f;
            for (usize k = 0; k < line.count; ++k) {
                FlexChildScratch& it = flexScratch_[first + k];
                if (it.frozen) {
                    continue;
                }
                f32 target = it.mainBase;
                if (sumFactors > 0.0f) {
                    const f32 weight = growing ? it.flexGrow : it.flexShrink * it.mainBase;
                    target = it.mainBase + freeSpace * (weight / sumFactors);
                }
                it.unclamped = target;
                it.mainSize = cyskalyr::clamp(target, it.minMain, it.maxMain);
                if (it.mainSize < 0.0f) {
                    it.mainSize = 0.0f;
                }
                totalViolation += it.mainSize - target;
            }
            if (cyskalyr::abs(totalViolation) < 1e-4f) {
                break; // every remaining item reached its flexed size
            }
            for (usize k = 0; k < line.count; ++k) {
                FlexChildScratch& it = flexScratch_[first + k];
                if (it.frozen) {
                    continue;
                }
                if ((totalViolation > 0.0f && it.mainSize > it.unclamped) ||
                    (totalViolation < 0.0f && it.mainSize < it.unclamped)) {
                    it.frozen = true;
                }
            }
        }

        // Remaining space after flexing, for JustifyContent
        f32 finalUsedMain = gapsTotal;
        for (usize k = 0; k < line.count; ++k) {
            const FlexChildScratch& it = flexScratch_[first + k];
            finalUsedMain += it.mainSize + it.mainMarginStart + it.mainMarginEnd;
        }
        const f32 mainExtent = scrollMain ? std::max(mainAvail, finalUsedMain) : mainAvail;
        const f32 leftover = (mainExtent > finalUsedMain) ? (mainExtent - finalUsedMain) : 0.0f;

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

        // Items are packed from main-start; for *Reverse directions main-start is the physical end, so the
        // forward offset is mirrored (justify FlexStart packs at the end, the first item is the last one shown).
        f32 mainCursor = mainOffset;
        for (usize k = 0; k < line.count; ++k) {
            const FlexChildScratch it = flexScratch_[first + k];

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

            const f32 leading = isReverse ? it.mainMarginEnd : it.mainMarginStart;
            const f32 trailing = isReverse ? it.mainMarginStart : it.mainMarginEnd;
            mainCursor += leading;
            const f32 mainPos = isReverse ? (mainExtent - mainCursor - it.mainSize) : mainCursor;
            Rect2f childRect{};
            if (isRow) {
                childRect = {contentRect.x + mainPos, contentRect.y + crossPos, it.mainSize, crossLen};
            } else {
                childRect = {contentRect.x + crossPos, contentRect.y + mainPos, crossLen, it.mainSize};
            }
            layoutNode(tree, it.id, childRect, childClip, metrics, forceLayout);
            mainCursor += it.mainSize + trailing + mainGap + extraGap;
        }

        crossCursor += line.crossSize + crossGap;
    }

    // Pop scratch frames
    flexScratch_.resize(itemBase);
    flexLinesScratch_.resize(lineBase);
}

// ---------------------------------------------------------------------------
// Grid
// ---------------------------------------------------------------------------
usize LayoutEngine::gridColumnCount(const GridProps& gp) const noexcept {
    if (!gp.columns.empty()) {
        return gp.columns.size();
    }
    return gp.autoColumnCount > 0 ? static_cast<usize>(gp.autoColumnCount) : 1;
}

usize LayoutEngine::placeGridItems(const WidgetTree& tree, const WidgetNode& container, usize colCount) {
    const usize itemBase = gridItems_.size();
    for (WidgetId cid : container.children) {
        const WidgetNode* c = tree.get(cid);
        if (isCollapsed(c)) {
            continue;
        }
        const GridPlacement& pl = c->layout.gridPlacement;
        GridItemScratch it{};
        it.id = cid;
        it.colSpan = static_cast<u32>(std::clamp<usize>(pl.columnSpan > 0 ? pl.columnSpan : 1, 1, colCount));
        it.rowSpan = static_cast<u32>(std::clamp<usize>(pl.rowSpan > 0 ? pl.rowSpan : 1, 1, kMaxGridSpan));
        gridItems_.push_back(it);
    }
    const usize count = gridItems_.size() - itemBase;

    // Occupancy grid (row-major, colCount wide) grows with the rows actually used.
    const usize occBase = gridOccupancy_.size();
    usize rowsAllocated = 0;
    usize rowCount = 0;
    auto ensureRows = [&](usize rows) {
        if (rows > rowsAllocated) {
            gridOccupancy_.resize(occBase + rows * colCount, 0u);
            rowsAllocated = rows;
        }
    };
    auto isFree = [&](usize c, usize r, usize cs, usize rs) {
        ensureRows(r + rs);
        for (usize rr = r; rr < r + rs; ++rr) {
            for (usize cc = c; cc < c + cs; ++cc) {
                if (gridOccupancy_[occBase + rr * colCount + cc] != 0) {
                    return false;
                }
            }
        }
        return true;
    };
    auto commit = [&](GridItemScratch& it, usize c, usize r) {
        it.col = static_cast<u32>(c);
        it.row = static_cast<u32>(r);
        ensureRows(r + it.rowSpan);
        for (usize rr = r; rr < r + it.rowSpan; ++rr) {
            for (usize cc = c; cc < c + it.colSpan; ++cc) {
                gridOccupancy_[occBase + rr * colCount + cc] = 1u;
            }
        }
        rowCount = std::max(rowCount, r + it.rowSpan);
    };
    auto placementOf = [&](const GridItemScratch& it) -> const GridPlacement& {
        return tree.get(it.id)->layout.gridPlacement;
    };

    // Pass 1: fully explicit placements reserve their area first.
    for (usize k = 0; k < count; ++k) {
        GridItemScratch& it = gridItems_[itemBase + k];
        const GridPlacement& pl = placementOf(it);
        if (pl.column >= 0 && pl.row >= 0) {
            const usize c = std::min<usize>(static_cast<usize>(pl.column), colCount - 1);
            it.colSpan = static_cast<u32>(std::min<usize>(it.colSpan, colCount - c));
            commit(it, c, static_cast<usize>(pl.row));
        }
    }
    // Pass 2: one axis fixed, the other searched for a free area.
    for (usize k = 0; k < count; ++k) {
        GridItemScratch& it = gridItems_[itemBase + k];
        const GridPlacement& pl = placementOf(it);
        if (pl.column >= 0 && pl.row < 0) {
            const usize c = std::min<usize>(static_cast<usize>(pl.column), colCount - 1);
            it.colSpan = static_cast<u32>(std::min<usize>(it.colSpan, colCount - c));
            usize r = 0;
            while (!isFree(c, r, it.colSpan, it.rowSpan)) {
                ++r;
            }
            commit(it, c, r);
        } else if (pl.row >= 0 && pl.column < 0) {
            const usize r = static_cast<usize>(pl.row);
            usize found = colCount;
            for (usize c = 0; c + it.colSpan <= colCount; ++c) {
                if (isFree(c, r, it.colSpan, it.rowSpan)) {
                    found = c;
                    break;
                }
            }
            commit(it, found < colCount ? found : 0, r); // full row: overlap rather than drop the item
        }
    }
    // Pass 3: auto placement (sparse cursor, row-major), honouring spans and reserved areas.
    usize curRow = 0;
    usize curCol = 0;
    for (usize k = 0; k < count; ++k) {
        GridItemScratch& it = gridItems_[itemBase + k];
        const GridPlacement& pl = placementOf(it);
        if (pl.column >= 0 || pl.row >= 0) {
            continue;
        }
        for (;;) {
            if (curCol + it.colSpan > colCount) {
                curCol = 0;
                ++curRow;
            }
            if (isFree(curCol, curRow, it.colSpan, it.rowSpan)) {
                commit(it, curCol, curRow);
                curCol += it.colSpan;
                break;
            }
            ++curCol;
        }
    }

    gridOccupancy_.resize(occBase);
    return rowCount;
}

void LayoutEngine::gridTrackContentSizes(usize itemBase, usize itemCount, bool columns, usize trackCount, f32 gap,
                                         f32* outSizes) const noexcept {
    // Single-span items first, then spanning items grow their tracks evenly for any missing space.
    for (usize k = 0; k < itemCount; ++k) {
        const GridItemScratch& it = gridItems_[itemBase + k];
        const usize start = columns ? it.col : it.row;
        const usize span = columns ? it.colSpan : it.rowSpan;
        const f32 size = columns ? it.outer.x : it.outer.y;
        if (span == 1 && start < trackCount) {
            outSizes[start] = std::max(outSizes[start], size);
        }
    }
    for (usize k = 0; k < itemCount; ++k) {
        const GridItemScratch& it = gridItems_[itemBase + k];
        const usize start = columns ? it.col : it.row;
        const usize span = columns ? it.colSpan : it.rowSpan;
        if (span <= 1 || start >= trackCount) {
            continue;
        }
        const usize end = std::min(trackCount, start + span);
        f32 covered = gap * static_cast<f32>(end - start - 1);
        for (usize t = start; t < end; ++t) {
            covered += outSizes[t];
        }
        const f32 size = columns ? it.outer.x : it.outer.y;
        if (size > covered) {
            const f32 add = (size - covered) / static_cast<f32>(end - start);
            for (usize t = start; t < end; ++t) {
                outSizes[t] += add;
            }
        }
    }
}

void LayoutEngine::layoutGridChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                                      const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout) {
    const GridProps& gp = container.layout.grid;
    const usize colCount = gridColumnCount(gp);

    const usize itemBase = gridItems_.size();
    usize rowCount = placeGridItems(tree, container, colCount);
    const usize itemCount = gridItems_.size() - itemBase;
    if (itemCount == 0) {
        gridItems_.resize(itemBase);
        return;
    }
    rowCount = std::max(rowCount, static_cast<usize>(gp.rows.size()));
    if (rowCount == 0) rowCount = 1;

    // Implicit tracks are 1fr, except on a scroll axis where they (and fr tracks) are content-sized (auto).
    const bool scrollX = scrollsX(container);
    const bool scrollY = scrollsY(container);
    auto isContentTrack = [](const cysokl::SmallVector<GridTrack, 8>& tracks, usize i, bool scrollAxis) {
        if (i < tracks.size()) {
            return tracks[i].size.isAuto() || (scrollAxis && tracks[i].size.isFraction());
        }
        return scrollAxis;
    };
    bool needContent = false;
    for (usize i = 0; i < colCount && !needContent; ++i) needContent = isContentTrack(gp.columns, i, scrollX);
    for (usize i = 0; i < rowCount && !needContent; ++i) needContent = isContentTrack(gp.rows, i, scrollY);
    if (needContent) {
        for (usize k = 0; k < itemCount; ++k) {
            const Vec2 o = childOuterContribution(tree, gridItems_[itemBase + k].id);
            gridItems_[itemBase + k].outer = o;
        }
    }

    const usize colBase = gridColSizes_.size();
    const usize rowBase = gridRowSizes_.size();
    const usize colOffBase = gridColOffsets_.size();
    const usize rowOffBase = gridRowOffsets_.size();

    gridColSizes_.resize(colBase + colCount, 0.0f);
    gridRowSizes_.resize(rowBase + rowCount, 0.0f);
    gridColOffsets_.resize(colOffBase + colCount, 0.0f);
    gridRowOffsets_.resize(rowOffBase + rowCount, 0.0f);
    if (needContent) {
        gridTrackContentSizes(itemBase, itemCount, true, colCount, gp.columnGap, &gridColSizes_[colBase]);
        gridTrackContentSizes(itemBase, itemCount, false, rowCount, gp.rowGap, &gridRowSizes_[rowBase]);
    }

    // outSizes holds the content size of each track on entry.
    auto resolveTracks = [&isContentTrack](const cysokl::SmallVector<GridTrack, 8>& tracks, usize count,
                                           f32 totalAvail, f32 gap, bool scrollAxis, f32* outSizes, f32* outOffsets) {
        const f32 gaps = (count > 1) ? gap * static_cast<f32>(count - 1) : 0.0f;
        const f32 usable = (totalAvail > gaps) ? (totalAvail - gaps) : 0.0f;
        f32 fixedSum = 0.0f;
        f32 frSum = 0.0f;
        usize autoCount = 0;
        for (usize i = 0; i < count; ++i) {
            const GridTrack tr = (i < tracks.size()) ? tracks[i] : GridTrack{Length::fr(1.0f), 0.0f, 1.0e9f};
            if (tr.size.isPixels()) {
                outSizes[i] = cyskalyr::clamp(tr.size.value, tr.minPx, tr.maxPx);
                fixedSum += outSizes[i];
            } else if (tr.size.isPercent()) {
                outSizes[i] = cyskalyr::clamp(usable * (tr.size.value * 0.01f), tr.minPx, tr.maxPx);
                fixedSum += outSizes[i];
            } else if (isContentTrack(tracks, i, scrollAxis)) {
                outSizes[i] = cyskalyr::clamp(outSizes[i], tr.minPx, tr.maxPx);
                fixedSum += outSizes[i];
                ++autoCount;
            } else {
                frSum += (tr.size.value > 0.0f ? tr.size.value : 1.0f);
            }
        }
        const f32 rem = (usable > fixedSum) ? (usable - fixedSum) : 0.0f;
        for (usize i = 0; i < count; ++i) {
            const GridTrack tr = (i < tracks.size()) ? tracks[i] : GridTrack{Length::fr(1.0f), 0.0f, 1.0e9f};
            const bool isFr = !tr.size.isPixels() && !tr.size.isPercent() && !isContentTrack(tracks, i, scrollAxis);
            if (isFr) {
                const f32 w = (tr.size.value > 0.0f) ? tr.size.value : 1.0f;
                outSizes[i] = cyskalyr::clamp((frSum > 0.0f) ? (rem * (w / frSum)) : 0.0f, tr.minPx, tr.maxPx);
            } else if (frSum <= 0.0f && autoCount > 0 && isContentTrack(tracks, i, scrollAxis)) {
                // No fr track: auto tracks stretch to fill the remaining space (CSS align/justify-content: normal)
                outSizes[i] = cyskalyr::clamp(outSizes[i] + rem / static_cast<f32>(autoCount), tr.minPx, tr.maxPx);
            }
        }
        f32 pos = 0.0f;
        for (usize i = 0; i < count; ++i) {
            outOffsets[i] = pos;
            pos += outSizes[i] + gap;
        }
    };

    resolveTracks(gp.columns, colCount, contentRect.width, gp.columnGap, scrollX, &gridColSizes_[colBase],
                  &gridColOffsets_[colOffBase]);
    resolveTracks(gp.rows, rowCount, contentRect.height, gp.rowGap, scrollY, &gridRowSizes_[rowBase],
                  &gridRowOffsets_[rowOffBase]);

    for (usize k = 0; k < itemCount; ++k) {
        const GridItemScratch it = gridItems_[itemBase + k];
        const WidgetNode* child = tree.get(it.id);
        if (!child) {
            continue;
        }
        const usize c = it.col;
        const usize r = it.row;
        const usize cEnd = std::min(colCount, c + it.colSpan);
        const usize rEnd = std::min(rowCount, r + it.rowSpan);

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

        layoutNode(tree, it.id, {x, y, finalW, finalH}, childClip, metrics, forceLayout);
    }

    gridColSizes_.resize(colBase);
    gridRowSizes_.resize(rowBase);
    gridColOffsets_.resize(colOffBase);
    gridRowOffsets_.resize(rowOffBase);
    gridItems_.resize(itemBase);
}

// ---------------------------------------------------------------------------
// Canvas / anchors
// ---------------------------------------------------------------------------
void LayoutEngine::layoutCanvasChildren(WidgetTree& tree, WidgetNode& container, const Rect2f& contentRect,
                                        const Rect2f& childClip, const DisplayMetrics& metrics, bool forceLayout) {
    for (usize i = 0; i < container.children.size(); ++i) {
        const WidgetId cid = container.children[i];
        const WidgetNode* child = tree.get(cid);
        if (isCollapsed(child)) {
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
