// CyVitryx - tests/LayoutAndWidgetsRegression.cpp
// Jalon 1 validation: Flexbox, Grid, Canvas/Anchors, SafeArea, High-DPI, dirty pruning,
// VirtualList/VirtualGrid (10,000 items in O(1)), Controls, DragAndDrop inventory, DrawListBuilder,
// plus regressions for the December 2026 audit (section 2: layout, widgets, input, world; Virtualized).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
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

// ===========================================================================
// Audit 2026-12, section 2 regressions (layout, widgets, input, world)
// ===========================================================================

cyvitryx::WidgetId makeBox(cyvitryx::WidgetTree& tree, cyvitryx::WidgetId parent, float w, float h,
                           const char* name = "Box") {
    using namespace cyvitryx;
    const WidgetId id = widgets::createPanel(tree, parent, name);
    tree.get(id)->layout.width = Length::px(w);
    tree.get(id)->layout.height = Length::px(h);
    return id;
}

void testScrollViewOverflowsAndScrolls() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};

    const WidgetId sv = widgets::createScrollView(tree, tree.root(), true, false, "Scroll");
    tree.get(sv)->layout.anchor = AnchorProps::topLeft(10.0f, 20.0f);
    tree.get(sv)->layout.width = Length::px(200.0f);
    tree.get(sv)->layout.height = Length::px(100.0f);
    WidgetId rows[5]{};
    for (int i = 0; i < 5; ++i) {
        rows[i] = makeBox(tree, sv, 200.0f, 50.0f, "Row");
    }
    engine.layout(tree, metrics);

    // Children overflow on the scroll axis instead of being shrunk into the 100px viewport
    for (int i = 0; i < 5; ++i) {
        CHECK(approx(tree.get(rows[i])->layoutRect.height, 50.0f));
        CHECK(approx(tree.get(rows[i])->layoutRect.y, 20.0f + 50.0f * static_cast<float>(i)));
    }
    CHECK(approx(tree.get(sv)->payload.contentSize.y, 250.0f));

    // Scrolling moves the content, clamped to contentSize - viewport (150)
    widgets::scrollBy(tree, sv, {0.0f, 80.0f});
    CHECK(approx(tree.get(sv)->payload.scrollOffset.y, 80.0f));
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(rows[0])->layoutRect.y, 20.0f - 80.0f));
    CHECK(approx(tree.get(rows[4])->layoutRect.y, 20.0f + 200.0f - 80.0f));
    // Clean rows are only translated (no re-measure / relayout of the whole content per wheel notch)
    CHECK(engine.lastStats().nodesLaidOut == 2); // root (re-places its children) + the ScrollView
    CHECK(engine.lastStats().subtreesTranslated == 5);
    widgets::scrollBy(tree, sv, {0.0f, 1000.0f});
    CHECK(approx(tree.get(sv)->payload.scrollOffset.y, 150.0f));

    // Grid inside a scrolling container: implicit rows are content-sized, not squeezed into the viewport
    const WidgetId gsv = widgets::createScrollView(tree, tree.root(), true, false, "GridScroll");
    tree.get(gsv)->layout.anchor = AnchorProps::topLeft(300.0f, 0.0f);
    tree.get(gsv)->layout.width = Length::px(200.0f);
    tree.get(gsv)->layout.height = Length::px(100.0f);
    tree.get(gsv)->layout.mode = LayoutMode::Grid;
    tree.get(gsv)->layout.grid.autoColumnCount = 2;
    tree.get(gsv)->layout.grid.rowGap = 10.0f;
    WidgetId cells[6]{};
    for (int i = 0; i < 6; ++i) {
        cells[i] = widgets::createPanel(tree, gsv, "Cell");
        tree.get(cells[i])->layout.height = Length::px(40.0f);
    }
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(cells[5])->layoutRect.y, 100.0f)); // row 2: 2 * (40 + 10)
    CHECK(approx(tree.get(cells[5])->layoutRect.height, 40.0f));
    CHECK(approx(tree.get(gsv)->payload.contentSize.y, 140.0f));
}

void testAutoContainersMeasureChildren() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};

    const WidgetId vbox = widgets::createVBox(tree, tree.root(), 10.0f, "AutoVBox");
    tree.get(vbox)->layout.padding = Edges::all(5.0f);
    makeBox(tree, vbox, 100.0f, 30.0f);
    makeBox(tree, vbox, 80.0f, 20.0f);
    const WidgetId row = widgets::createHBox(tree, vbox, 4.0f, "AutoRow");
    makeBox(tree, row, 40.0f, 10.0f);
    makeBox(tree, row, 50.0f, 12.0f);
    engine.layout(tree, metrics);

    // Natural size: width max(100, 80, 40+4+50) + padding; height 30+20+12 + 2 gaps + padding
    CHECK(approx(tree.get(vbox)->layoutRect.width, 110.0f));
    CHECK(approx(tree.get(vbox)->layoutRect.height, 30.0f + 20.0f + 12.0f + 20.0f + 10.0f));
    CHECK(approx(tree.get(row)->layoutRect.height, 12.0f));

    // A text child grows the auto container once its text changes (cached measure invalidated)
    const WidgetId label = widgets::createText(tree, row, "ab", 20.0f, "Label");
    tree.resolveStyles(StyleSheet{});
    engine.layout(tree, metrics);
    const float before = tree.get(vbox)->layoutRect.width;
    widgets::setText(tree, label, "abcdefghijklmnopqrstuvwxyz");
    engine.layout(tree, metrics);
    CHECK(tree.get(vbox)->layoutRect.width > before + 100.0f);
    CHECK(approx(tree.get(label)->layoutRect.width, 26.0f * 0.55f * 20.0f, 1.0f));
}

