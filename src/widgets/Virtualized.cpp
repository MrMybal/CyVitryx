// CyVitryx - src/widgets/Virtualized.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/widgets/Virtualized.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>

namespace cyvitryx {

namespace {

constexpr u32 kNoSlot = ~u32{0};
constexpr WidgetDirtyFlags kItemDirty = WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual;

// Drops pool slots whose widget died (clearChildren / destroyWidget on the container) or was moved elsewhere.
template <typename Slot>
void purgeDeadSlots(std::vector<Slot>& pool, const WidgetTree& tree, WidgetId container) {
    pool.erase(std::remove_if(pool.begin(), pool.end(),
                              [&](const Slot& slot) {
                                  const WidgetNode* w = tree.get(slot.widget);
                                  return !w || w->parent != container;
                              }),
               pool.end());
}

// Ensures the container is a clipping Canvas (controller-driven) and marks it dirty only on change.
void prepareContainer(WidgetTree& tree, WidgetId container) {
    WidgetNode* cont = tree.get(container);
    if (!cont) {
        return;
    }
    if (!cont->clipChildren || cont->layout.mode != LayoutMode::Canvas) {
        cont->clipChildren = true;
        cont->layout.mode = LayoutMode::Canvas;
        tree.markDirty(container, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    }
}

[[nodiscard]] bool isHiddenItem(const WidgetNode& n) noexcept {
    return n.resolvedStyle.visibility == Visibility::Collapsed && n.inlineStyle.visibility == Visibility::Collapsed &&
           cysokl::hasAny(n.inlineStyle.mask, StylePropBit::Visibility);
}

// Hides a pooled item for real: inline + resolved visibility (so hit-test / focus / drop ignore it right away)
// and dirty flags so draw lists and layout drop it too.
void hideItem(WidgetTree& tree, WidgetId w) {
    WidgetNode* n = tree.get(w);
    if (!n || isHiddenItem(*n)) {
        return;
    }
    n->inlineStyle.setVisibility(Visibility::Collapsed);
    n->resolvedStyle.visibility = Visibility::Collapsed;
    tree.markDirty(w, kItemDirty);
}

// Shows and positions a pooled item at (x, y) relative to the container's content box (viewport space, scroll
// already applied). Marks the item dirty whenever anything changed so its subtree is laid out and redrawn.
void placeItem(WidgetTree& tree, WidgetId w, const Rect2f& contentRect, f32 x, f32 y, f32 width, f32 height,
               const Rect2f& clip, bool forceDirty) {
    WidgetNode* n = tree.get(w);
    if (!n) {
        return;
    }
    WidgetDirtyFlags flags = forceDirty ? kItemDirty : WidgetDirtyFlags::None;
    if (n->resolvedStyle.visibility != Visibility::Visible || n->inlineStyle.visibility != Visibility::Visible ||
        !cysokl::hasAny(n->inlineStyle.mask, StylePropBit::Visibility)) {
        n->inlineStyle.setVisibility(Visibility::Visible);
        n->resolvedStyle.visibility = Visibility::Visible;
        flags |= kItemDirty;
    }
    const Length lw = Length::px(width);
    const Length lh = Length::px(height);
    if (!(n->layout.width == lw) || !(n->layout.height == lh)) {
        n->layout.width = lw;
        n->layout.height = lh;
        flags |= WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual;
    }
    const AnchorProps anchor = AnchorProps::topLeft(x, y);
    if (!(n->layout.anchor == anchor)) {
        n->layout.anchor = anchor;
        flags |= WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual;
    }
    const Rect2f rect{contentRect.x + x, contentRect.y + y, width, height};
    if (!(n->layoutRect == rect)) {
        n->layoutRect = rect;
        n->contentRect = {rect.x + n->layout.padding.left, rect.y + n->layout.padding.top,
                          std::max(0.0f, rect.width - n->layout.padding.horizontal()),
                          std::max(0.0f, rect.height - n->layout.padding.vertical())};
        flags |= WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual;
    }
    n->clipRect = clip;
    if (flags != WidgetDirtyFlags::None) {
        tree.markDirty(w, flags);
    }
}

// Clamps the scroll offset in double precision and stores it back; returns the stored value as f64.
[[nodiscard]] f64 clampScroll(WidgetNode& cont, f64 totalExtent, f64 viewExtent) noexcept {
    const f64 maxScroll = totalExtent > viewExtent ? (totalExtent - viewExtent) : 0.0;
    f64 scroll = static_cast<f64>(cont.payload.scrollOffset.y);
    if (!(scroll >= 0.0)) {
        scroll = 0.0; // negative or NaN
    }
    if (scroll > maxScroll) {
        scroll = maxScroll;
    }
    cont.payload.scrollOffset.y = static_cast<f32>(scroll);
    return static_cast<f64>(cont.payload.scrollOffset.y);
}

// Rebuilds the O(1) index -> slot map for window [first, last): slots still bound inside the window keep their
// item, every other slot becomes free. O(pool).
template <typename Slot>
void mapSlots(std::vector<Slot>& pool, usize first, usize last, std::vector<u32>& indexToSlot,
              std::vector<u32>& freeSlots) {
    const usize needed = last - first;
    if (indexToSlot.capacity() < needed) indexToSlot.reserve(needed);
    if (freeSlots.capacity() < pool.size()) freeSlots.reserve(pool.size());
    indexToSlot.assign(needed, kNoSlot);
    freeSlots.clear();
    for (usize s = pool.size(); s-- > 0;) { // reversed so pop_back() hands out the lowest slot first
        Slot& slot = pool[s];
        if (slot.active && slot.boundIndex >= first && slot.boundIndex < last &&
            indexToSlot[slot.boundIndex - first] == kNoSlot) {
            indexToSlot[slot.boundIndex - first] = static_cast<u32>(s);
        } else {
            slot.active = false;
            slot.boundIndex = ~usize{0};
            freeSlots.push_back(static_cast<u32>(s));
        }
    }
}

} // namespace

// ===========================================================================
// VirtualListController (O(1) w.r.t. totalItems)
// ===========================================================================
VirtualListController::VirtualListController(WidgetId container, f32 itemHeight, f32 spacing, u32 overscan) {
    attach(container, itemHeight, spacing, overscan);
}

void VirtualListController::attach(WidgetId container, f32 itemHeight, f32 spacing, u32 overscan) noexcept {
    container_ = container;
    itemHeight_ = itemHeight > 1.0f ? itemHeight : 1.0f;
    spacing_ = spacing >= 0.0f ? spacing : 0.0f;
    overscan_ = overscan;
    forceRebind_ = true;
}

void VirtualListController::setTotalItemCount(usize count) noexcept {
    if (totalItems_ != count) {
        totalItems_ = count;
        forceRebind_ = true;
    }
}

void VirtualListController::invalidateBindings() noexcept { forceRebind_ = true; }

WidgetId VirtualListController::widgetForIndex(usize itemIndex) const noexcept {
    if (itemIndex < firstVisible_ || itemIndex >= lastVisible_ || itemIndex - firstVisible_ >= indexToSlot_.size()) {
        return WidgetId::invalid();
    }
    const u32 s = indexToSlot_[itemIndex - firstVisible_];
    return (s != kNoSlot && s < pool_.size()) ? pool_[s].widget : WidgetId::invalid();
}

void VirtualListController::sync(WidgetTree& tree) {
    CYV_TRACE_SCOPE("CyVitryx.VirtualListController.sync");
    if (!tree.isAlive(container_)) {
        return;
    }
    prepareContainer(tree, container_);
    purgeDeadSlots(pool_, tree, container_);

    WidgetNode* cont = tree.get(container_);
    // Offsets in f64: f32 loses whole pixels past ~1M items (40px rows -> 4e7 px).
    const f64 stride = static_cast<f64>(itemHeight_) + static_cast<f64>(spacing_);
    const f64 totalHeight = (totalItems_ > 0) ? (static_cast<f64>(totalItems_) * stride - spacing_) : 0.0;
    cont->payload.contentSize = {cont->contentRect.width, static_cast<f32>(totalHeight)};

    const f32 viewH = cont->contentRect.height > 0.0f ? cont->contentRect.height : cont->layoutRect.height;
    const f64 scrollY = clampScroll(*cont, totalHeight, static_cast<f64>(viewH));
    const Rect2f contContentRect = cont->contentRect;
    const Rect2f contLayoutRect = cont->layoutRect;
    const Rect2f contClipRect = cont->clipRect;
    cont = nullptr; // may dangle once the pool grows (SlotMap reallocation)

    if (totalItems_ == 0 || viewH <= 0.0f) {
        firstVisible_ = 0;
        lastVisible_ = 0;
        activeCount_ = 0;
        indexToSlot_.clear();
        for (auto& slot : pool_) {
            slot.active = false;
            slot.boundIndex = ~usize{0};
            hideItem(tree, slot.widget);
        }
        return;
    }

    const usize rawFirst = static_cast<usize>(std::floor(scrollY / stride));
    const usize first = (rawFirst > overscan_) ? (rawFirst - overscan_) : 0;
    const usize visibleWindow =
        static_cast<usize>(std::ceil(static_cast<f64>(viewH) / stride)) + 1 + 2 * static_cast<usize>(overscan_);
    const usize last = std::min(totalItems_, first + visibleWindow);
    const usize needed = last - first;

    // Ensure pool has enough recycled widgets (only grows once to ~visibleWindow)
    while (pool_.size() < needed) {
        WidgetId w = createFn_ ? createFn_(tree, container_) : tree.createWidget(WidgetKind::Panel, "VirtualItem", container_);
        if (!tree.isAlive(w)) {
            break;
        }
        if (WidgetNode* wn = tree.get(w); wn && wn->parent != container_) {
            tree.reparent(w, container_).ignore();
        }
        pool_.push_back(PoolSlot{w, ~usize{0}, false});
    }

    mapSlots(pool_, first, last, indexToSlot_, freeSlots_);
    firstVisible_ = first;
    lastVisible_ = last;

    const f32 itemWidth = contContentRect.width > 0.0f ? contContentRect.width : contLayoutRect.width;
    usize bound = 0;
    for (usize itemIdx = first; itemIdx < last; ++itemIdx) {
        const usize k = itemIdx - first;
        bool rebound = false;
        u32 s = indexToSlot_[k];
        if (s == kNoSlot) {
            if (freeSlots_.empty()) {
                continue;
            }
            s = freeSlots_.back();
            freeSlots_.pop_back();
            indexToSlot_[k] = s;
            rebound = true;
        }
        pool_[s].active = true;
        pool_[s].boundIndex = itemIdx;
        ++bound;
        const WidgetId w = pool_[s].widget;
        const f32 yRel = static_cast<f32>(static_cast<f64>(itemIdx) * stride - scrollY);
        placeItem(tree, w, contContentRect, 0.0f, yRel, itemWidth, itemHeight_, contClipRect, rebound);

        if (rebound || forceRebind_) {
            if (rawBinder_.bind) {
                rawBinder_.bind(tree, w, itemIdx, rawBinder_.user);
            } else if (bindFn_) {
                bindFn_(tree, w, itemIdx);
            }
            // The binder replaced the item's content (text, style, children...): relayout + redraw it.
            tree.markDirty(w, kItemDirty);
        }
    }
    activeCount_ = bound;

    // Hide any unused pool slots
    for (const auto& slot : pool_) {
        if (!slot.active) {
            hideItem(tree, slot.widget);
        }
    }
    forceRebind_ = false;
}

// ===========================================================================
// VirtualGridController (O(1) w.r.t. totalItems)
// ===========================================================================
VirtualGridController::VirtualGridController(WidgetId container, u32 columns, f32 cellWidth, f32 cellHeight, f32 colGap,
                                             f32 rowGap, u32 overscanRows) {
    attach(container, columns, cellWidth, cellHeight, colGap, rowGap, overscanRows);
}

void VirtualGridController::attach(WidgetId container, u32 columns, f32 cellWidth, f32 cellHeight, f32 colGap,
                                   f32 rowGap, u32 overscanRows) noexcept {
    container_ = container;
    columns_ = columns > 0 ? columns : 1;
    cellWidth_ = cellWidth > 1.0f ? cellWidth : 1.0f;
    cellHeight_ = cellHeight > 1.0f ? cellHeight : 1.0f;
    colGap_ = colGap >= 0.0f ? colGap : 0.0f;
    rowGap_ = rowGap >= 0.0f ? rowGap : 0.0f;
    overscanRows_ = overscanRows;
    forceRebind_ = true;
}

void VirtualGridController::setTotalItemCount(usize count) noexcept {
    if (totalItems_ != count) {
        totalItems_ = count;
        forceRebind_ = true;
    }
}

void VirtualGridController::invalidateBindings() noexcept { forceRebind_ = true; }

WidgetId VirtualGridController::widgetForIndex(usize itemIndex) const noexcept {
    if (itemIndex < firstVisible_ || itemIndex >= lastVisible_ || itemIndex - firstVisible_ >= indexToSlot_.size()) {
        return WidgetId::invalid();
    }
    const u32 s = indexToSlot_[itemIndex - firstVisible_];
    return (s != kNoSlot && s < pool_.size()) ? pool_[s].widget : WidgetId::invalid();
}

void VirtualGridController::sync(WidgetTree& tree) {
    CYV_TRACE_SCOPE("CyVitryx.VirtualGridController.sync");
    if (!tree.isAlive(container_)) {
        return;
    }
    prepareContainer(tree, container_);
    purgeDeadSlots(pool_, tree, container_);

    WidgetNode* cont = tree.get(container_);
    const usize totalRows = (totalItems_ + columns_ - 1) / columns_;
    const f64 rowStride = static_cast<f64>(cellHeight_) + static_cast<f64>(rowGap_);
    const f32 colStride = cellWidth_ + colGap_;
    const f64 totalHeight = (totalRows > 0) ? (static_cast<f64>(totalRows) * rowStride - rowGap_) : 0.0;
    const f32 totalWidth = static_cast<f32>(columns_) * colStride - colGap_;
    cont->payload.contentSize = {totalWidth, static_cast<f32>(totalHeight)};

    const f32 viewH = cont->contentRect.height > 0.0f ? cont->contentRect.height : cont->layoutRect.height;
    const f64 scrollY = clampScroll(*cont, totalHeight, static_cast<f64>(viewH));
    const Rect2f contContentRect = cont->contentRect;
    const Rect2f contClipRect = cont->clipRect;
    cont = nullptr; // may dangle once the pool grows (SlotMap reallocation)

    if (totalItems_ == 0 || viewH <= 0.0f) {
        firstVisible_ = 0;
        lastVisible_ = 0;
        activeCount_ = 0;
        indexToSlot_.clear();
        for (auto& slot : pool_) {
            slot.active = false;
            slot.boundIndex = ~usize{0};
            hideItem(tree, slot.widget);
        }
        return;
    }

    const usize rawFirstRow = static_cast<usize>(std::floor(scrollY / rowStride));
    const usize firstRow = (rawFirstRow > overscanRows_) ? (rawFirstRow - overscanRows_) : 0;
    const usize visibleRows =
        static_cast<usize>(std::ceil(static_cast<f64>(viewH) / rowStride)) + 1 + 2 * static_cast<usize>(overscanRows_);
    const usize lastRow = std::min(totalRows, firstRow + visibleRows);

    const usize first = std::min(totalItems_, firstRow * columns_);
    const usize last = std::min(totalItems_, lastRow * columns_);
    const usize needed = last - first;

    while (pool_.size() < needed) {
        WidgetId w = createFn_ ? createFn_(tree, container_) : tree.createWidget(WidgetKind::Panel, "VirtualCell", container_);
        if (!tree.isAlive(w)) {
            break;
        }
        if (WidgetNode* wn = tree.get(w); wn && wn->parent != container_) {
            tree.reparent(w, container_).ignore();
        }
        pool_.push_back(PoolSlot{w, ~usize{0}, false});
    }

    mapSlots(pool_, first, last, indexToSlot_, freeSlots_);
    firstVisible_ = first;
    lastVisible_ = last;

    usize bound = 0;
    for (usize itemIdx = first; itemIdx < last; ++itemIdx) {
        const usize k = itemIdx - first;
        bool rebound = false;
        u32 s = indexToSlot_[k];
        if (s == kNoSlot) {
            if (freeSlots_.empty()) {
                continue;
            }
            s = freeSlots_.back();
            freeSlots_.pop_back();
            indexToSlot_[k] = s;
            rebound = true;
        }
        pool_[s].active = true;
        pool_[s].boundIndex = itemIdx;
        ++bound;

        const usize row = itemIdx / columns_;
        const usize col = itemIdx % columns_;
        const f32 xPos = static_cast<f32>(col) * colStride;
        const f32 yRel = static_cast<f32>(static_cast<f64>(row) * rowStride - scrollY);
        const WidgetId w = pool_[s].widget;
        placeItem(tree, w, contContentRect, xPos, yRel, cellWidth_, cellHeight_, contClipRect, rebound);

        if (rebound || forceRebind_) {
            if (rawBinder_.bind) {
                rawBinder_.bind(tree, w, itemIdx, rawBinder_.user);
            } else if (bindFn_) {
                bindFn_(tree, w, itemIdx);
            }
            tree.markDirty(w, kItemDirty);
        }
    }
    activeCount_ = bound;

    for (const auto& slot : pool_) {
        if (!slot.active) {
            hideItem(tree, slot.widget);
        }
    }
    forceRebind_ = false;
}

} // namespace cyvitryx
