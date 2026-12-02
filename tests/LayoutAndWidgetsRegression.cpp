// CyVitryx - tests/LayoutAndWidgetsRegression.cpp
// Jalon 1 validation: Flexbox, Grid, Canvas/Anchors, SafeArea, High-DPI, dirty pruning,
// VirtualList/VirtualGrid (10,000 items in O(1)), Controls, DragAndDrop inventory, DrawListBuilder.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] LayoutAndWidgetsRegression.cpp:%d: %s\n", line, expr);
        ++gFailures;
    }
}

bool approx(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

#define CHECK(expr) check((expr), #expr, __LINE__)

void testFlexboxLayout() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{1000.0f, 600.0f, 1.0f, {}};

    const WidgetId row = widgets::createHBox(tree, tree.root(), 20.0f, "Row");
    tree.get(row)->layout.anchor = AnchorProps::topLeft(0.0f, 0.0f);
    tree.get(row)->layout.width = Length::px(500.0f);
    tree.get(row)->layout.height = Length::px(100.0f);
    tree.get(row)->layout.padding = Edges::all(10.0f);
    tree.get(row)->layout.flex.alignItems = AlignItems::Center;

    // Available inner width = 500 - 20 = 480; 2 gaps of 20 = 40 -> 440 for items
    const WidgetId a = widgets::createPanel(tree, row, "A");
    tree.get(a)->layout.width = Length::px(100.0f);
    tree.get(a)->layout.height = Length::px(40.0f);

    const WidgetId b = widgets::createPanel(tree, row, "B");
    tree.get(b)->layout.width = Length::px(40.0f);
    tree.get(b)->layout.height = Length::px(60.0f);
    tree.get(b)->layout.flexGrow = 1.0f;

    const WidgetId c = widgets::createPanel(tree, row, "C");
    tree.get(c)->layout.width = Length::px(40.0f);
    tree.get(c)->layout.height = Length::px(20.0f);
    tree.get(c)->layout.flexGrow = 2.0f;

    engine.layout(tree, metrics);

    // Free space = 440 - (100 + 40 + 40) = 260; B gets +260/3 (~86.667 -> 126.667), C gets +520/3 (~173.333 -> 213.333)
    const Rect2f ra = tree.get(a)->layoutRect;
    const Rect2f rb = tree.get(b)->layoutRect;
    const Rect2f rc = tree.get(c)->layoutRect;

    CHECK(approx(ra.x, 10.0f));
    CHECK(approx(ra.y, 30.0f)); // (80 - 40)/2 + 10
    CHECK(approx(ra.width, 100.0f));
    CHECK(approx(rb.x, 130.0f));
    CHECK(approx(rb.width, 127.0f, 1.0f)); // snapped to 1px grid
    CHECK(approx(rb.y, 20.0f));            // (80 - 60)/2 + 10
    CHECK(approx(rc.width, 213.0f, 1.0f));
    CHECK(approx(rc.y, 40.0f)); // (80 - 20)/2 + 10

    // Verify clean subtree skipping on second layout call with no mutations
    engine.layout(tree, metrics);
    CHECK(engine.lastStats().cleanSubtreesSkipped >= 1);
    CHECK(engine.lastStats().nodesLaidOut == 0);
}

void testGridLayout() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};

    const WidgetId grid = widgets::createGrid(tree, tree.root(), 0, 10.0f, 10.0f, "Grid");
    tree.get(grid)->layout.width = Length::px(620.0f);
    tree.get(grid)->layout.height = Length::px(210.0f);
    tree.get(grid)->layout.grid.columns.push_back({Length::px(100.0f)});
    tree.get(grid)->layout.grid.columns.push_back({Length::fr(1.0f)});
    tree.get(grid)->layout.grid.columns.push_back({Length::fr(2.0f)});
    tree.get(grid)->layout.grid.rows.push_back({Length::px(100.0f)});
    tree.get(grid)->layout.grid.rows.push_back({Length::px(100.0f)});

    // Usable width = 620 - 2*10 = 600; fixed 100 -> rem 500 -> col1 = 166.667, col2 = 333.333
    const WidgetId c0 = widgets::createPanel(tree, grid, "C0");
    const WidgetId c1 = widgets::createPanel(tree, grid, "C1");
    tree.get(c1)->layout.gridPlacement.columnSpan = 2; // spans col 1 + col 2 + gap
    const WidgetId c2 = widgets::createPanel(tree, grid, "C2"); // wraps to row 1 col 0

    engine.layout(tree, metrics);

    CHECK(approx(tree.get(c0)->layoutRect.x, 0.0f));
    CHECK(approx(tree.get(c0)->layoutRect.width, 100.0f));
    CHECK(approx(tree.get(c1)->layoutRect.x, 110.0f));
    CHECK(approx(tree.get(c1)->layoutRect.width, 510.0f, 1.0f));
    CHECK(approx(tree.get(c2)->layoutRect.x, 0.0f));
    CHECK(approx(tree.get(c2)->layoutRect.y, 110.0f));
}