void testTextHeuristicCountsCodepoints() {
    using namespace cyvitryx;
    const auto ascii = LayoutEngine::estimateTextExtent("abc", false);
    CHECK(approx(ascii.widthEm, 1.65f));
    CHECK(ascii.lines == 1);
    // 3 CJK codepoints = 9 bytes: counted as 3 wide glyphs, not 9 narrow bytes
    CHECK(approx(LayoutEngine::estimateTextExtent("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", false).widthEm, 3.0f));
    CHECK(approx(LayoutEngine::estimateTextExtent("caf\xC3\xA9", false).widthEm, 4.0f * 0.55f));
    // RichText tags are not text; icons take one em; unknown tags stay literal
    CHECK(approx(LayoutEngine::estimateTextExtent("[b]Hi[/b][color=#ff0000]![/color]", true).widthEm, 3.0f * 0.55f));
    CHECK(approx(LayoutEngine::estimateTextExtent("[icon=sword]x", true).widthEm, 1.0f + 0.55f));
    CHECK(approx(LayoutEngine::estimateTextExtent("[zz]", true).widthEm, 4.0f * 0.55f));
    const auto multi = LayoutEngine::estimateTextExtent("abcd\nab", false);
    CHECK(multi.lines == 2);
    CHECK(approx(multi.widthEm, 4.0f * 0.55f));

    WidgetTree tree;
    LayoutEngine engine;
    const WidgetId rich = widgets::createRichText(tree, tree.root(), "[b]Hello[/b]", 10.0f);
    tree.resolveStyles(StyleSheet{});
    engine.layout(tree, {800.0f, 600.0f, 1.0f, {}});
    CHECK(approx(tree.get(rich)->layoutRect.width, 5.0f * 5.5f, 1.0f));
}

void testIncrementalLayoutAndEdgeSnapping() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};

    const WidgetId vbox = widgets::createVBox(tree, tree.root(), 0.0f, "Col");
    tree.get(vbox)->layout.width = Length::px(300.0f);
    tree.get(vbox)->layout.height = Length::px(300.0f);
    WidgetId rows[3]{};
    for (int r = 0; r < 3; ++r) {
        rows[r] = widgets::createHBox(tree, vbox, 0.0f, "Row");
        tree.get(rows[r])->layout.height = Length::px(50.0f);
        for (int c = 0; c < 3; ++c) {
            const WidgetId cell = widgets::createPanel(tree, rows[r], "Cell");
            tree.get(cell)->layout.flexGrow = 1.0f;
        }
    }
    engine.layout(tree, metrics);

    // 100 / 3 is fractional: edges are snapped, so neighbours share their edge exactly
    tree.get(vbox)->layout.width = Length::px(100.0f);
    tree.markDirty(vbox, WidgetDirtyFlags::Layout);
    engine.layout(tree, metrics);
    const WidgetNode* r0 = tree.get(rows[0]);
    const Rect2f a = tree.get(r0->children[0])->layoutRect;
    const Rect2f b = tree.get(r0->children[1])->layoutRect;
    const Rect2f c = tree.get(r0->children[2])->layoutRect;
    CHECK(a.right() == b.x); // no 1px gaps between neighbours
    CHECK(b.right() == c.x);
    CHECK(approx(a.width + b.width + c.width, 100.0f));

    // A dirty container no longer forces its whole subtree: rows that only move are translated
    tree.get(vbox)->layout.padding = Edges{0.0f, 7.0f, 0.0f, 0.0f};
    tree.markDirty(vbox, WidgetDirtyFlags::Layout);
    engine.layout(tree, metrics);
    CHECK(engine.lastStats().nodesLaidOut == 2); // root + the dirty VBox, not its 12 descendants
    CHECK(engine.lastStats().subtreesTranslated == 3);
    CHECK(approx(tree.get(tree.get(rows[2])->children[2])->layoutRect.y, 107.0f));
}

void testGridAutoPlacementWithSpans() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};

    const WidgetId grid = widgets::createGrid(tree, tree.root(), 3, 0.0f, 0.0f, "Grid");
    tree.get(grid)->layout.width = Length::px(300.0f);
    tree.get(grid)->layout.height = Length::px(300.0f);
    const WidgetId autoA = widgets::createPanel(tree, grid, "A");
    const WidgetId autoB = widgets::createPanel(tree, grid, "B");
    const WidgetId wide = widgets::createPanel(tree, grid, "Wide");
    tree.get(wide)->layout.gridPlacement.columnSpan = 2;
    const WidgetId fixed = widgets::createPanel(tree, grid, "Fixed"); // declared last, placed first
    tree.get(fixed)->layout.gridPlacement.column = 0;
    tree.get(fixed)->layout.gridPlacement.row = 0;
    engine.layout(tree, metrics);

    CHECK(approx(tree.get(fixed)->layoutRect.x, 0.0f));
    CHECK(approx(tree.get(autoA)->layoutRect.x, 100.0f)); // skips the reserved explicit cell
    CHECK(approx(tree.get(autoB)->layoutRect.x, 200.0f));
    // The span-2 item wraps to the next row with its full span instead of being truncated at the last column
    CHECK(approx(tree.get(wide)->layoutRect.x, 0.0f));
    CHECK(approx(tree.get(wide)->layoutRect.y, tree.get(autoA)->layoutRect.bottom()));
    CHECK(approx(tree.get(wide)->layoutRect.width, 200.0f));
}

