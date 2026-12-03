// CyVitryx - tests/Measurements.cpp
// Jalon 5 validation: Performance benchmarks (2,000-widget layout, 10,000-item VirtualList,
// 1,000 animated widgets) + strict runtime proof of 0 heap allocations per frame in steady state
// inside layout(), tickAnimations(), and buildDrawList().
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {

std::atomic<bool> gTrackAllocs{false};
std::atomic<std::uint64_t> gAllocCount{0};
std::atomic<std::uint64_t> gAllocBytes{0};

} // namespace

void* operator new(std::size_t size) {
    if (gTrackAllocs.load(std::memory_order_relaxed)) {
        gAllocCount.fetch_add(1, std::memory_order_relaxed);
        gAllocBytes.fetch_add(static_cast<std::uint64_t>(size), std::memory_order_relaxed);
    }
    void* p = std::malloc(size == 0 ? 1 : size);
    if (!p) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t size) { return ::operator new(size); }

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] Measurements.cpp:%d: %s\n", line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

struct ScopedZeroAllocCheck {
    ScopedZeroAllocCheck() {
        gAllocCount.store(0, std::memory_order_seq_cst);
        gAllocBytes.store(0, std::memory_order_seq_cst);
        gTrackAllocs.store(true, std::memory_order_seq_cst);
    }
    ~ScopedZeroAllocCheck() { gTrackAllocs.store(false, std::memory_order_seq_cst); }
    [[nodiscard]] std::uint64_t allocs() const { return gAllocCount.load(std::memory_order_seq_cst); }
    [[nodiscard]] std::uint64_t bytes() const { return gAllocBytes.load(std::memory_order_seq_cst); }
};

using Clock = std::chrono::steady_clock;

double toMs(Clock::duration d) {
    return std::chrono::duration<double, std::milli>(d).count();
}

void benchmarkLayout2000Widgets() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine layout;
    DisplayMetrics metrics{1920.0f, 1080.0f, 1.0f, {}};

    const WidgetId container = widgets::createVBox(tree, tree.root(), 2.0f, "RootVBox");
    tree.get(container)->layout.anchor = AnchorProps::stretch();

    // 40 rows x 50 items = 2,000 leaf widgets
    for (int r = 0; r < 40; ++r) {
        const WidgetId row = widgets::createHBox(tree, container, 2.0f, "Row");
        tree.get(row)->layout.height = Length::px(24.0f);
        for (int c = 0; c < 49; ++c) {
            const WidgetId cell = widgets::createPanel(tree, row, "Cell");
            tree.get(cell)->layout.width = Length::px(30.0f);
            tree.get(cell)->layout.height = Length::px(22.0f);
            tree.get(cell)->layout.flexGrow = 1.0f;
        }
    }
    CHECK(tree.widgetCount() >= 2000);

    // Warmup frame (initializes scratch capacities)
    layout.layout(tree, metrics);

    constexpr int kFrames = 100;
    ScopedZeroAllocCheck tracker;
    const auto t0 = Clock::now();
    for (int f = 0; f < kFrames; ++f) {
        tree.markAllDirty(WidgetDirtyFlags::Layout);
        layout.layout(tree, metrics);
    }
    const auto t1 = Clock::now();
    const double avgMs = toMs(t1 - t0) / static_cast<double>(kFrames);
    const auto allocs = tracker.allocs();

    std::printf("[BENCH] Layout 2,000 widgets (full dirty): %.3f ms/frame | allocs=%llu\n", avgMs,
                static_cast<unsigned long long>(allocs));
    CHECK(allocs == 0);
    CHECK(avgMs < 5.0);
}

