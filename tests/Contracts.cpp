// CyVitryx - tests/Contracts.cpp
// Jalon 0 validation: 16B GPU ABI contracts, CySokl/CySkalyr linkage, StyleSheet/Theme,
// UiMaterial uniform packing, and WidgetTree hierarchy/dirty/lifetime invariants.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cyskalyr/core/Config.h>
#include <cyskalyr/core/Version.h>
#include <cysokl/types/Version.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <type_traits>

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] Contracts.cpp:%d: %s\n", line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

// Compile-time ABI checks (C++20 <-> Slang 16-byte alignment & layout)
static_assert(sizeof(cyvitryx::gpu::GpuUiFrameUniforms) == 64);
static_assert(alignof(cyvitryx::gpu::GpuUiFrameUniforms) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiFrameUniforms>);

static_assert(sizeof(cyvitryx::gpu::GpuUiClipRect) == 96);
static_assert(alignof(cyvitryx::gpu::GpuUiClipRect) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiClipRect>);

static_assert(sizeof(cyvitryx::gpu::GpuUiMaterialUniforms) == 160);
static_assert(alignof(cyvitryx::gpu::GpuUiMaterialUniforms) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiMaterialUniforms>);

static_assert(sizeof(cyvitryx::gpu::GpuUiPrimitive) == 208);
static_assert(alignof(cyvitryx::gpu::GpuUiPrimitive) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiPrimitive>);

static_assert(sizeof(cyvitryx::gpu::GpuUiBackdropPassDesc) == 32);
static_assert(alignof(cyvitryx::gpu::GpuUiBackdropPassDesc) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiBackdropPassDesc>);

// Push constants shared with UiComposite.slang / UiBackdropBlur.slang (<= 128 bytes guaranteed by Vulkan)
static_assert(sizeof(cyvitryx::gpu::GpuUiCompositePush) == 64);
static_assert(sizeof(cyvitryx::gpu::GpuUiKawasePush) == 32);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiCompositePush>);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiKawasePush>);
static_assert(cyvitryx::gpu::CYV_UI_TILE_SIZE % cyvitryx::gpu::CYV_THREAD_GROUP_SIZE_2D == 0);

static_assert(sizeof(cyvitryx::WidgetId) == 4);
static_assert(sizeof(cyvitryx::MaterialId) == 4);

void testVersionAndFloatStrictness() {
    CHECK(cyvitryx::linkedVersion() == cyvitryx::kCyVitryxVersion);
    CHECK(cyvitryx::builtAgainstCySoklVersion() == cysokl::linkedVersion());
    CHECK(cyvitryx::builtAgainstCySkalyrVersion() == cyskalyr::linkedVersion());
    CHECK(cyskalyr::floatEnvironmentIsStrict());
    CHECK(cyskalyr::libraryFloatEnvironmentIsStrict());
}

void testStyleAndThemeCascade() {
    using namespace cyvitryx;
    Theme dark = Theme::createDefaultDark();
    CHECK(dark.name() == "CyngineDark");
    CHECK(dark.metricToken(Name("radiusMd")) == 8.0f);

    ResolvedStyle normalStyle{};
    const Name classes[] = {Name("button")};
    StyleProps inlineOv{};
    inlineOv.setOpacity(0.9f);

    dark.styleSheet().resolve(cysokl::Span<const Name>(classes, 1), inlineOv, UiStateFlags::None, normalStyle);
    CHECK(normalStyle.borderWidth == 1.5f);
    CHECK(normalStyle.cornerRadii.topLeft == 6.0f);
    CHECK(std::fabs(normalStyle.opacity - 0.9f) < 1e-6f);

    ResolvedStyle hoveredStyle{};
    dark.styleSheet().resolve(cysokl::Span<const Name>(classes, 1), StyleProps{}, UiStateFlags::Hovered, hoveredStyle);
    CHECK(hoveredStyle.borderColor == Color::white());

    ResolvedStyle disabledStyle{};
    dark.styleSheet().resolve(cysokl::Span<const Name>(classes, 1), StyleProps{}, UiStateFlags::Disabled, disabledStyle);
    CHECK(std::fabs(disabledStyle.opacity - 0.45f) < 1e-6f);
}