void testFlexMinMaxFreezeAndReverse() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};

    const WidgetId row = widgets::createHBox(tree, tree.root(), 0.0f, "Row");
    tree.get(row)->layout.width = Length::px(300.0f);
    tree.get(row)->layout.height = Length::px(40.0f);
    WidgetId items[3]{};
    for (int i = 0; i < 3; ++i) {
        items[i] = widgets::createPanel(tree, row, "Item");
        tree.get(items[i])->layout.flexGrow = 1.0f;
    }
    tree.get(items[0])->layout.maxWidth = 50.0f;
    engine.layout(tree, metrics);
    // Item 0 is frozen at its max; the remaining space goes to the others (no 50px left unused)
    CHECK(approx(tree.get(items[0])->layoutRect.width, 50.0f));
    CHECK(approx(tree.get(items[1])->layoutRect.width, 125.0f));
    CHECK(approx(tree.get(items[2])->layoutRect.width, 125.0f));

    // Shrink with a min clamp
    const WidgetId row2 = widgets::createHBox(tree, tree.root(), 0.0f, "Row2");
    tree.get(row2)->layout.anchor = AnchorProps::topLeft(0.0f, 100.0f);
    tree.get(row2)->layout.width = Length::px(200.0f);
    tree.get(row2)->layout.height = Length::px(40.0f);
    const WidgetId s0 = makeBox(tree, row2, 150.0f, 10.0f);
    tree.get(s0)->layout.minWidth = 140.0f;
    const WidgetId s1 = makeBox(tree, row2, 150.0f, 10.0f);
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(s0)->layoutRect.width, 140.0f));
    CHECK(approx(tree.get(s1)->layoutRect.width, 60.0f));

    // RowReverse packs at the end (main-start is the right edge)
    const WidgetId rev = widgets::createFlexBox(tree, tree.root(), FlexDirection::RowReverse, "Rev");
    tree.get(rev)->layout.anchor = AnchorProps::topLeft(0.0f, 200.0f);
    tree.get(rev)->layout.width = Length::px(300.0f);
    tree.get(rev)->layout.height = Length::px(40.0f);
    const WidgetId r0 = makeBox(tree, rev, 50.0f, 10.0f);
    const WidgetId r1 = makeBox(tree, rev, 50.0f, 10.0f);
    tree.get(r1)->layout.margin = Edges{0.0f, 0.0f, 5.0f, 0.0f}; // right margin stays physically on the right
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(r0)->layoutRect.x, 250.0f));
    CHECK(approx(tree.get(r1)->layoutRect.x, 195.0f));
}

void testStyleOverrideMarksLayoutAndReverts() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    StyleSheet sheet;
    StyleRule rule{};
    rule.selector = Name("hoverpad");
    StateStyleOverride hover{};
    hover.requiredState = UiStateFlags::Hovered;
    hover.props.setPadding(Edges::all(10.0f)).setClipChildren(true);
    rule.stateOverrides.push_back(hover);
    sheet.addRule(rule);

    const WidgetId box = widgets::createPanel(tree, tree.root(), "Box");
    tree.get(box)->styleClasses.push_back(Name("hoverpad"));
    tree.get(box)->layout.padding = Edges::all(2.0f);
    makeBox(tree, box, 20.0f, 20.0f);
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(box)->layoutRect.width, 24.0f));

    tree.get(box)->state |= UiStateFlags::Hovered;
    tree.markDirty(box, WidgetDirtyFlags::Style);
    tree.resolveStyles(sheet);
    CHECK(cysokl::hasAny(tree.get(box)->dirty, WidgetDirtyFlags::Layout)); // padding change => Layout
    CHECK(tree.get(box)->clipChildren);
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(box)->layoutRect.width, 40.0f));

    tree.get(box)->state = UiStateFlags::None;
    tree.markDirty(box, WidgetDirtyFlags::Style);
    tree.resolveStyles(sheet);
    CHECK(tree.get(box)->layout.padding == Edges::all(2.0f)); // authored padding restored
    CHECK(!tree.get(box)->clipChildren);                       // style-enabled clip reverts
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(box)->layoutRect.width, 24.0f));
}

void testFocusAndDropIgnoreCollapsedSubtrees() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    const StyleSheet sheet;

    const WidgetId outside = widgets::createButton(tree, tree.root(), "Outside");
    tree.get(outside)->layout.anchor = AnchorProps::topLeft(500.0f, 500.0f);
    tree.get(outside)->layout.width = Length::px(80.0f);
    tree.get(outside)->layout.height = Length::px(30.0f);

    const WidgetId modal = widgets::createModal(tree, tree.root(), "Modal");
    const WidgetId inner = widgets::createButton(tree, modal, "Inner");
    tree.get(inner)->layout.anchor = AnchorProps::topLeft(100.0f, 100.0f);
    tree.get(inner)->layout.width = Length::px(80.0f);
    tree.get(inner)->layout.height = Length::px(30.0f);
    tree.get(inner)->dropTarget = true;

    widgets::setModalOpen(tree, modal, true);
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);

    SpatialFocusManager focus;
    CHECK(focus.setFocus(tree, inner));

    // Close the modal: the inner button keeps its own Visible style and its last layoutRect
    widgets::setModalOpen(tree, modal, false);
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);
    CHECK(!tree.isEffectivelyVisible(inner));
    CHECK(!tree.get(inner)->layoutRect.isEmpty());

    focus.tickFocusRing(1.0f / 60.0f, tree); // focus on a hidden widget is dropped
    CHECK(!focus.focusedWidget().isValid());
    CHECK(!focus.focusRingVisible());
    CHECK(!cysokl::hasAny(tree.get(inner)->state, UiStateFlags::Focused));
    CHECK(!focus.setFocus(tree, inner));
    CHECK(focus.cycleFocus(tree) == outside);
    CHECK(focus.cycleFocus(tree) == outside);

    // Drag & drop: no drop on the collapsed modal content
    const WidgetId src = makeBox(tree, tree.root(), 40.0f, 40.0f, "Src");
    tree.get(src)->layout.anchor = AnchorProps::topLeft(600.0f, 100.0f);
    tree.get(src)->draggable = true;
    engine.layout(tree, metrics);
    DragDropManager dnd;
    CHECK(dnd.beginPotentialDrag(tree, src, {620.0f, 120.0f}, {}));
    dnd.updatePointer(tree, {140.0f, 115.0f});
    CHECK(dnd.isDragging());
    CHECK(!dnd.hoveredTarget().isValid());
    dnd.cancel(tree);

    // Drop target scrolled out of its clipping ScrollView is not hit through the clip
    const WidgetId sv = widgets::createScrollView(tree, tree.root(), true, false, "Scroll");
    tree.get(sv)->layout.anchor = AnchorProps::topLeft(0.0f, 300.0f);
    tree.get(sv)->layout.width = Length::px(200.0f);
    tree.get(sv)->layout.height = Length::px(50.0f);
    const WidgetId slot0 = makeBox(tree, sv, 200.0f, 50.0f, "Slot0");
    const WidgetId slot1 = makeBox(tree, sv, 200.0f, 50.0f, "Slot1"); // y = 350..400, outside the clip
    tree.get(slot0)->dropTarget = true;
    tree.get(slot1)->dropTarget = true;
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);
    CHECK(tree.get(slot1)->layoutRect.contains({100.0f, 375.0f}));
    CHECK(dnd.beginPotentialDrag(tree, src, {620.0f, 120.0f}, {}));
    dnd.updatePointer(tree, {100.0f, 375.0f});
    CHECK(!dnd.hoveredTarget().isValid());
    dnd.updatePointer(tree, {100.0f, 325.0f});
    CHECK(dnd.hoveredTarget() == slot0);
    dnd.cancel(tree);
}