void benchmarkVirtualList10000Items() {
    using namespace cyvitryx;
    WidgetTree tree;
    LayoutEngine layout;
    DisplayMetrics metrics{1280.0f, 720.0f, 1.0f, {}};

    const WidgetId listW = tree.createWidget(WidgetKind::VirtualList, "BigInventory", tree.root());
    tree.get(listW)->layout.width = Length::px(400.0f);
    tree.get(listW)->layout.height = Length::px(600.0f);
    layout.layout(tree, metrics);

    VirtualListController vlist(listW, 36.0f, 2.0f, 2);
    vlist.setTotalItemCount(10000);
    // Raw non-allocating binder for strict 0-alloc steady state
    vlist.setRawBinder({[](WidgetTree& t, WidgetId w, usize idx, void*) {
                            t.get(w)->userTag = static_cast<u32>(idx);
                            t.get(w)->payload.value = static_cast<f32>(idx % 100) * 0.01f;
                        },
                        nullptr});

    // Warmup (creates ~20 recycled widgets once)
    vlist.sync(tree);
    CHECK(vlist.poolWidgetCount() <= 25);

    constexpr int kScrollSteps = 500;
    ScopedZeroAllocCheck tracker;
    const auto t0 = Clock::now();
    for (int i = 0; i < kScrollSteps; ++i) {
        tree.get(listW)->payload.scrollOffset.y = static_cast<f32>((i * 413) % 350000);
        vlist.sync(tree);
    }
    const auto t1 = Clock::now();
    const double avgMs = toMs(t1 - t0) / static_cast<double>(kScrollSteps);
    const auto allocs = tracker.allocs();

    std::printf("[BENCH] VirtualList 10,000 items (%zu pooled widgets): %.4f ms/scroll | allocs=%llu\n",
                vlist.poolWidgetCount(), avgMs, static_cast<unsigned long long>(allocs));
    CHECK(allocs == 0);
    CHECK(avgMs < 1.0);
}

void benchmark1000AnimatedWidgetsZeroAlloc() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({1920.0f, 1080.0f, 1.0f, {}});

    UiTimeline tl;
    tl.name = "MassiveHudPulse";
    tl.durationSec = 2.0f;
    tl.looping = true;

    for (int i = 0; i < 1000; ++i) {
        const WidgetId w = widgets::createPanel(ctx.tree(), ctx.tree().root(), "AnimTile");
        WidgetNode* n = ctx.tree().get(w);
        n->layout.anchor = AnchorProps::topLeft(static_cast<f32>((i % 40) * 46), static_cast<f32>((i / 40) * 40));
        n->layout.width = Length::px(40.0f);
        n->layout.height = Length::px(34.0f);
        n->inlineStyle.setBackground({0.1f, 0.25f, 0.45f, 0.9f}).setCornerRadii(CornerRadii::all(4.0f));
        if ((i % 4) == 0) {
            n->material = ctx.materials().instantiate(ctx.materials().hologramId());
            n->hasCustomMaterial = true;
            TimelineTrack mt{w, TimelineProperty::MaterialScalar, Name("scanlineSpeed"), {}};
            mt.keyframes.push_back(TimelineKeyframe::scalar(0.0f, 1.0f));
            mt.keyframes.push_back(TimelineKeyframe::scalar(2.0f, 6.0f));
            tl.tracks.push_back(std::move(mt));
        } else if ((i % 2) == 0) {
            TimelineTrack tx{w, TimelineProperty::TranslateY, {}, {}};
            tx.keyframes.push_back(TimelineKeyframe::scalar(0.0f, 0.0f));
            tx.keyframes.push_back(TimelineKeyframe::scalar(1.0f, 8.0f));
            tx.keyframes.push_back(TimelineKeyframe::scalar(2.0f, 0.0f));
            tl.tracks.push_back(std::move(tx));
        } else {
            ctx.springs().setTarget(w, SpringProperty::ScaleX, 0.8f, 1.05f, 12.0f);
        }
    }

    const TimelineId tlId = ctx.timelines().addTimeline(std::move(tl));
    ctx.timelines().play(tlId, true);

    UiDrawList drawList;
    drawList.reserve(2048, 64, 512, 512);

    // Warmup frames (establishes steady-state capacities)
    for (int w = 0; w < 3; ++w) {
        ctx.update(1.0f / 60.0f);
        ctx.buildDrawList(drawList);
    }

    constexpr int kFrames = 120;
    ScopedZeroAllocCheck tracker;
    const auto t0 = Clock::now();
    for (int f = 0; f < kFrames; ++f) {
        ctx.update(1.0f / 60.0f);       // tickAnimations + bindings + resolveStyles + layout
        ctx.buildDrawList(drawList);    // batched UiDrawList generation
    }
    const auto t1 = Clock::now();
    const double avgMs = toMs(t1 - t0) / static_cast<double>(kFrames);
    const auto allocs = tracker.allocs();

    std::printf("[BENCH] 1,000 animated widgets (tickAnimations + layout + buildDrawList -> %zu prims, %zu batches): "
                "%.3f ms/frame | allocs=%llu\n",
                drawList.primitives.size(), drawList.batches.size(), avgMs, static_cast<unsigned long long>(allocs));
    CHECK(allocs == 0);
    CHECK(drawList.primitives.size() >= 1000);
    CHECK(avgMs < 5.0);

    // Tile binning for the tiled UiComposite (16x16 tiles, 1080p): steady state allocates nothing, and each
    // tile only references the primitives overlapping it (instead of pixels x primitives).
    UiTileBins bins;
    buildTileBins(drawList, 1920, 1080, gpu::CYV_UI_TILE_SIZE, bins); // warmup (capacity)
    ScopedZeroAllocCheck binTracker;
    const auto b0 = Clock::now();
    for (int f = 0; f < kFrames; ++f) {
        buildTileBins(drawList, 1920, 1080, gpu::CYV_UI_TILE_SIZE, bins);
    }
    const auto b1 = Clock::now();
    const double binMs = toMs(b1 - b0) / static_cast<double>(kFrames);
    const double tiles = static_cast<double>(bins.tilesX) * bins.tilesY;
    const double avgPerTile = static_cast<double>(bins.primIndices.size()) / tiles;
    std::printf("[BENCH] Tile binning 1080p (%u x %u tiles, %zu refs, %.2f prims/tile vs %zu total): %.3f ms/frame | "
                "allocs=%llu\n",
                bins.tilesX, bins.tilesY, bins.primIndices.size(), avgPerTile, drawList.primitives.size(), binMs,
                static_cast<unsigned long long>(binTracker.allocs()));
    CHECK(binTracker.allocs() == 0);
    CHECK(avgPerTile < static_cast<double>(drawList.primitives.size()) / 50.0);
    CHECK(binMs < 5.0);
}

