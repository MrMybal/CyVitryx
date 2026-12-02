// CyVitryx - src/widgets/Virtualized.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/widgets/Virtualized.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>

namespace cyvitryx {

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

void VirtualListController::sync(WidgetTree& tree) {
    WidgetNode* cont = tree.get(container_);
    if (!cont) {
        return;
    }
    cont->clipChildren = true;
    cont->layout.mode = LayoutMode::Canvas;
    const f32 stride = itemHeight_ + spacing_;
    const f32 totalHeight = (totalItems_ > 0) ? (static_cast<f32>(totalItems_) * stride - spacing_) : 0.0f;
    cont->payload.contentSize = {cont->contentRect.width, totalHeight};

    const f32 viewH = cont->contentRect.height > 0.0f ? cont->contentRect.height : cont->layoutRect.height;
    const f32 maxScroll = totalHeight > viewH ? (totalHeight - viewH) : 0.0f;
    cont->payload.scrollOffset.y = cyskalyr::clamp(cont->payload.scrollOffset.y, 0.0f, maxScroll);
    const f32 scrollY = cont->payload.scrollOffset.y;

    if (totalItems_ == 0 || viewH <= 0.0f) {
        firstVisible_ = 0;
        lastVisible_ = 0;
        activeCount_ = 0;
        for (auto& slot : pool_) {
            slot.active = false;
            slot.boundIndex = ~usize{0};
            if (WidgetNode* w = tree.get(slot.widget)) {
                w->inlineStyle.setVisibility(Visibility::Collapsed);
            }
        }
        return;
    }

    const usize rawFirst = static_cast<usize>(scrollY / stride);
    const usize first = (rawFirst > overscan_) ? (rawFirst - overscan_) : 0;
    const usize visibleWindow = static_cast<usize>(std::ceil(viewH / stride)) + 1 + 2 * static_cast<usize>(overscan_);
    const usize last = std::min(totalItems_, first + visibleWindow);
    const usize needed = last - first;

    firstVisible_ = first;
    lastVisible_ = last;
    activeCount_ = needed;

    // Ensure pool has enough recycled widgets (only grows once to ~visibleWindow)
    while (pool_.size() < needed) {
        WidgetId w = createFn_ ? createFn_(tree, container_) : tree.createWidget(WidgetKind::Panel, "VirtualItem", container_);
        pool_.push_back(PoolSlot{w, ~usize{0}, false});
    }

    // Re-fetch container pointer after potential SlotMap reallocation
    cont = tree.get(container_);
    if (!cont) {
        return;
    }
    const Rect2f contContentRect = cont->contentRect;
    const Rect2f contLayoutRect = cont->layoutRect;
    const Rect2f contClipRect = cont->clipRect;

    // Step 1: Mark slots whose boundIndex is outside [first, last) as free for recycling
    for (auto& slot : pool_) {
        if (slot.active && (slot.boundIndex < first || slot.boundIndex >= last)) {
            slot.active = false;
            slot.boundIndex = ~usize{0};
        }
    }

    // Step 2: Assign every visible index in [first, last) to an existing matching slot or a free slot
    const f32 itemWidth = contContentRect.width > 0.0f ? contContentRect.width : contLayoutRect.width;
    for (usize itemIdx = first; itemIdx < last; ++itemIdx) {
        PoolSlot* target = nullptr;
        bool alreadyBound = false;
        for (auto& slot : pool_) {
            if (slot.active && slot.boundIndex == itemIdx) {
                target = &slot;
                alreadyBound = true;
                break;
            }
        }
        if (!target) {
            for (auto& slot : pool_) {
                if (!slot.active) {
                    target = &slot;
                    break;
                }
            }
        }
        if (!target) {
            continue;
        }
        target->active = true;
        target->boundIndex = itemIdx;

        if (WidgetNode* w = tree.get(target->widget)) {
            w->inlineStyle.setVisibility(Visibility::Visible);
            w->resolvedStyle.visibility = Visibility::Visible;
            w->layout.width = Length::px(itemWidth);
            w->layout.height = Length::px(itemHeight_);
            const f32 yPos = static_cast<f32>(itemIdx) * stride;
            w->layout.anchor = AnchorProps::topLeft(0.0f, yPos);
            w->layoutRect = {contContentRect.x, contContentRect.y + yPos - scrollY, itemWidth, itemHeight_};
            w->contentRect = {w->layoutRect.x + w->layout.padding.left, w->layoutRect.y + w->layout.padding.top,
                              std::max(0.0f, w->layoutRect.width - w->layout.padding.horizontal()),
                              std::max(0.0f, w->layoutRect.height - w->layout.padding.vertical())};
            w->clipRect = contClipRect;
        }

        if (!alreadyBound || forceRebind_) {
            if (rawBinder_.bind) {
                rawBinder_.bind(tree, target->widget, itemIdx, rawBinder_.user);
            } else if (bindFn_) {
                bindFn_(tree, target->widget, itemIdx);
            }
        }
    }

    // Step 3: Hide any unused pool slots
    for (auto& slot : pool_) {
        if (!slot.active) {
            if (WidgetNode* w = tree.get(slot.widget)) {
                w->inlineStyle.setVisibility(Visibility::Collapsed);
                w->resolvedStyle.visibility = Visibility::Collapsed;
            }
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

void VirtualGridController::sync(WidgetTree& tree) {
    WidgetNode* cont = tree.get(container_);
    if (!cont) {
        return;
    }
    cont->clipChildren = true;
    cont->layout.mode = LayoutMode::Canvas;

    const usize totalRows = (totalItems_ + columns_ - 1) / columns_;
    const f32 rowStride = cellHeight_ + rowGap_;
    const f32 colStride = cellWidth_ + colGap_;
    const f32 totalHeight = (totalRows > 0) ? (static_cast<f32>(totalRows) * rowStride - rowGap_) : 0.0f;
    const f32 totalWidth = static_cast<f32>(columns_) * colStride - colGap_;
    cont->payload.contentSize = {totalWidth, totalHeight};

    const f32 viewH = cont->contentRect.height > 0.0f ? cont->contentRect.height : cont->layoutRect.height;
    const f32 maxScroll = totalHeight > viewH ? (totalHeight - viewH) : 0.0f;
    cont->payload.scrollOffset.y = cyskalyr::clamp(cont->payload.scrollOffset.y, 0.0f, maxScroll);
    const f32 scrollY = cont->payload.scrollOffset.y;

    if (totalItems_ == 0 || viewH <= 0.0f) {
        firstVisible_ = 0;
        lastVisible_ = 0;
        activeCount_ = 0;
        for (auto& slot : pool_) {
            slot.active = false;
            slot.boundIndex = ~usize{0};
            if (WidgetNode* w = tree.get(slot.widget)) {
                w->inlineStyle.setVisibility(Visibility::Collapsed);
            }
        }
        return;
    }

    const usize rawFirstRow = static_cast<usize>(scrollY / rowStride);
    const usize firstRow = (rawFirstRow > overscanRows_) ? (rawFirstRow - overscanRows_) : 0;
    const usize visibleRows = static_cast<usize>(std::ceil(viewH / rowStride)) + 1 + 2 * static_cast<usize>(overscanRows_);
    const usize lastRow = std::min(totalRows, firstRow + visibleRows);

    const usize first = std::min(totalItems_, firstRow * columns_);
    const usize last = std::min(totalItems_, lastRow * columns_);
    const usize needed = last - first;

    firstVisible_ = first;
    lastVisible_ = last;
    activeCount_ = needed;

    while (pool_.size() < needed) {
        WidgetId w = createFn_ ? createFn_(tree, container_) : tree.createWidget(WidgetKind::Panel, "VirtualCell", container_);
        pool_.push_back(PoolSlot{w, ~usize{0}, false});
    }

    cont = tree.get(container_);
    if (!cont) {
        return;
    }
    const Rect2f contContentRect = cont->contentRect;
    const Rect2f contClipRect = cont->clipRect;

    for (auto& slot : pool_) {
        if (slot.active && (slot.boundIndex < first || slot.boundIndex >= last)) {
            slot.active = false;
            slot.boundIndex = ~usize{0};
        }
    }

    for (usize itemIdx = first; itemIdx < last; ++itemIdx) {
        PoolSlot* target = nullptr;
        bool alreadyBound = false;
        for (auto& slot : pool_) {
            if (slot.active && slot.boundIndex == itemIdx) {
                target = &slot;
                alreadyBound = true;
                break;
            }
        }
        if (!target) {
            for (auto& slot : pool_) {
                if (!slot.active) {
                    target = &slot;
                    break;
                }
            }
        }
        if (!target) {
            continue;
        }
        target->active = true;
        target->boundIndex = itemIdx;

        const usize row = itemIdx / columns_;
        const usize col = itemIdx % columns_;
        const f32 xPos = static_cast<f32>(col) * colStride;
        const f32 yPos = static_cast<f32>(row) * rowStride;

        if (WidgetNode* w = tree.get(target->widget)) {
            w->inlineStyle.setVisibility(Visibility::Visible);
            w->resolvedStyle.visibility = Visibility::Visible;
            w->layout.width = Length::px(cellWidth_);
            w->layout.height = Length::px(cellHeight_);
            w->layout.anchor = AnchorProps::topLeft(xPos, yPos);
            w->layoutRect = {contContentRect.x + xPos, contContentRect.y + yPos - scrollY, cellWidth_, cellHeight_};
            w->contentRect = {w->layoutRect.x + w->layout.padding.left, w->layoutRect.y + w->layout.padding.top,
                              std::max(0.0f, w->layoutRect.width - w->layout.padding.horizontal()),
                              std::max(0.0f, w->layoutRect.height - w->layout.padding.vertical())};
            w->clipRect = contClipRect;
        }

        if (!alreadyBound || forceRebind_) {
            if (rawBinder_.bind) {
                rawBinder_.bind(tree, target->widget, itemIdx, rawBinder_.user);
            } else if (bindFn_) {
                bindFn_(tree, target->widget, itemIdx);
            }
        }
    }

    for (auto& slot : pool_) {
        if (!slot.active) {
            if (WidgetNode* w = tree.get(slot.widget)) {
                w->inlineStyle.setVisibility(Visibility::Collapsed);
                w->resolvedStyle.visibility = Visibility::Collapsed;
            }
        }
    }
    forceRebind_ = false;
}

} // namespace cyvitryx