void testDropTargetHonorsWorldTransform() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    // Parent panel translated by +300px: its drop-target child is drawn (and must be hit) 300px to the right
    const WidgetId panel = makeBox(tree, tree.root(), 100.0f, 100.0f, "Panel");
    tree.get(panel)->layout.anchor = AnchorProps::topLeft(0.0f, 200.0f);
    tree.get(panel)->transform.translation = {300.0f, 0.0f};
    const WidgetId slot = makeBox(tree, panel, 100.0f, 100.0f, "Slot");
    tree.get(slot)->dropTarget = true;
    const WidgetId src = makeBox(tree, tree.root(), 40.0f, 40.0f, "Src");
    tree.get(src)->layout.anchor = AnchorProps::topLeft(600.0f, 0.0f);
    tree.get(src)->draggable = true;
    engine.layout(tree, metrics);

    DragDropManager dnd;
    CHECK(dnd.beginPotentialDrag(tree, src, {620.0f, 20.0f}, {}));
    dnd.updatePointer(tree, {50.0f, 250.0f}); // untransformed layout position: nothing is drawn here
    CHECK(dnd.isDragging());
    CHECK(!dnd.hoveredTarget().isValid());
    dnd.updatePointer(tree, {350.0f, 250.0f}); // on screen, where the slot is rendered
    CHECK(dnd.hoveredTarget() == slot);
    dnd.cancel(tree);
}

void testBeginPotentialDragDoesNotMutateTree() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    const WidgetId a = makeBox(tree, tree.root(), 50.0f, 50.0f, "A");
    const WidgetId b = makeBox(tree, tree.root(), 50.0f, 50.0f, "B");
    tree.get(a)->draggable = true;
    tree.get(b)->draggable = true;
    tree.get(b)->layout.anchor = AnchorProps::topLeft(200.0f, 0.0f);
    engine.layout(tree, metrics);

    int cancels = 0;
    DragDropManager dnd;
    dnd.setCallbacks({.canDrop = nullptr, .onDrop = nullptr, .onCancel = [&](const DragPayload&) { ++cancels; }});
    CHECK(dnd.beginPotentialDrag(tree, a, {10.0f, 10.0f}, {}));
    dnd.updatePointer(tree, {100.0f, 100.0f});
    const WidgetId ghost = dnd.ghostWidget();
    CHECK(tree.isAlive(ghost));

    // A new drag while one is active (missed pointer-up): node pointers held by the caller must survive
    const usize countBefore = tree.widgetCount();
    WidgetNode* held = tree.get(b);
    CHECK(dnd.beginPotentialDrag(tree, b, {210.0f, 10.0f}, {}));
    CHECK(tree.widgetCount() == countBefore); // no SlotMap erase (swap-and-pop) inside beginPotentialDrag
    CHECK(held == tree.get(b) && held->kind == WidgetKind::Panel);
    CHECK(cancels == 0); // callbacks deferred too
    CHECK(tree.get(ghost)->resolvedStyle.visibility == Visibility::Collapsed);
    CHECK(!cysokl::hasAny(tree.get(a)->state, UiStateFlags::Dragging));

    dnd.updatePointer(tree, {211.0f, 10.0f}); // flushes the aborted drag
    CHECK(!tree.isAlive(ghost));
    CHECK(cancels == 1);
    dnd.cancel(tree);
}

void testTextInputClampsAndUtf8MaxLength() {
    using namespace cyvitryx;
    WidgetTree tree;
    const WidgetId input = widgets::createTextInput(tree, tree.root());
    widgets::textInputInsertUtf8(tree, input, "Hello world");
    CHECK(tree.get(input)->payload.cursorPos == 11);
    widgets::setText(tree, input, "Hi");
    CHECK(tree.get(input)->payload.cursorPos == 2);
    widgets::textInputBackspace(tree, input); // used to read out of bounds then throw std::out_of_range
    CHECK(tree.get(input)->payload.text == "H");

    // Stale selection written directly in the payload is clamped by every edit function
    tree.get(input)->payload.selectionStart = 0;
    tree.get(input)->payload.selectionEnd = 50;
    tree.get(input)->payload.cursorPos = 50;
    widgets::textInputDelete(tree, input);
    CHECK(tree.get(input)->payload.text.empty());
    tree.get(input)->payload.cursorPos = 99;
    widgets::textInputInsertUtf8(tree, input, "ok");
    CHECK(tree.get(input)->payload.text == "ok");

    // maxLength counts codepoints and never cuts a UTF-8 sequence
    widgets::setText(tree, input, "");
    tree.get(input)->payload.maxLength = 3;
    widgets::textInputInsertUtf8(tree, input, "\xC3\xA9\xC3\xA8\xC3\xA0\xE2\x82\xAC"); // e-acute e-grave a-grave euro
    CHECK(tree.get(input)->payload.text == "\xC3\xA9\xC3\xA8\xC3\xA0");
    widgets::textInputInsertUtf8(tree, input, "x");
    CHECK(tree.get(input)->payload.text == "\xC3\xA9\xC3\xA8\xC3\xA0");
    widgets::textInputSetCursor(tree, input, 3); // inside the 2nd codepoint -> snapped back to its start
    CHECK(tree.get(input)->payload.cursorPos == 2);
}