void testAnchorsSafeAreaAndHighDpi() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{1920.0f, 1080.0f, 2.0f, SafeAreaInsets{60.0f, 40.0f, 60.0f, 40.0f}};

    const WidgetId hudSafe = widgets::createPanel(tree, tree.root(), "HudSafe");
    tree.get(hudSafe)->layout.anchor = AnchorProps::stretch(10.0f);
    tree.get(hudSafe)->layout.anchor.respectSafeArea = true;

    const WidgetId centered = widgets::createPanel(tree, tree.root(), "CenterBox");
    tree.get(centered)->layout.anchor = AnchorProps::center(0.0f, 0.0f);
    tree.get(centered)->layout.width = Length::px(200.5f); // snaps cleanly at 2x DPI
    tree.get(centered)->layout.height = Length::px(100.0f);

    engine.layout(tree, metrics);

    const Rect2f sr = tree.get(hudSafe)->layoutRect;
    CHECK(approx(sr.x, 70.0f));     // safeArea.left(60) + inset(10)
    CHECK(approx(sr.y, 50.0f));     // safeArea.top(40) + inset(10)
    CHECK(approx(sr.width, 1780.0f)); // 1920 - 120 - 20
    CHECK(approx(sr.height, 980.0f)); // 1080 - 80 - 20

    const Rect2f cr = tree.get(centered)->layoutRect;
    CHECK(approx(cr.width, 200.5f)); // 2.0x DPI preserves half-logical-pixel precision!
    CHECK(approx(cr.x + cr.width * 0.5f, 960.0f, 0.5f));
    CHECK(approx(cr.y + cr.height * 0.5f, 540.0f, 0.5f));
}

void testVirtualListAndGrid10kItems() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{1280.0f, 720.0f, 1.0f, {}};

    // 10,000-item VirtualList inside a 400px tall viewport (itemHeight = 40px -> ~10 visible + overscan)
    const WidgetId listWidget = tree.createWidget(WidgetKind::VirtualList, "InventoryList", tree.root());
    tree.get(listWidget)->layout.width = Length::px(360.0f);
    tree.get(listWidget)->layout.height = Length::px(400.0f);
    engine.layout(tree, metrics);

    u32 bindCalls = 0;
    VirtualListController vlist(listWidget, 40.0f, 0.0f, 2);
    vlist.setTotalItemCount(10000);
    vlist.setItemBinder([&](WidgetTree& t, WidgetId w, usize index) {
        ++bindCalls;
        t.get(w)->userTag = static_cast<u32>(index);
        t.get(w)->payload.text = "Item #" + std::to_string(index);
    });
    vlist.sync(tree);

    CHECK(vlist.totalItemCount() == 10000);
    CHECK(vlist.poolWidgetCount() <= 24);
    CHECK(vlist.activeWidgetCount() <= 24);
    CHECK(tree.widgetCount() <= 30); // O(1) widgets created for 10,000 items!
    CHECK(vlist.firstVisibleIndex() == 0);

    // Jump straight to item 5,000 (scrollY = 5000 * 40 = 200,000px)
    const usize poolBeforeScroll = vlist.poolWidgetCount();
    tree.get(listWidget)->payload.scrollOffset.y = 200000.0f;
    vlist.sync(tree);
    CHECK(vlist.poolWidgetCount() == poolBeforeScroll); // recycled, zero new widgets!
    CHECK(vlist.firstVisibleIndex() == 4998);           // 5000 - overscan(2)
    CHECK(vlist.lastVisibleIndex() > 5008);

    // 10,000-item VirtualGrid (4 columns, 64x64 cells)
    const WidgetId gridWidget = tree.createWidget(WidgetKind::VirtualGrid, "LootGrid", tree.root());
    tree.get(gridWidget)->layout.width = Length::px(300.0f);
    tree.get(gridWidget)->layout.height = Length::px(320.0f);
    engine.layout(tree, metrics);

    VirtualGridController vgrid(gridWidget, 4, 64.0f, 64.0f, 4.0f, 4.0f, 1);
    vgrid.setTotalItemCount(10000);
    vgrid.sync(tree);
    CHECK(vgrid.poolWidgetCount() <= 40);
    CHECK(vgrid.activeWidgetCount() <= 40);
}

