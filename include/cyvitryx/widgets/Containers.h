// CyVitryx - widgets/Containers.h
// Container factory helpers and state controllers: Panel, Canvas, FlexBox, HBox, VBox, Grid,
// ScrollView, TabView, Modal, Tooltip.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/widgets/Widget.h"

#include <string_view>

namespace cyvitryx::widgets {

WidgetId createPanel(WidgetTree& tree, WidgetId parent, std::string_view name = "Panel");
WidgetId createCanvas(WidgetTree& tree, WidgetId parent, std::string_view name = "Canvas");
WidgetId createFlexBox(WidgetTree& tree, WidgetId parent, FlexDirection dir = FlexDirection::Column,
                       std::string_view name = "FlexBox");
WidgetId createHBox(WidgetTree& tree, WidgetId parent, f32 gap = 0.0f, std::string_view name = "HBox");
WidgetId createVBox(WidgetTree& tree, WidgetId parent, f32 gap = 0.0f, std::string_view name = "VBox");
WidgetId createGrid(WidgetTree& tree, WidgetId parent, u16 columns, f32 colGap = 0.0f, f32 rowGap = 0.0f,
                    std::string_view name = "Grid");
WidgetId createScrollView(WidgetTree& tree, WidgetId parent, bool vertical = true, bool horizontal = false,
                          std::string_view name = "ScrollView");
WidgetId createTabView(WidgetTree& tree, WidgetId parent, std::string_view name = "TabView");
WidgetId createModal(WidgetTree& tree, WidgetId parent, std::string_view name = "Modal");
WidgetId createTooltip(WidgetTree& tree, WidgetId parent, std::string_view text = {},
                       std::string_view name = "Tooltip");

// ScrollView helpers
void scrollBy(WidgetTree& tree, WidgetId scrollView, Vec2 delta) noexcept;
void setScrollOffset(WidgetTree& tree, WidgetId scrollView, Vec2 offset) noexcept;
void clampScrollOffset(WidgetTree& tree, WidgetId scrollView) noexcept;

// TabView helpers
// Tabs map to pages through payload.tabPages (index-aligned with payload.options), so extra children of the
// TabView (header bar, decorations) or tabs added without a page never shift the mapping.
void addTab(WidgetTree& tree, WidgetId tabView, std::string_view title, WidgetId pageContent);
void setActiveTab(WidgetTree& tree, WidgetId tabView, i32 tabIndex) noexcept;

// Modal helpers
void setModalOpen(WidgetTree& tree, WidgetId modal, bool open) noexcept;

// Tooltip helpers
void showTooltip(WidgetTree& tree, WidgetId tooltip, Vec2 anchorPos, std::string_view text);
void hideTooltip(WidgetTree& tree, WidgetId tooltip) noexcept;

} // namespace cyvitryx::widgets