void testIdKeyDuplicatesAndTabs() {
    using namespace cyvitryx;
    WidgetTree tree;
    const WidgetId a = widgets::createPanel(tree, tree.root(), "A");
    const WidgetId b = widgets::createPanel(tree, tree.root(), "B");
    CHECK(tree.setIdKey(a, "dup").ok());
    CHECK(tree.setIdKey(b, "dup").ok());
    CHECK(tree.findByIdKey("dup") == b);
    CHECK(tree.setIdKey(a, "other").ok()); // renaming A must not erase B's entry
    CHECK(tree.findByIdKey("dup") == b);
    CHECK(tree.findByIdKey("other") == a);
    CHECK(tree.setIdKey(a, "dup").ok());
    CHECK(tree.findByIdKey("dup") == a);
    CHECK(tree.destroyWidget(a).ok()); // destroying the latest holder falls back to B
    CHECK(tree.findByIdKey("dup") == b);
    CHECK(!tree.findByIdKey("other").isValid());

    // TabView: a non-page child (header) must not shift the tab -> page mapping
    const WidgetId tabs = widgets::createTabView(tree, tree.root());
    const WidgetId header = widgets::createPanel(tree, tabs, "Header");
    const WidgetId pageA = widgets::createPanel(tree, tree.root(), "PageA");
    const WidgetId pageB = widgets::createPanel(tree, tree.root(), "PageB");
    widgets::addTab(tree, tabs, "A", pageA);
    widgets::addTab(tree, tabs, "NoPage", WidgetId::invalid());
    widgets::addTab(tree, tabs, "B", pageB);
    CHECK(tree.get(pageA)->inlineStyle.visibility == Visibility::Visible);
    CHECK(tree.get(pageB)->inlineStyle.visibility == Visibility::Collapsed);
    widgets::setActiveTab(tree, tabs, 2);
    CHECK(tree.get(tabs)->payload.selectedIndex == 2);
    CHECK(tree.get(pageB)->inlineStyle.visibility == Visibility::Visible);
    CHECK(tree.get(pageA)->inlineStyle.visibility == Visibility::Collapsed);
    CHECK(!cysokl::hasAny(tree.get(header)->inlineStyle.mask, StylePropBit::Visibility));
}

void testSpatialFocusConeAndTraversalSafety() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    auto btn = [&](const char* name, float x, float y) {
        const WidgetId id = widgets::createButton(tree, tree.root(), name, name);
        tree.get(id)->layout.anchor = AnchorProps::topLeft(x, y);
        tree.get(id)->layout.width = Length::px(20.0f);
        tree.get(id)->layout.height = Length::px(20.0f);
        return id;
    };
    const WidgetId cur = btn("Cur", 90.0f, 90.0f);       // center (100,100)
    const WidgetId steep = btn("Steep", 150.0f, 180.0f); // center (160,190): 56 deg off-axis, close
    const WidgetId ahead = btn("Ahead", 390.0f, 120.0f); // center (400,130): ~6 deg off-axis, far
    tree.resolveStyles(StyleSheet{});
    engine.layout(tree, metrics);
    SpatialFocusManager focus;
    CHECK(focus.setFocus(tree, cur));
    CHECK(focus.navigate(tree, UiNavDirection::Right) == ahead); // inside the 70 deg cone wins
    CHECK(focus.setFocus(tree, cur));
    tree.get(ahead)->state |= UiStateFlags::Disabled;
    CHECK(focus.navigate(tree, UiNavDirection::Right) == steep); // outside-cone fallback when the cone is empty

    // traversePreOrder survives callbacks that reallocate / swap-and-pop the SlotMap
    int visits = 0;
    bool spawned = false;
    tree.traversePreOrder(tree.root(), [&](WidgetNode& n) {
        ++visits;
        if (!spawned && n.id == steep) {
            spawned = true;
            for (int i = 0; i < 300; ++i) {
                widgets::createPanel(tree, tree.root(), "Spawned");
            }
            tree.destroyWidget(cur).ignore();
        }
    });
    CHECK(spawned);
    CHECK(visits >= 300);
}

void testWorldRaycastNormalizesAndRejectsNaN() {
    using namespace cyvitryx;
    WorldSpacePanelDesc desc{};
    desc.widthCm = 100.0f;
    desc.heightCm = 50.0f;
    const WorldSpacePanel panel(desc);
    WorldUiRayHit hit{};
    // Panel plane x = 0 facing +X; ray from 120cm with a non-normalized direction
    CHECK(panel.raycast(cyskalyr::Ray(cyskalyr::Vec3{120.0f, 0.0f, 0.0f}, cyskalyr::Vec3{-2.0f, 0.0f, 0.0f}), hit));
    CHECK(approx(hit.distance, 120.0f));
    CHECK(approx(hit.uv.x, 0.5f) && approx(hit.uv.y, 0.5f));

    const float nan = std::numeric_limits<float>::quiet_NaN();
    WorldUiRayHit nanHit{};
    CHECK(!panel.raycast(cyskalyr::Ray(cyskalyr::Vec3{120.0f, 0.0f, 0.0f}, cyskalyr::Vec3{nan, 0.0f, 0.0f}), nanHit));
    CHECK(!nanHit.hit);
    CHECK(!panel.raycast(cyskalyr::Ray(cyskalyr::Vec3{nan, 0.0f, 0.0f}, cyskalyr::Vec3{-1.0f, 0.0f, 0.0f}), nanHit));
    CHECK(!panel.raycast(cyskalyr::Ray(cyskalyr::Vec3{120.0f, nan, 0.0f}, cyskalyr::Vec3{-1.0f, 0.0f, 0.0f}), nanHit));
    CHECK(!panel.raycast(cyskalyr::Ray(cyskalyr::Vec3{120.0f, 0.0f, 0.0f}, cyskalyr::Vec3{0.0f, 0.0f, 0.0f}), nanHit));
    const cyskalyr::DRay zeroWorld(cyskalyr::DVec3{120.0, 0.0, 0.0}, cyskalyr::DVec3{0.0, 0.0, 0.0});
    CHECK(!panel.raycastWorld(zeroWorld, nanHit)); // no silent fallback to a default axis
}

