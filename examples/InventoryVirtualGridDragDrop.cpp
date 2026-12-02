// CyVitryx Example — InventoryVirtualGridDragDrop.cpp
// Demonstrates O(1) VirtualGrid (10,000 items) combined with typed DragAndDrop between inventory slots.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cstdio>
#include <string>

int main() {
    using namespace cyvitryx;

    UiContext ui;
    ui.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});

    const WidgetId invGrid = ui.tree().createWidget(WidgetKind::VirtualGrid, "BackpackGrid", ui.tree().root());
    ui.tree().get(invGrid)->layout.anchor = AnchorProps::topLeft(40.0f, 40.0f);
    ui.tree().get(invGrid)->layout.width = Length::px(420.0f);
    ui.tree().get(invGrid)->layout.height = Length::px(420.0f);

    const WidgetId equipSlot = widgets::createPanel(ui.tree(), ui.tree().root(), "WeaponSlot");
    ui.tree().get(equipSlot)->layout.anchor = AnchorProps::topLeft(520.0f, 40.0f);
    ui.tree().get(equipSlot)->layout.width = Length::px(96.0f);
    ui.tree().get(equipSlot)->layout.height = Length::px(96.0f);
    ui.tree().get(equipSlot)->dropTarget = true;

    ui.update(1.0f / 60.0f);

    VirtualGridController vgrid(invGrid, 6, 64.0f, 64.0f, 6.0f, 6.0f, 1);
    vgrid.setTotalItemCount(10000);
    vgrid.setItemBinder([](WidgetTree& t, WidgetId cell, usize index) {
        auto* n = t.get(cell);
        n->draggable = true;
        n->userTag = static_cast<u32>(index);
        n->payload.text = "Item " + std::to_string(index);
    });
    vgrid.sync(ui.tree());

    u64 equippedId = 0;
    ui.dragDrop().setCallbacks({
        .canDrop = [&](const DragPayload&, WidgetId target) { return target == equipSlot; },
        .onDrop =
            [&](const DragPayload& p, WidgetId) {
                equippedId = p.itemId;
                return true;
            },
        .onCancel = nullptr,
    });

    // Simulate dragging first visible item onto WeaponSlot
    const WidgetId firstItem = ui.tree().get(invGrid)->children.front();
    const Vec2 start = ui.tree().get(firstItem)->layoutRect.center();
    const Vec2 end = ui.tree().get(equipSlot)->layoutRect.center();
    ui.dragDrop().beginPotentialDrag(ui.tree(), firstItem, start,
                                     {Name("Weapon"), 1001, 0, "Plasma Rifle", {}, firstItem});
    ui.dragDrop().updatePointer(ui.tree(), end);
    const bool dropped = ui.dragDrop().commitDrop(ui.tree());

    std::printf("InventoryVirtualGridDragDrop: 10,000 items backed by %zu pooled widgets | dropped=%s (itemId=%llu)\n",
                vgrid.poolWidgetCount(), dropped ? "YES" : "NO", static_cast<unsigned long long>(equippedId));
    return dropped ? 0 : 1;
}