void testMaterialLibraryAndUniformPacking() {
    using namespace cyvitryx;
    UiMaterialLibrary lib;
    CHECK(lib.count() >= 6);
    CHECK(lib.frostedGlassId().isValid());
    CHECK(lib.hologramId().isValid());
    CHECK(lib.liquidGaugeId().isValid());

    UiMaterialInstance holo = lib.instantiateByName("Hologram");
    CHECK(holo.isValid());
    CHECK(holo.effect == UiMaterialEffect::Hologram);
    CHECK(std::fabs(holo.getScalar(Name("scanlineDensity")) - 120.0f) < 1e-5f);

    // Mutate animatable shader uniforms without allocations
    CHECK(holo.setScalar(Name("scanlineSpeed"), 7.5f));
    CHECK(holo.setColor(Name("holoColor"), Color{0.0f, 1.0f, 0.5f, 0.8f}));
    const gpu::GpuUiMaterialUniforms packed = holo.packUniforms(2.5f, 0.016f, 0.9f, 2.0f);
    CHECK(packed.header.y == gpu::CYV_EFFECT_HOLOGRAM);
    CHECK(std::fabs(packed.timeAndOpacity.x - 2.5f) < 1e-6f);
    CHECK(std::fabs(packed.timeAndOpacity.z - 0.9f) < 1e-6f);
    CHECK(std::fabs(packed.timeAndOpacity.w - 2.0f) < 1e-6f);
    CHECK(std::fabs(packed.scalarParams0.y - 7.5f) < 1e-6f);
    CHECK(std::fabs(packed.vecParams0.y - 1.0f) < 1e-6f);
    CHECK(std::fabs(packed.vecParams0.z - 0.5f) < 1e-6f);

    // Custom Slang material + Hot-Reload revision bump
    UiMaterialDesc custom;
    custom.name = "ShieldPulse";
    custom.slangPath = "custom/ShieldPulse.slang";
    custom.entryPoint = "ShieldPulseMaterial";
    custom.effect = UiMaterialEffect::CustomSlang;
    custom.params = {
        {Name("pulse"), UiMaterialParamType::Float, 0, UiMaterialParamValue::fromFloat(0.25f), 0.0f, 1.0f},
    };
    const MaterialId customId = lib.registerMaterial(custom);
    CHECK(customId.isValid());
    CHECK(lib.find(customId)->revision == 1);

    custom.params[0].defaultValue = UiMaterialParamValue::fromFloat(0.8f);
    CHECK(lib.reloadMaterial(customId, custom).ok());
    CHECK(lib.find(customId)->revision == 2);
    UiMaterialInstance reloaded = lib.instantiate(customId);
    CHECK(std::fabs(reloaded.getScalar(Name("pulse")) - 0.8f) < 1e-6f);
}

void testWidgetTreeLifecycleAndDirtyPropagation() {
    using namespace cyvitryx;
    WidgetTree tree;
    CHECK(tree.isAlive(tree.root()));
    CHECK(tree.widgetCount() == 1);

    const WidgetId hud = tree.createWidget(WidgetKind::Panel, "HUD", tree.root());
    const WidgetId bar = tree.createWidget(WidgetKind::HBox, "TopBar", hud);
    const WidgetId btn = tree.createWidget(WidgetKind::Button, "PlayBtn", bar);
    CHECK(tree.widgetCount() == 4);
    CHECK(tree.setIdKey(btn, "btn_play").ok());
    CHECK(tree.findByIdKey("btn_play") == btn);

    // Cycle prevention
    CHECK(tree.reparent(hud, btn).failed());
    CHECK(tree.reparent(tree.root(), btn).failed());

    // Valid reparent
    CHECK(tree.reparent(btn, hud).ok());
    CHECK(tree.get(btn)->parent == hud);
    CHECK(tree.get(bar)->children.empty());

    // Style resolution & opacity cascade
    Theme dark = Theme::createDefaultDark();
    UiMaterialLibrary materials;
    tree.get(hud)->styleClasses.push_back(Name("panel"));
    tree.get(hud)->inlineStyle.setOpacity(0.5f);
    tree.get(btn)->styleClasses.push_back(Name("button"));
    tree.get(btn)->inlineStyle.setOpacity(0.8f);
    tree.resolveStyles(dark.styleSheet(), &materials);

    CHECK(std::fabs(tree.get(hud)->computedOpacity - 0.5f) < 1e-6f);
    CHECK(std::fabs(tree.get(btn)->computedOpacity - 0.4f) < 1e-6f);
    CHECK(!cysokl::hasAny(tree.get(btn)->dirty, WidgetDirtyFlags::Style));

    // Dirty propagation up to root
    tree.markDirty(btn, WidgetDirtyFlags::Layout);
    CHECK(cysokl::hasAny(tree.get(btn)->dirty, WidgetDirtyFlags::Layout));
    CHECK(cysokl::hasAny(tree.get(hud)->dirty, WidgetDirtyFlags::SubtreeLayout));
    CHECK(cysokl::hasAny(tree.get(tree.root())->dirty, WidgetDirtyFlags::SubtreeLayout));

    // Subtree destruction & stale handle detection
    CHECK(tree.destroyWidget(tree.root()).failed());
    CHECK(tree.destroyWidget(hud).ok());
    CHECK(!tree.isAlive(hud));
    CHECK(!tree.isAlive(bar));
    CHECK(!tree.isAlive(btn));
    CHECK(!tree.findByIdKey("btn_play").isValid());
    CHECK(tree.widgetCount() == 1);
    CHECK(tree.destroyWidget(hud).failed());
}


bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

void testMaterialRenameCollision() {
    using namespace cyvitryx;
    UiMaterialLibrary lib;
    const MaterialId holo = lib.hologramId();
    const MaterialId glitch = lib.findByName("Glitch");
    CHECK(holo.isValid() && glitch.isValid());

    // Renaming Hologram onto "Glitch" must be refused and leave the name index intact.
    UiMaterialDesc renamed = *lib.find(holo);
    renamed.name = "Glitch";
    CHECK(lib.reloadMaterial(holo, renamed).failed());
    CHECK(lib.findByName("Glitch") == glitch);
    CHECK(lib.findByName("Hologram") == holo);
    CHECK(lib.find(holo)->name == "Hologram");

    // A rename to a free name still works.
    renamed.name = "HologramV2";
    CHECK(lib.reloadMaterial(holo, renamed).ok());
    CHECK(lib.findByName("HologramV2") == holo);
    CHECK(!lib.findByName("Hologram").isValid());
    CHECK(lib.findByName("Glitch") == glitch);
}

// World transforms are composed with the parents, stored per primitive (glyphs included), and the
// transformed AABB (shadow + AA) is what culling and the shader's coarse reject use.
void testDrawListTransformsBoundsAndCulling() {
    using namespace cyvitryx;
    FontAtlas atlas;
    FontAtlasConfig fcfg{};
    fcfg.pixelHeight = 32.0f;
    atlas.buildFallbackAsciiAtlas(fcfg);

    UiContext ctx;
    ctx.setDisplayMetrics({400.0f, 300.0f, 1.0f, {}});
    ctx.setFontAtlas(&atlas);
    WidgetTree& tree = ctx.tree();

    const WidgetId parent = widgets::createPanel(tree, tree.root(), "ScaledParent");
    {
        WidgetNode* n = tree.get(parent);
        n->layout.anchor = AnchorProps::topLeft(100.0f, 100.0f);
        n->layout.width = Length::px(100.0f);
        n->layout.height = Length::px(50.0f);
        n->inlineStyle.setBackground({0.2f, 0.2f, 0.2f, 1.0f});
        n->inlineStyle.setShadow(6.0f, {3.0f, 4.0f}, {0.0f, 0.0f, 0.0f, 0.5f});
        n->transform.scale = {2.0f, 2.0f}; // pivot = center
    }
    const WidgetId label = widgets::createButton(tree, parent, "Hi", "ChildButton");
    {
        WidgetNode* n = tree.get(label);
        n->layout.width = Length::px(60.0f);
        n->layout.height = Length::px(20.0f);
        n->inlineStyle.setBackground({0.5f, 0.1f, 0.1f, 1.0f});
    }
    // Clipping container with a child entirely outside it: must be culled on the CPU.
    const WidgetId clipper = widgets::createPanel(tree, tree.root(), "Clipper");
    {
        WidgetNode* n = tree.get(clipper);
        n->layout.anchor = AnchorProps::topLeft(10.0f, 200.0f);
        n->layout.width = Length::px(80.0f);
        n->layout.height = Length::px(60.0f);
        n->clipChildren = true;
        n->inlineStyle.setCornerRadii(CornerRadii::all(12.0f));
    }
    const WidgetId inner = widgets::createPanel(tree, clipper, "InnerClipper");
    {
        WidgetNode* n = tree.get(inner);
        n->layout.width = Length::px(80.0f);
        n->layout.height = Length::px(60.0f);
        n->layout.mode = LayoutMode::Canvas; // children positioned by their anchors
        n->clipChildren = true;
        n->inlineStyle.setBackground({0.0f, 0.4f, 0.0f, 1.0f}).setCornerRadii(CornerRadii::all(0.0f));
    }
    const WidgetId outside = widgets::createPanel(tree, inner, "OutsideChild");
    {
        WidgetNode* n = tree.get(outside);
        n->layout.anchor = AnchorProps::topLeft(500.0f, 500.0f);
        n->layout.width = Length::px(10.0f);
        n->layout.height = Length::px(10.0f);
        n->inlineStyle.setBackground({1.0f, 0.0f, 1.0f, 1.0f});
        n->userTag = 0xC011u;
    }
    const WidgetId slice = widgets::createNineSlice(tree, tree.root(), TextureId::make(3, 1), Edges{4.0f, 5.0f, 6.0f, 7.0f});
    {
        WidgetNode* n = tree.get(slice);
        n->layout.anchor = AnchorProps::topLeft(300.0f, 20.0f);
        n->layout.width = Length::px(64.0f);
        n->layout.height = Length::px(32.0f);
        n->inlineStyle.setBorder(2.0f, {1.0f, 1.0f, 1.0f, 1.0f});
        n->userTag = 0x9511u;
    }

    ctx.update(1.0f / 60.0f);
    UiDrawList dl;
    ctx.buildDrawList(dl);

    const WidgetNode* pn = tree.get(parent);
    const WidgetNode* ln = tree.get(label);
    CHECK(pn != nullptr && ln != nullptr);
    if (!pn || !ln) return;
    const Vec2 pivot = pn->layoutRect.center();

    // Expected world matrix of the parent: scale 2 about its center.
    const gpu::GpuUiPrimitive* parentPrim = nullptr;
    const gpu::GpuUiPrimitive* childPrim = nullptr;
    usize glyphs = 0, glyphsWithParentTransform = 0;
    for (const gpu::GpuUiPrimitive& p : dl.primitives) {
        if (p.rect.x == pn->layoutRect.x && p.rect.y == pn->layoutRect.y && p.rect.z == pn->layoutRect.width) parentPrim = &p;
        if (p.rect.x == ln->layoutRect.x && p.rect.y == ln->layoutRect.y && p.rect.z == ln->layoutRect.width) childPrim = &p;
        if (p.meta0.x == gpu::CYV_PRIM_MSDF_GLYPH || p.meta0.x == gpu::CYV_PRIM_SDF_GLYPH) {
            ++glyphs;
            if (near(p.transform0.x, 2.0f) && near(p.transform0.w, 2.0f) && near(p.transform1.z, -pivot.x) &&
                near(p.transform1.w, -pivot.y)) {
                ++glyphsWithParentTransform;
            }
        }
        CHECK(!boundsEmpty(p.bounds));
        CHECK(p.flags0.w != 0xC011u); // fully outside its clip chain: culled
    }
    CHECK(parentPrim != nullptr);
    CHECK(childPrim != nullptr);
    CHECK(glyphs == 2);
    CHECK(glyphsWithParentTransform == glyphs); // labels inherit the (parent) world transform
    if (parentPrim) {
        CHECK(near(parentPrim->transform0.x, 2.0f) && near(parentPrim->transform0.y, 0.0f));
        CHECK(near(parentPrim->transform0.z, 0.0f) && near(parentPrim->transform0.w, 2.0f));
        CHECK(near(parentPrim->transform1.z, -pivot.x) && near(parentPrim->transform1.w, -pivot.y));
        // Screen AABB = scaled rect, grown by the (scaled) shadow and AA pad.
        const float x0 = 2.0f * (pn->layoutRect.x + 3.0f - 6.0f) - pivot.x; // shadow reaches left of the rect
        const float x1 = 2.0f * pn->layoutRect.right() - pivot.x;
        const float y1 = 2.0f * (pn->layoutRect.bottom() + 4.0f + 6.0f) - pivot.y;
        CHECK(near(parentPrim->bounds.x, x0 - 1.5f));
        CHECK(near(parentPrim->bounds.z, 2.0f * (pn->layoutRect.right() + 3.0f + 6.0f) - pivot.x + 1.5f));
        CHECK(parentPrim->bounds.z > x1);
        CHECK(near(parentPrim->bounds.w, y1 + 1.5f));
    }
    if (childPrim) {
        // Child inherits the parent's transform (no own transform).
        CHECK(near(childPrim->transform0.x, 2.0f) && near(childPrim->transform1.z, -pivot.x));
    }

    // Nested clips form a chain (rounded corners of the outer clip survive).
    CHECK(dl.clipRects.size() == 2);
    if (dl.clipRects.size() == 2) {
        CHECK(dl.clipRects[0].meta.x == gpu::CYV_INVALID_INDEX && dl.clipRects[0].meta.y == 0u);
        CHECK(dl.clipRects[1].meta.x == 0u && dl.clipRects[1].meta.y == 1u);
        CHECK(near(dl.clipRects[0].cornerRadii.x, 12.0f));
        CHECK(near(dl.clipRects[1].cornerRadii.x, 0.0f));
        // Clip AABBs include the 1.5px AA margin (partially covered edge pixels are not rejected early);
        // the inner clip has the same shape, so it is bounded by its parent's padded AABB.
        const Rect2f& cr = tree.get(clipper)->layoutRect;
        for (const gpu::GpuUiClipRect& c : dl.clipRects) {
            CHECK(near(c.bounds.x, cr.x - 1.5f) && near(c.bounds.y, cr.y - 1.5f));
            CHECK(near(c.bounds.z, cr.right() + 1.5f) && near(c.bounds.w, cr.bottom() + 1.5f));
        }
        // The edge pixel column just left of the clip (center cr.x - 0.5) is still binned for the clipped inner panel.
        UiTileBins edgeBins;
        buildTileBins(dl, 400, 300, 1u, edgeBins);
        const u32 edgeX = static_cast<u32>(cr.x) - 1u;
        const u32 edgeY = static_cast<u32>(cr.y + cr.height * 0.5f);
        const u32 edgeTile = edgeY * edgeBins.tilesX + edgeX;
        bool innerBinned = false;
        for (u32 k = 0; k < edgeBins.tileRanges[edgeTile * 2u + 1u]; ++k) {
            const gpu::GpuUiPrimitive& p = dl.primitives[edgeBins.primIndices[edgeBins.tileRanges[edgeTile * 2u] + k]];
            innerBinned = innerBinned || (p.meta0.y == 0u && (p.flags0.x & gpu::CYV_PRIM_FLAG_HAS_CLIP) != 0);
        }
        CHECK(innerBinned);
    }

    // Hand-built entries: zero matrix -> identity, bounds filled, self-referencing clip parent cut.
    {
        std::vector<gpu::GpuUiPrimitive> prims(2);
        prims[0].rect = {10.0f, 20.0f, 30.0f, 40.0f};
        prims[1].rect = {0.0f, 0.0f, 8.0f, 8.0f};
        prims[1].transform0 = {0.0f, 0.0f, 0.0f, 0.0f};
        prims[1].bounds = {5.0f, 5.0f, 6.0f, 6.0f}; // builder-made scale-0 primitive: left untouched
        std::vector<gpu::GpuUiClipRect> clips(2);
        clips[1].meta.x = 0u; // valid parent
        normalizeHandBuiltEntries(prims, clips);
        CHECK(near(prims[0].transform0.x, 1.0f) && near(prims[0].transform0.w, 1.0f) && near(prims[0].transform0.y, 0.0f));
        CHECK(near(prims[0].bounds.x, 10.0f - 1.5f) && near(prims[0].bounds.w, 60.0f + 1.5f));
        CHECK(near(prims[1].transform0.x, 0.0f) && near(prims[1].bounds.x, 5.0f));
        CHECK(clips[0].meta.x == gpu::CYV_INVALID_INDEX && near(clips[0].transform0.x, 1.0f));
        CHECK(clips[1].meta.x == 0u);
    }

    // NineSlice: insets in cornerRadii, params0 keeps the border width its HAS_BORDER flag refers to.
    bool foundSlice = false;
    for (const gpu::GpuUiPrimitive& p : dl.primitives) {
        if (p.meta0.x == gpu::CYV_PRIM_NINE_SLICE) {
            foundSlice = true;
            CHECK(near(p.params0.x, 2.0f));
            CHECK((p.flags0.x & gpu::CYV_PRIM_FLAG_HAS_BORDER) != 0);
            CHECK(near(p.cornerRadii.x, 4.0f) && near(p.cornerRadii.y, 5.0f) && near(p.cornerRadii.z, 6.0f) &&
                  near(p.cornerRadii.w, 7.0f));
            CHECK(p.meta0.w == TextureId::make(3, 1).raw());
        }
    }
    CHECK(foundSlice);

    // Batches only break on layer changes / backdrop passes: one batch for this single-layer scene.
    CHECK(dl.batches.size() == 1);
    if (!dl.batches.empty()) {
        CHECK(dl.batches[0].primitiveCount == dl.primitives.size());
        CHECK(dl.batches[0].textureOrFontIndex == gpu::CYV_INVALID_INDEX); // mixed fonts / textures
    }

    // Tile bins: every tile list is ascending and only references primitives overlapping the tile.
    UiTileBins bins;
    buildTileBins(dl, 400, 300, gpu::CYV_UI_TILE_SIZE, bins);
    CHECK(bins.tilesX == 25 && bins.tilesY == 19);
    CHECK(bins.tileRanges.size() == static_cast<usize>(bins.tilesX) * bins.tilesY * 2u);
    usize refs = 0;
    bool ordered = true;
    bool overlapping = true;
    for (u32 t = 0; t < bins.tilesX * bins.tilesY; ++t) {
        const u32 first = bins.tileRanges[t * 2u];
        const u32 count = bins.tileRanges[t * 2u + 1u];
        refs += count;
        const float tx0 = static_cast<float>((t % bins.tilesX) * bins.tileSize);
        const float ty0 = static_cast<float>((t / bins.tilesX) * bins.tileSize);
        for (u32 k = 0; k < count; ++k) {
            const u32 idx = bins.primIndices[first + k];
            if (k > 0 && bins.primIndices[first + k - 1] >= idx) ordered = false;
            const gpu::float4& b = dl.primitives[idx].bounds;
            if (b.z < tx0 || b.x > tx0 + static_cast<float>(bins.tileSize) || b.w < ty0 ||
                b.y > ty0 + static_cast<float>(bins.tileSize)) {
                overlapping = false;
            }
        }
    }
    CHECK(refs == bins.primIndices.size());
    CHECK(ordered);
    CHECK(overlapping);
    CHECK(refs < dl.primitives.size() * bins.tilesX * bins.tilesY / 4u); // binning actually prunes work
}