// --- Virtualized (audit section 5: no test coverage) ---

cyvitryx::WidgetId makeRowWithLabel(cyvitryx::WidgetTree& tree, cyvitryx::WidgetId container) {
    using namespace cyvitryx;
    const WidgetId row = tree.createWidget(WidgetKind::Panel, "Row", container);
    const WidgetId label = widgets::createText(tree, row, "", 12.0f, "Label");
    tree.get(label)->layout.height = Length::px(10.0f);
    return row;
}

void testVirtualListRecyclingAndVisibility() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    const StyleSheet sheet;

    const WidgetId list = tree.createWidget(WidgetKind::VirtualList, "List", tree.root());
    tree.get(list)->layout.anchor = AnchorProps::topLeft(10.0f, 10.0f);
    tree.get(list)->layout.width = Length::px(200.0f);
    tree.get(list)->layout.height = Length::px(100.0f);
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);

    VirtualListController vlist(list, 20.0f, 0.0f, 0);
    vlist.setItemFactory([](WidgetTree& t, WidgetId c) { return makeRowWithLabel(t, c); });
    vlist.setItemBinder([](WidgetTree& t, WidgetId w, usize index) {
        t.get(w)->userTag = static_cast<u32>(index);
        widgets::setText(t, t.get(w)->children.front(), "Item " + std::to_string(index));
    });
    vlist.setTotalItemCount(1000);
    vlist.sync(tree);
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);

    // O(1) index -> widget mapping, consistent with the binder
    for (usize i = vlist.firstVisibleIndex(); i < vlist.lastVisibleIndex(); ++i) {
        const WidgetId w = vlist.widgetForIndex(i);
        CHECK(tree.isAlive(w) && tree.get(w)->userTag == i);
    }
    CHECK(!vlist.widgetForIndex(500).isValid());

    // Scroll by 3 rows: recycled rows are re-bound, marked dirty and their own children follow them
    tree.get(list)->payload.scrollOffset.y = 60.0f;
    vlist.sync(tree);
    const WidgetId recycled = vlist.widgetForIndex(vlist.lastVisibleIndex() - 1);
    CHECK(cysokl::hasAny(tree.get(recycled)->dirty, WidgetDirtyFlags::Layout));
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);
    for (usize i = vlist.firstVisibleIndex(); i < vlist.lastVisibleIndex(); ++i) {
        const WidgetNode* row = tree.get(vlist.widgetForIndex(i));
        const WidgetNode* label = tree.get(row->children.front());
        CHECK(row->userTag == i);
        CHECK(approx(row->layoutRect.y, 10.0f + 20.0f * static_cast<float>(i) - 60.0f));
        CHECK(approx(label->layoutRect.y, row->layoutRect.y)); // child relaid with its recycled row
        CHECK(label->payload.text == "Item " + std::to_string(i));
    }

    // Emptying the list really hides the rows (resolved visibility, not only the inline style)
    vlist.setTotalItemCount(0);
    vlist.sync(tree);
    CHECK(vlist.activeWidgetCount() == 0);
    for (WidgetId child : tree.get(list)->children) {
        CHECK(tree.get(child)->resolvedStyle.visibility == Visibility::Collapsed);
        CHECK(!tree.isEffectivelyVisible(child));
    }

    // Dead pool slots are purged: after clearChildren the list repopulates
    vlist.setTotalItemCount(1000);
    CHECK(tree.clearChildren(list).ok());
    vlist.sync(tree);
    CHECK(vlist.activeWidgetCount() > 0);
    CHECK(vlist.poolWidgetCount() == tree.get(list)->children.size());
    for (usize i = vlist.firstVisibleIndex(); i < vlist.lastVisibleIndex(); ++i) {
        CHECK(tree.isAlive(vlist.widgetForIndex(i)));
    }
}

void testVirtualListDoublePrecisionOffsets() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    const WidgetId list = tree.createWidget(WidgetKind::VirtualList, "Huge", tree.root());
    tree.get(list)->layout.width = Length::px(200.0f);
    tree.get(list)->layout.height = Length::px(370.0f);
    engine.layout(tree, metrics);

    // 2M rows of 37px: absolute offsets ~5.5e7 px are not representable in f32 to the pixel
    VirtualListController vlist(list, 37.0f, 0.0f, 0);
    vlist.setTotalItemCount(2000000);
    tree.get(list)->payload.scrollOffset.y = 37.0f * 1500000.0f;
    vlist.sync(tree);
    CHECK(vlist.firstVisibleIndex() == 1500000);
    const float top = tree.get(list)->contentRect.y;
    for (usize i = 1500000; i < 1500005; ++i) {
        const WidgetNode* row = tree.get(vlist.widgetForIndex(i));
        CHECK(row && approx(row->layoutRect.y - top, 37.0f * static_cast<float>(i - 1500000)));
    }
}

