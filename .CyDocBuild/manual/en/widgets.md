---
id: widgets
title: Widgets, layout and data
description: Arrange retained controls and connect their properties to application values.
section: Development
order: 30
revision: 1
previous: quickstart
next: text
---

## Build a retained tree {#tree}

Keep one `WidgetTree` in the UI context. Create children with the factories in `widgets/Containers.h` and `widgets/Controls.h`, passing their parent explicitly. Use `WidgetId` handles to find nodes with `tree.get(id)`; check the pointer when a widget might have been destroyed. Do not retain node pointers across operations that may grow or reorganize the tree.

`destroyWidget` removes a subtree. `reparent` moves an existing child and rejects cycles. `setIdKey` and `findByIdKey` connect stable document names to runtime handles. After direct property edits, mark the affected node dirty so layout/styles and ancestors are updated.

## Choose layout rules {#layout}

Use Flexbox for rows and columns, Grid for tracks, and canvas anchors for explicit placement. `Length::px`, percentage/fraction/automatic lengths, padding, margins and gaps determine geometry. Configure display metrics for logical dimensions, DPI and safe-area insets before updating the UI.

For a scrollable inventory, use `VirtualListController` or `VirtualGridController`. Their item binder repopulates visible pooled widgets; it must replace data for the current item rather than assuming a cell permanently represents one index. Keep item identities in your model and refresh the controller when the visible range changes.

## Bind a value {#binding}

Given an existing `UiContext ui`, this creates a progress bar bound to a data key:

```cpp
const auto bar = cyvitryx::widgets::createProgressBar(
    ui.tree(), ui.tree().root(), 0.0f, "Shield");
ui.tree().get(bar)->layout.width = cyvitryx::Length::px(240.0f);
ui.tree().get(bar)->layout.height = cyvitryx::Length::px(24.0f);
ui.dataContext().bind({bar, "ship.shield",
    cyvitryx::WidgetBindTarget::NumericValue, "", ""});
ui.dataContext().setFloat("ship.shield", 0.72);
ui.update(1.0f / 60.0f);
```

`DataContext` can target text, numeric values, checked state, visibility, opacity, colors and named material parameters. `Observable<T>` supplies subscriptions for application-side values; unsubscribe listeners when their owners are destroyed. Remove a widget's bindings with `unbindWidget` when retiring that interface.

For controls, prefer mutation helpers such as `setText`, `setProgress` and `setSliderValue`. Connect interaction callbacks with `UiContext::setCallbacks`. See [text](doc:text), [materials](doc:materials-animation) and [input routing](doc:input-world).