void testInventoryDragAndDrop() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};

    const WidgetId slotA = widgets::createPanel(tree, tree.root(), "SlotA");
    tree.get(slotA)->layout.anchor = AnchorProps::topLeft(50.0f, 50.0f);
    tree.get(slotA)->layout.width = Length::px(80.0f);
    tree.get(slotA)->layout.height = Length::px(80.0f);
    tree.get(slotA)->draggable = true;
    tree.get(slotA)->dropTarget = true;

    const WidgetId slotB = widgets::createPanel(tree, tree.root(), "SlotB");
    tree.get(slotB)->layout.anchor = AnchorProps::topLeft(200.0f, 50.0f);
    tree.get(slotB)->layout.width = Length::px(80.0f);
    tree.get(slotB)->layout.height = Length::px(80.0f);
    tree.get(slotB)->dropTarget = true;

    const WidgetId lockedSlot = widgets::createPanel(tree, tree.root(), "LockedSlot");
    tree.get(lockedSlot)->layout.anchor = AnchorProps::topLeft(350.0f, 50.0f);
    tree.get(lockedSlot)->layout.width = Length::px(80.0f);
    tree.get(lockedSlot)->layout.height = Length::px(80.0f);
    tree.get(lockedSlot)->dropTarget = true;

    engine.layout(tree, metrics);

    u64 droppedItemId = 0;
    WidgetId droppedOn{};
    bool cancelFired = false;

    DragDropManager dnd;
    dnd.setDragThreshold(6.0f);
    dnd.setCallbacks({
        .canDrop = [&](const DragPayload&, WidgetId target) { return target != lockedSlot; },
        .onDrop =
            [&](const DragPayload& p, WidgetId target) {
                droppedItemId = p.itemId;
                droppedOn = target;
                return true;
            },
        .onCancel = [&](const DragPayload&) { cancelFired = true; },
    });

    DragPayload sword{Name("InventoryItem"), 42, 0, "Plasma Blade", TextureId::invalid(), slotA};
    CHECK(dnd.beginPotentialDrag(tree, slotA, {90.0f, 90.0f}, sword));
    CHECK(dnd.phase() == DragPhase::Pending);

    // Move within threshold -> still pending
    dnd.updatePointer(tree, {93.0f, 92.0f});
    CHECK(dnd.phase() == DragPhase::Pending);

    // Cross threshold -> Active + ghost widget created
    dnd.updatePointer(tree, {120.0f, 90.0f});
    CHECK(dnd.phase() == DragPhase::Active);
    CHECK(tree.isAlive(dnd.ghostWidget()));
    CHECK(cysokl::hasAny(tree.get(slotA)->state, UiStateFlags::Dragging));

    // Hover locked slot -> rejected
    dnd.updatePointer(tree, {390.0f, 90.0f});
    CHECK(dnd.hoveredTarget() == lockedSlot);
    CHECK(!dnd.hoveredTargetAccepts());

    // Hover valid slot B -> accepted & DropTarget flag set
    dnd.updatePointer(tree, {240.0f, 90.0f});
    CHECK(dnd.hoveredTarget() == slotB);
    CHECK(dnd.hoveredTargetAccepts());
    CHECK(cysokl::hasAny(tree.get(slotB)->state, UiStateFlags::DropTarget));

    // Commit drop
    CHECK(dnd.commitDrop(tree));
    CHECK(droppedItemId == 42);
    CHECK(droppedOn == slotB);
    CHECK(!dnd.isDragging());
    CHECK(!dnd.ghostWidget().isValid());
    CHECK(!cysokl::hasAny(tree.get(slotA)->state, UiStateFlags::Dragging));
    CHECK(!cancelFired);

    // Test cancel flow
    CHECK(dnd.beginPotentialDrag(tree, slotA, {90.0f, 90.0f}, sword));
    dnd.updatePointer(tree, {150.0f, 90.0f});
    CHECK(dnd.isDragging());
    dnd.cancel(tree);
    CHECK(cancelFired);
    CHECK(!dnd.isDragging());
}

