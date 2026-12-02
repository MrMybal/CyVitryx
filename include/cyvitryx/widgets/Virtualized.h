// CyVitryx - widgets/Virtualized.h
// O(1) VirtualList and VirtualGrid controllers (10,000+ items with ~20 recycled widgets).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/widgets/Widget.h"

#include <functional>
#include <vector>

namespace cyvitryx {

using VirtualItemCreateFn = std::function<WidgetId(WidgetTree& tree, WidgetId container)>;
using VirtualItemBindFn = std::function<void(WidgetTree& tree, WidgetId itemWidget, usize itemIndex)>;

// Non-allocating C-style binder alternative for strict 0-alloc steady-state frames.
struct VirtualBinderRaw {
    void (*bind)(WidgetTree& tree, WidgetId itemWidget, usize itemIndex, void* user) = nullptr;
    void* user = nullptr;
};

class VirtualListController {
public:
    VirtualListController() = default;
    VirtualListController(WidgetId container, f32 itemHeight, f32 spacing = 0.0f, u32 overscan = 2);

    void attach(WidgetId container, f32 itemHeight, f32 spacing = 0.0f, u32 overscan = 2) noexcept;
    void setTotalItemCount(usize count) noexcept;
    void setItemFactory(VirtualItemCreateFn createFn) { createFn_ = std::move(createFn); }
    void setItemBinder(VirtualItemBindFn bindFn) { bindFn_ = std::move(bindFn); }
    void setRawBinder(VirtualBinderRaw rawBinder) noexcept { rawBinder_ = rawBinder; }

    // Synchronizes only the visible window of items in O(visibleCount) = O(1) w.r.t. totalItemCount.
    // Zero heap allocations in steady state once the widget pool reaches visibleCount + 2*overscan.
    void sync(WidgetTree& tree);

    // Forces re-binding of all currently active visible items (e.g. after data sort/filter).
    void invalidateBindings() noexcept;

    [[nodiscard]] WidgetId container() const noexcept { return container_; }
    [[nodiscard]] usize totalItemCount() const noexcept { return totalItems_; }
    [[nodiscard]] usize activeWidgetCount() const noexcept { return activeCount_; }
    [[nodiscard]] usize poolWidgetCount() const noexcept { return pool_.size(); }
    [[nodiscard]] usize firstVisibleIndex() const noexcept { return firstVisible_; }
    [[nodiscard]] usize lastVisibleIndex() const noexcept { return lastVisible_; }

private:
    struct PoolSlot {
        WidgetId widget{};
        usize boundIndex = ~usize{0};
        bool active = false;
    };

    WidgetId container_{};
    f32 itemHeight_ = 40.0f;
    f32 spacing_ = 4.0f;
    u32 overscan_ = 2;
    usize totalItems_ = 0;

    usize firstVisible_ = 0;
    usize lastVisible_ = 0;
    usize activeCount_ = 0;
    bool forceRebind_ = true;

    std::vector<PoolSlot> pool_;
    VirtualItemCreateFn createFn_;
    VirtualItemBindFn bindFn_;
    VirtualBinderRaw rawBinder_{};
};

class VirtualGridController {
public:
    VirtualGridController() = default;
    VirtualGridController(WidgetId container, u32 columns, f32 cellWidth, f32 cellHeight, f32 colGap = 4.0f,
                          f32 rowGap = 4.0f, u32 overscanRows = 1);

    void attach(WidgetId container, u32 columns, f32 cellWidth, f32 cellHeight, f32 colGap = 4.0f, f32 rowGap = 4.0f,
                u32 overscanRows = 1) noexcept;
    void setTotalItemCount(usize count) noexcept;
    void setItemFactory(VirtualItemCreateFn createFn) { createFn_ = std::move(createFn); }
    void setItemBinder(VirtualItemBindFn bindFn) { bindFn_ = std::move(bindFn); }
    void setRawBinder(VirtualBinderRaw rawBinder) noexcept { rawBinder_ = rawBinder; }

    void sync(WidgetTree& tree);
    void invalidateBindings() noexcept;

    [[nodiscard]] WidgetId container() const noexcept { return container_; }
    [[nodiscard]] usize totalItemCount() const noexcept { return totalItems_; }
    [[nodiscard]] usize activeWidgetCount() const noexcept { return activeCount_; }
    [[nodiscard]] usize poolWidgetCount() const noexcept { return pool_.size(); }
    [[nodiscard]] usize firstVisibleIndex() const noexcept { return firstVisible_; }
    [[nodiscard]] usize lastVisibleIndex() const noexcept { return lastVisible_; }

private:
    struct PoolSlot {
        WidgetId widget{};
        usize boundIndex = ~usize{0};
        bool active = false;
    };

    WidgetId container_{};
    u32 columns_ = 4;
    f32 cellWidth_ = 64.0f;
    f32 cellHeight_ = 64.0f;
    f32 colGap_ = 4.0f;
    f32 rowGap_ = 4.0f;
    u32 overscanRows_ = 1;
    usize totalItems_ = 0;

    usize firstVisible_ = 0;
    usize lastVisible_ = 0;
    usize activeCount_ = 0;
    bool forceRebind_ = true;

    std::vector<PoolSlot> pool_;
    VirtualItemCreateFn createFn_;
    VirtualItemBindFn bindFn_;
    VirtualBinderRaw rawBinder_{};
};

} // namespace cyvitryx