void testVirtualGridRecyclingAndVisibility() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    const WidgetId grid = tree.createWidget(WidgetKind::VirtualGrid, "Grid", tree.root());
    tree.get(grid)->layout.width = Length::px(300.0f);
    tree.get(grid)->layout.height = Length::px(130.0f);
    engine.layout(tree, metrics);

    VirtualGridController vgrid(grid, 4, 60.0f, 60.0f, 5.0f, 5.0f, 0);
    vgrid.setItemBinder([](WidgetTree& t, WidgetId w, usize index) { t.get(w)->userTag = static_cast<u32>(index); });
    vgrid.setTotalItemCount(10000);
    vgrid.sync(tree);
    CHECK(vgrid.firstVisibleIndex() == 0);
    const usize pool = vgrid.poolWidgetCount();

    // Scroll to row 100 (stride 65): window starts at item 400, cells positioned per column
    tree.get(grid)->payload.scrollOffset.y = 6500.0f;
    vgrid.sync(tree);
    CHECK(vgrid.poolWidgetCount() == pool);
    CHECK(vgrid.firstVisibleIndex() == 400);
    for (usize i = vgrid.firstVisibleIndex(); i < vgrid.lastVisibleIndex(); ++i) {
        const WidgetNode* cell = tree.get(vgrid.widgetForIndex(i));
        CHECK(cell && cell->userTag == i);
        CHECK(cell && cysokl::hasAny(cell->dirty, WidgetDirtyFlags::Layout));
        const float col = static_cast<float>(i % 4);
        const float row = static_cast<float>(i / 4 - 100);
        CHECK(cell && approx(cell->layoutRect.x, col * 65.0f));
        CHECK(cell && approx(cell->layoutRect.y, row * 65.0f));
    }
    engine.layout(tree, metrics); // the engine keeps the controller's viewport-relative placement
    const WidgetNode* c401 = tree.get(vgrid.widgetForIndex(401));
    CHECK(approx(c401->layoutRect.x, 65.0f) && approx(c401->layoutRect.y, 0.0f));

    vgrid.setTotalItemCount(0);
    vgrid.sync(tree);
    for (WidgetId child : tree.get(grid)->children) {
        CHECK(tree.get(child)->resolvedStyle.visibility == Visibility::Collapsed);
    }
    vgrid.setTotalItemCount(50);
    CHECK(tree.clearChildren(grid).ok());
    vgrid.sync(tree);
    CHECK(vgrid.activeWidgetCount() > 0);
    CHECK(vgrid.poolWidgetCount() == tree.get(grid)->children.size());
}

// Review 2026-12 (finding 3/6): every writer of the measured label marks Layout, not only Visual.
void testLabelWritersInvalidateNaturalSize() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    const WidgetId dd = widgets::createDropdown(tree, tree.root(), "AutoDropdown");
    tree.resolveStyles(StyleSheet{});
    engine.layout(tree, metrics);
    const float emptyW = tree.get(dd)->layoutRect.width;
    widgets::dropdownAddOption(tree, dd, "Low"); // first option becomes the label
    CHECK(cysokl::hasAny(tree.get(dd)->dirty, WidgetDirtyFlags::Layout));
    engine.layout(tree, metrics);
    const float lowW = tree.get(dd)->layoutRect.width;
    CHECK(lowW > emptyW + 10.0f);
    widgets::dropdownAddOption(tree, dd, "Ultra wide quality preset");
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(dd)->layoutRect.width, lowW)); // label unchanged
    widgets::dropdownSetSelected(tree, dd, 1);
    CHECK(cysokl::hasAny(tree.get(dd)->dirty, WidgetDirtyFlags::Layout));
    engine.layout(tree, metrics);
    CHECK(tree.get(dd)->layoutRect.width > lowW + 50.0f); // auto-width Dropdown grows with its label

    // A selection replaced by input that maxLength rejects entirely is still an edit.
    const WidgetId input = widgets::createTextInput(tree, tree.root());
    widgets::setText(tree, input, "abcdef");
    tree.get(input)->payload.maxLength = 3; // lowered below the current length
    tree.get(input)->payload.selectionStart = 0;
    tree.get(input)->payload.selectionEnd = 2;
    engine.layout(tree, metrics);
    CHECK(!cysokl::hasAny(tree.get(input)->dirty, WidgetDirtyFlags::Layout));
    widgets::textInputInsertUtf8(tree, input, "x");
    CHECK(tree.get(input)->payload.text == "cdef");
    CHECK(cysokl::hasAny(tree.get(input)->dirty, WidgetDirtyFlags::Layout));
    CHECK(cysokl::hasAny(tree.get(input)->dirty, WidgetDirtyFlags::Visual));
}

// Review 2026-12 (finding 7): markDirty stops at already-flagged ancestors without losing invalidations.
void testMarkDirtyEarlyExitKeepsInvalidation() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{1600.0f, 600.0f, 1.0f, {}};
    // Deep auto-sized chain: root > c0 > ... > c39 > label
    WidgetId chain[40]{};
    WidgetId parent = tree.root();
    for (int i = 0; i < 40; ++i) {
        chain[i] = widgets::createVBox(tree, parent, 0.0f, "Chain");
        parent = chain[i];
    }
    const WidgetId label = widgets::createText(tree, parent, "ab", 10.0f, "Leaf");
    tree.resolveStyles(StyleSheet{});
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(chain[0])->layoutRect.width, 2.0f * 5.5f));

    // Two edits before the next layout: the second walk stops early, both are applied.
    widgets::setText(tree, label, "abcd");
    widgets::setText(tree, label, "abcdefghij");
    tree.markDirty(label, WidgetDirtyFlags::Visual);
    for (int i = 0; i < 40; ++i) {
        CHECK(!tree.get(chain[i])->naturalSizeValid);
        CHECK(cysokl::hasAll(tree.get(chain[i])->dirty, WidgetDirtyFlags::SubtreeLayout | WidgetDirtyFlags::SubtreeVisual));
    }
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(chain[0])->layoutRect.width, 10.0f * 5.5f));
    CHECK(approx(tree.get(label)->layoutRect.width, 10.0f * 5.5f));

    // Visual-only marks on a flagged chain leave layout state alone.
    tree.markDirty(label, WidgetDirtyFlags::Visual);
    CHECK(tree.get(chain[0])->naturalSizeValid);
    CHECK(!cysokl::hasAny(tree.get(chain[0])->dirty, WidgetDirtyFlags::SubtreeLayout));

    // Collapsed ancestor: descendants keep stale flags while it is collapsed, edits made meanwhile (early exit
    // inside the collapsed subtree) are still laid out once it is shown again.
    tree.get(chain[10])->inlineStyle.setVisibility(Visibility::Collapsed);
    tree.markDirty(chain[10], WidgetDirtyFlags::Style);
    tree.resolveStyles(StyleSheet{});
    widgets::setText(tree, label, "abc"); // flags the chain while chain[10] is collapsed
    engine.layout(tree, metrics);           // collapsed chain[10] is skipped: its subtree keeps its flags
    CHECK(approx(tree.get(chain[0])->layoutRect.width, 0.0f));
    widgets::setText(tree, label, "abcdefghijklmnopqrst"); // walk stops below chain[10]
    widgets::setText(tree, label, "abcdefghijklmnopqrstuvwxyz0123");
    tree.get(chain[10])->inlineStyle.setVisibility(Visibility::Visible);
    tree.markDirty(chain[10], WidgetDirtyFlags::Style);
    tree.resolveStyles(StyleSheet{});
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(chain[0])->layoutRect.width, 30.0f * 5.5f));
    CHECK(approx(tree.get(label)->layoutRect.width, 30.0f * 5.5f));
    CHECK(approx(tree.get(chain[39])->layoutRect.width, 30.0f * 5.5f));
}