void testControlsAndDrawListBatching() {
    using namespace cyvitryx;
    WidgetTree tree;
    Theme theme = Theme::createDefaultDark();
    UiMaterialLibrary materials;
    LayoutEngine layoutEngine;
    DrawListBuilder builder;
    DisplayMetrics metrics{1280.0f, 720.0f, 1.0f, {}};

    const WidgetId panel = widgets::createPanel(tree, tree.root(), "GlassPanel");
    tree.get(panel)->layout.width = Length::px(400.0f);
    tree.get(panel)->layout.height = Length::px(300.0f);
    tree.get(panel)->clipChildren = true;
    tree.get(panel)->material = materials.instantiate(materials.frostedGlassId());
    tree.get(panel)->hasCustomMaterial = true;

    const WidgetId toggle = widgets::createToggle(tree, panel, false, "Bloom");
    CHECK(widgets::toggleFlip(tree, toggle) == true);
    CHECK(cysokl::hasAny(tree.get(toggle)->state, UiStateFlags::Checked));

    const WidgetId slider = widgets::createSlider(tree, panel, 0.0f, 100.0f, 33.0f, 10.0f);
    CHECK(approx(tree.get(slider)->payload.value, 30.0f));
    widgets::setSliderFromNormalized(tree, slider, 0.78f);
    CHECK(approx(tree.get(slider)->payload.value, 80.0f));

    const WidgetId input = widgets::createTextInput(tree, panel, "Enter name");
    widgets::textInputInsertUtf8(tree, input, "Cy");
    widgets::textInputInsertUtf8(tree, input, "Vitryx");
    CHECK(tree.get(input)->payload.text == "CyVitryx");
    widgets::textInputBackspace(tree, input);
    CHECK(tree.get(input)->payload.text == "CyVitry");
    widgets::textInputSelectAll(tree, input);
    widgets::textInputInsertUtf8(tree, input, "HUD");
    CHECK(tree.get(input)->payload.text == "HUD");

    const WidgetId gauge = widgets::createRadialGauge(tree, panel, 0.65f, 14.0f);
    tree.get(gauge)->layout.width = Length::px(80.0f);
    tree.get(gauge)->layout.height = Length::px(80.0f);

    const WidgetId dd = widgets::createDropdown(tree, panel);
    widgets::dropdownAddOption(tree, dd, "Low");
    widgets::dropdownAddOption(tree, dd, "Ultra");
    widgets::dropdownSetSelected(tree, dd, 1);
    CHECK(tree.get(dd)->payload.text == "Ultra");

    const WidgetId vp = widgets::createViewportWidget(tree, panel, 7, 3);
    tree.get(vp)->layout.width = Length::px(120.0f);
    tree.get(vp)->layout.height = Length::px(90.0f);

    tree.resolveStyles(theme.styleSheet(), &materials);
    layoutEngine.layout(tree, metrics);

    UiDrawList drawList;
    DrawBuildContext ctx{};
    ctx.metrics = metrics;
    ctx.elapsedTime = 1.5f;
    ctx.deltaTime = 0.016f;
    ctx.frameIndex = 10;
    builder.build(tree, ctx, drawList);

    CHECK(!drawList.primitives.empty());
    CHECK(!drawList.batches.empty());
    CHECK(drawList.backdropPasses.size() == 1); // GlassPanel FrostedGlass backdrop pass!
    CHECK(drawList.clipRects.size() == 1);      // GlassPanel clip rect!
    CHECK(drawList.materials.size() >= 1);
    CHECK(drawList.batches.size() <= drawList.primitives.size()); // batch merging active
}

} // namespace

int main() {
    testFlexboxLayout();
    testGridLayout();
    testAnchorsSafeAreaAndHighDpi();
    testVirtualListAndGrid10kItems();
    testInventoryDragAndDrop();
    testControlsAndDrawListBatching();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx LayoutAndWidgetsRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx LayoutAndWidgetsRegression PASSED (all Jalon 1 checks OK)\n");
    return EXIT_SUCCESS;
}