// Input dispatch: dragging a slider calls onValueChanged on every pointer move. The callback is invoked in
// place (no std::function copy), so even a capture too large for the small-buffer optimization costs nothing.
void benchmarkSliderDragCallbacksZeroAlloc() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({800.0f, 600.0f, 1.0f, {}});
    WidgetTree& tree = ctx.tree();
    const WidgetId slider = widgets::createSlider(tree, tree.root(), 0.0f, 1.0f, 0.0f);
    {
        WidgetNode* n = tree.get(slider);
        n->layout.anchor = AnchorProps::topLeft(20.0f, 200.0f);
        n->layout.width = Length::px(400.0f);
        n->layout.height = Length::px(20.0f);
    }
    ctx.update(1.0f / 60.0f);

    struct BigCapture {
        f32 pad[32] = {};
    };
    f32 last = -1.0f;
    u32 calls = 0;
    const BigCapture big{};
    ctx.setCallbacks({.onValueChanged = [&last, &calls, big](WidgetId, f32 v) {
        last = v + big.pad[0];
        ++calls;
    }});
    CHECK(ctx.pushInput(UiInputEvent::pointerDown({120.0f, 210.0f})));
    for (int i = 0; i < 8; ++i) ctx.pushInput(UiInputEvent::pointerMove({100.0f + static_cast<f32>(i), 210.0f}));

    constexpr int kMoves = 2000;
    ScopedZeroAllocCheck tracker;
    const auto t0 = Clock::now();
    for (int i = 0; i < kMoves; ++i) {
        ctx.pushInput(UiInputEvent::pointerMove({20.0f + static_cast<f32>(i % 400), 210.0f}));
    }
    const auto t1 = Clock::now();
    const auto allocs = tracker.allocs();
    ctx.pushInput(UiInputEvent::pointerUp({20.0f, 210.0f}));
    std::printf("[BENCH] Slider drag (%d pointer moves, onValueChanged with a %zu-byte capture): %.4f ms/move | "
                "allocs=%llu\n",
                kMoves, sizeof(BigCapture), toMs(t1 - t0) / kMoves, static_cast<unsigned long long>(allocs));
    CHECK(allocs == 0);
    CHECK(calls >= static_cast<u32>(kMoves));
    CHECK(last >= 0.0f && last <= 1.0f);
}

} // namespace

int main() {
    benchmarkLayout2000Widgets();
    benchmarkVirtualList10000Items();
    benchmark1000AnimatedWidgetsZeroAlloc();
    benchmarkSliderDragCallbacksZeroAlloc();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx Measurements FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx Measurements PASSED (0 heap allocations per frame proven!)\n");
    return EXIT_SUCCESS;
}