// Review 2026-12 (finding 9): author writes made while a state rule overrides a layout value are kept.
void testStyleOverrideKeepsAuthorWrites() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine engine;
    DisplayMetrics metrics{800.0f, 600.0f, 1.0f, {}};
    StyleSheet sheet;
    StyleRule rule{};
    rule.selector = Name("hoversize");
    StateStyleOverride hover{};
    hover.requiredState = UiStateFlags::Hovered;
    hover.props.setPadding(Edges::all(10.0f)).setSize(Length::px(100.0f), Length::px(40.0f));
    rule.stateOverrides.push_back(hover);
    sheet.addRule(rule);

    const WidgetId box = widgets::createPanel(tree, tree.root(), "Box");
    tree.get(box)->styleClasses.push_back(Name("hoversize"));
    tree.get(box)->layout.padding = Edges::all(2.0f);
    tree.get(box)->layout.width = Length::px(50.0f);
    tree.get(box)->layout.height = Length::px(30.0f);
    tree.resolveStyles(sheet);
    engine.layout(tree, metrics);

    tree.get(box)->state |= UiStateFlags::Hovered;
    tree.markDirty(box, WidgetDirtyFlags::Style);
    tree.resolveStyles(sheet);
    CHECK(tree.get(box)->layout.width == Length::px(100.0f));

    // Edits while hovered: editor width, direct padding write.
    EditorApi editor;
    CHECK(editor.setProperty(tree, box, "width", BindingValue{70.0}).ok());
    tree.get(box)->layout.padding = Edges::all(4.0f);
    tree.markDirty(box, WidgetDirtyFlags::Layout);
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(box)->layoutRect.width, 70.0f));

    // A style pass while still hovered re-applies the override but records the edits as the new base.
    tree.markDirty(box, WidgetDirtyFlags::Style);
    tree.resolveStyles(sheet);
    CHECK(tree.get(box)->layout.width == Length::px(100.0f));
    CHECK(tree.get(box)->layout.padding == Edges::all(10.0f));

    tree.get(box)->state = UiStateFlags::None;
    tree.markDirty(box, WidgetDirtyFlags::Style);
    tree.resolveStyles(sheet);
    CHECK(tree.get(box)->layout.width == Length::px(70.0f));   // used to revert to the stale 50px
    CHECK(tree.get(box)->layout.padding == Edges::all(4.0f));  // used to revert to the stale 2px
    CHECK(tree.get(box)->layout.height == Length::px(30.0f));  // untouched value reverts as before
    engine.layout(tree, metrics);
    CHECK(approx(tree.get(box)->layoutRect.width, 70.0f));

    // Edit while hovered followed directly by unhover (no intermediate style pass).
    tree.get(box)->state |= UiStateFlags::Hovered;
    tree.markDirty(box, WidgetDirtyFlags::Style);
    tree.resolveStyles(sheet);
    CHECK(editor.setProperty(tree, box, "height", BindingValue{55.0}).ok());
    tree.get(box)->state = UiStateFlags::None;
    tree.markDirty(box, WidgetDirtyFlags::Style);
    tree.resolveStyles(sheet);
    CHECK(tree.get(box)->layout.height == Length::px(55.0f));
    CHECK(tree.get(box)->layout.width == Length::px(70.0f));
}

} // namespace

int main() {
    testFlexboxLayout();
    testGridLayout();
    testAnchorsSafeAreaAndHighDpi();
    testVirtualListAndGrid10kItems();
    testInventoryDragAndDrop();
    testControlsAndDrawListBatching();
    testScrollViewOverflowsAndScrolls();
    testAutoContainersMeasureChildren();
    testTextHeuristicCountsCodepoints();
    testIncrementalLayoutAndEdgeSnapping();
    testGridAutoPlacementWithSpans();
    testFlexMinMaxFreezeAndReverse();
    testStyleOverrideMarksLayoutAndReverts();
    testFocusAndDropIgnoreCollapsedSubtrees();
    testDropTargetHonorsWorldTransform();
    testBeginPotentialDragDoesNotMutateTree();
    testTextInputClampsAndUtf8MaxLength();
    testIdKeyDuplicatesAndTabs();
    testSpatialFocusConeAndTraversalSafety();
    testWorldRaycastNormalizesAndRejectsNaN();
    testVirtualListRecyclingAndVisibility();
    testVirtualListDoublePrecisionOffsets();
    testVirtualGridRecyclingAndVisibility();
    // Review 2026-12 regressions
    testLabelWritersInvalidateNaturalSize();
    testMarkDirtyEarlyExitKeepsInvalidation();
    testStyleOverrideKeepsAuthorWrites();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx LayoutAndWidgetsRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx LayoutAndWidgetsRegression PASSED (all Jalon 1 checks OK)\n");
    return EXIT_SUCCESS;
}
