// CyVitryx - src/widgets/Containers.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/widgets/Containers.h"

#include <cyskalyr/core/Scalar.h>

namespace cyvitryx::widgets {

WidgetId createPanel(WidgetTree& tree, WidgetId parent, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Panel, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->styleClasses.push_back(Name("panel"));
    }
    return id;
}

WidgetId createCanvas(WidgetTree& tree, WidgetId parent, std::string_view name) {
    return tree.createWidget(WidgetKind::Canvas, name, parent);
}

WidgetId createFlexBox(WidgetTree& tree, WidgetId parent, FlexDirection dir, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::FlexBox, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->layout.mode = LayoutMode::Flex;
        n->layout.flex.direction = dir;
    }
    return id;
}

WidgetId createHBox(WidgetTree& tree, WidgetId parent, f32 gap, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::HBox, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->layout.flex.columnGap = gap;
    }
    return id;
}

WidgetId createVBox(WidgetTree& tree, WidgetId parent, f32 gap, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::VBox, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->layout.flex.rowGap = gap;
    }
    return id;
}

WidgetId createGrid(WidgetTree& tree, WidgetId parent, u16 columns, f32 colGap, f32 rowGap, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Grid, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->layout.mode = LayoutMode::Grid;
        n->layout.grid.autoColumnCount = columns;
        n->layout.grid.columnGap = colGap;
        n->layout.grid.rowGap = rowGap;
    }
    return id;
}

WidgetId createScrollView(WidgetTree& tree, WidgetId parent, bool vertical, bool horizontal, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::ScrollView, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->clipChildren = true;
        n->payload.scrollVertical = vertical;
        n->payload.scrollHorizontal = horizontal;
    }
    return id;
}

WidgetId createTabView(WidgetTree& tree, WidgetId parent, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::TabView, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->layout.mode = LayoutMode::Flex;
        n->layout.flex.direction = FlexDirection::Column;
        n->payload.selectedIndex = 0;
    }
    return id;
}

WidgetId createModal(WidgetTree& tree, WidgetId parent, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Modal, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->layer = UiLayer::Modal;
        n->layout.mode = LayoutMode::Canvas;
        n->layout.anchor = AnchorProps::stretch();
        n->payload.modalOpen = false;
        n->inlineStyle.setVisibility(Visibility::Collapsed);
    }
    return id;
}

WidgetId createTooltip(WidgetTree& tree, WidgetId parent, std::string_view text, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Tooltip, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->layer = UiLayer::Tooltip;
        n->payload.text = std::string(text);
        n->inlineStyle.setVisibility(Visibility::Collapsed);
        n->hitTestVisible = false;
    }
    return id;
}

void scrollBy(WidgetTree& tree, WidgetId scrollView, Vec2 delta) noexcept {
    WidgetNode* n = tree.get(scrollView);
    if (!n) {
        return;
    }
    if (n->payload.scrollHorizontal) n->payload.scrollOffset.x += delta.x;
    if (n->payload.scrollVertical) n->payload.scrollOffset.y += delta.y;
    clampScrollOffset(tree, scrollView);
}

void setScrollOffset(WidgetTree& tree, WidgetId scrollView, Vec2 offset) noexcept {
    WidgetNode* n = tree.get(scrollView);
    if (!n) {
        return;
    }
    n->payload.scrollOffset = offset;
    clampScrollOffset(tree, scrollView);
}

void clampScrollOffset(WidgetTree& tree, WidgetId scrollView) noexcept {
    WidgetNode* n = tree.get(scrollView);
    if (!n) {
        return;
    }
    const f32 maxX = (n->payload.contentSize.x > n->contentRect.width) ? (n->payload.contentSize.x - n->contentRect.width) : 0.0f;
    const f32 maxY = (n->payload.contentSize.y > n->contentRect.height) ? (n->payload.contentSize.y - n->contentRect.height) : 0.0f;
    n->payload.scrollOffset.x = n->payload.scrollHorizontal ? cyskalyr::clamp(n->payload.scrollOffset.x, 0.0f, maxX) : 0.0f;
    n->payload.scrollOffset.y = n->payload.scrollVertical ? cyskalyr::clamp(n->payload.scrollOffset.y, 0.0f, maxY) : 0.0f;
    tree.markDirty(scrollView, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
}

void addTab(WidgetTree& tree, WidgetId tabView, std::string_view title, WidgetId pageContent) {
    WidgetNode* tv = tree.get(tabView);
    if (!tv) {
        return;
    }
    const i32 tabIdx = static_cast<i32>(tv->payload.options.size());
    const i32 selected = tv->payload.selectedIndex;
    tv->payload.options.emplace_back(title);
    const bool hasPage = tree.isAlive(pageContent) && pageContent != tabView;
    // Keep tabPages index-aligned with options (an invalid id marks a tab without page).
    tv->payload.tabPages.resize(static_cast<usize>(tabIdx), WidgetId::invalid());
    tv->payload.tabPages.push_back(hasPage ? pageContent : WidgetId::invalid());
    if (!hasPage) {
        return;
    }
    tree.reparent(pageContent, tabView).ignore();
    if (WidgetNode* page = tree.get(pageContent)) {
        page->inlineStyle.setVisibility(tabIdx == selected ? Visibility::Visible : Visibility::Collapsed);
        tree.markDirty(pageContent, WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout);
    }
}

void setActiveTab(WidgetTree& tree, WidgetId tabView, i32 tabIndex) noexcept {
    WidgetNode* tv = tree.get(tabView);
    if (!tv) {
        return;
    }
    // Tab index -> page through tabPages. TabViews built without addTab (no tabPages) fall back to children.
    const bool mapped = !tv->payload.tabPages.empty();
    const usize tabCount = mapped ? tv->payload.tabPages.size() : tv->children.size();
    if (tabCount == 0) {
        return;
    }
    const i32 clamped = cyskalyr::clamp(tabIndex, 0, static_cast<i32>(tabCount) - 1);
    tv->payload.selectedIndex = clamped;
    for (usize i = 0; i < tabCount; ++i) {
        const WidgetId pageId = mapped ? tv->payload.tabPages[i] : tv->children[i];
        WidgetNode* page = tree.get(pageId);
        if (!page || page->parent != tabView) {
            continue; // page destroyed or moved elsewhere
        }
        page->inlineStyle.setVisibility(static_cast<i32>(i) == clamped ? Visibility::Visible : Visibility::Collapsed);
        tree.markDirty(pageId, WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout);
    }
}

void setModalOpen(WidgetTree& tree, WidgetId modal, bool open) noexcept {
    WidgetNode* m = tree.get(modal);
    if (!m) {
        return;
    }
    m->payload.modalOpen = open;
    m->inlineStyle.setVisibility(open ? Visibility::Visible : Visibility::Collapsed);
    tree.markDirty(modal, WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
}

void showTooltip(WidgetTree& tree, WidgetId tooltip, Vec2 anchorPos, std::string_view text) {
    WidgetNode* t = tree.get(tooltip);
    if (!t) {
        return;
    }
    t->payload.text = std::string(text);
    t->layout.anchor = AnchorProps::topLeft(anchorPos.x, anchorPos.y);
    t->inlineStyle.setVisibility(Visibility::Visible);
    tree.markDirty(tooltip, WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
}

void hideTooltip(WidgetTree& tree, WidgetId tooltip) noexcept {
    WidgetNode* t = tree.get(tooltip);
    if (!t) {
        return;
    }
    t->inlineStyle.setVisibility(Visibility::Collapsed);
    tree.markDirty(tooltip, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
}

} // namespace cyvitryx::widgets
