// CyVitryx - tests/Contracts.cpp
// Jalon 0 validation: 16B GPU ABI contracts, CySokl/CySkalyr linkage, StyleSheet/Theme,
// UiMaterial uniform packing, and WidgetTree hierarchy/dirty/lifetime invariants.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cyskalyr/core/Config.h>
#include <cyskalyr/core/Version.h>
#include <cysokl/types/Version.h>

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

static_assert(sizeof(cyvitryx::gpu::GpuUiClipRect) == 32);
static_assert(alignof(cyvitryx::gpu::GpuUiClipRect) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiClipRect>);

static_assert(sizeof(cyvitryx::gpu::GpuUiMaterialUniforms) == 160);
static_assert(alignof(cyvitryx::gpu::GpuUiMaterialUniforms) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiMaterialUniforms>);

static_assert(sizeof(cyvitryx::gpu::GpuUiPrimitive) == 192);
static_assert(alignof(cyvitryx::gpu::GpuUiPrimitive) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiPrimitive>);

static_assert(sizeof(cyvitryx::gpu::GpuUiBackdropPassDesc) == 32);
static_assert(alignof(cyvitryx::gpu::GpuUiBackdropPassDesc) == 16);
static_assert(std::is_trivially_copyable_v<cyvitryx::gpu::GpuUiBackdropPassDesc>);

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

} // namespace

int main() {
    testVersionAndFloatStrictness();
    testStyleAndThemeCascade();
    testMaterialLibraryAndUniformPacking();
    testWidgetTreeLifecycleAndDirtyPropagation();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx Contracts FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx Contracts PASSED (all Jalon 0 checks OK)\n");
    return EXIT_SUCCESS;
}