// Backdrop passes carry the transformed region and are linked from their primitive (meta0.w).
void testBackdropPassLinkage() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({320.0f, 200.0f, 1.0f, {}});
    const WidgetId glass = widgets::createPanel(ctx.tree(), ctx.tree().root(), "Glass");
    WidgetNode* n = ctx.tree().get(glass);
    n->layout.anchor = AnchorProps::topLeft(40.0f, 30.0f);
    n->layout.width = Length::px(100.0f);
    n->layout.height = Length::px(60.0f);
    n->material = ctx.materials().instantiate(ctx.materials().frostedGlassId());
    n->hasCustomMaterial = true;
    n->transform.translation = {10.0f, 5.0f};
    ctx.update(1.0f / 60.0f);
    UiDrawList dl;
    ctx.buildDrawList(dl);
    CHECK(dl.backdropPasses.size() == 1);
    bool linked = false;
    for (const gpu::GpuUiPrimitive& p : dl.primitives) {
        if (p.meta0.x == gpu::CYV_PRIM_BACKDROP_BLUR) {
            linked = p.meta0.w == 0u;
        }
    }
    CHECK(linked);
    if (!dl.backdropPasses.empty()) {
        const gpu::GpuUiBackdropPassDesc& bp = dl.backdropPasses[0];
        CHECK(near(bp.region.x, 50.0f - 1.5f) && near(bp.region.y, 35.0f - 1.5f));
        CHECK(near(bp.region.z, 103.0f) && near(bp.region.w, 63.0f));
        CHECK(near(bp.params.z, 3.0f)); // kawaseIterations
    }
    CHECK(!dl.batches.empty() && dl.batches[0].requiresBackdropPass && dl.batches[0].backdropPassIndex == 0u);
}

} // namespace

int main() {
    testVersionAndFloatStrictness();
    testStyleAndThemeCascade();
    testMaterialLibraryAndUniformPacking();
    testWidgetTreeLifecycleAndDirtyPropagation();
    testMaterialRenameCollision();
    testDrawListTransformsBoundsAndCulling();
    testBackdropPassLinkage();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx Contracts FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx Contracts PASSED (all Jalon 0 checks OK)\n");
    return EXIT_SUCCESS;
}
