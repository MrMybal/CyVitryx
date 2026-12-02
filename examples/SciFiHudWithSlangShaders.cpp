// CyVitryx Example — SciFiHudWithSlangShaders.cpp
// Demonstrates FrostedGlass BackdropBlur, Hologram, LiquidGauge Slang materials, MVVM binding,
// RichText markup, and zero-alloc batched UiDrawList generation.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cstdio>

int main() {
    using namespace cyvitryx;

    FontAtlas atlas;
    atlas.buildFallbackAsciiAtlas();

    UiContext ui;
    ui.setDisplayMetrics({1920.0f, 1080.0f, 1.0f, SafeAreaInsets{48.0f, 32.0f, 48.0f, 32.0f}});
    ui.setFontAtlas(&atlas);

    // Safe-area anchored HUD root container
    const WidgetId hud = widgets::createPanel(ui.tree(), ui.tree().root(), "SciFiHud");
    ui.tree().get(hud)->layout.anchor = AnchorProps::topLeft(0.0f, 0.0f);
    ui.tree().get(hud)->layout.anchor.respectSafeArea = true;
    ui.tree().get(hud)->layout.width = Length::px(420.0f);
    ui.tree().get(hud)->layout.height = Length::px(180.0f);
    ui.tree().get(hud)->layout.padding = Edges::all(16.0f);
    ui.tree().get(hud)->material = ui.materials().instantiate(ui.materials().frostedGlassId());
    ui.tree().get(hud)->hasCustomMaterial = true;

    const WidgetId title = widgets::createRichText(
        ui.tree(), hud, "[color=#33E0FF][b]VANGUARD MK-IV[/b][/color] [wave]ONLINE[/wave]", 22.0f, "Title");
    (void)title;

    const WidgetId shieldBar = widgets::createProgressBar(ui.tree(), hud, 0.85f, "ShieldLiquid");
    ui.tree().get(shieldBar)->layout.width = Length::px(360.0f);
    ui.tree().get(shieldBar)->layout.height = Length::px(36.0f);
    ui.tree().get(shieldBar)->material = ui.materials().instantiate(ui.materials().liquidGaugeId());
    ui.tree().get(shieldBar)->hasCustomMaterial = true;

    // Bind reactive MVVM health/shield ratio directly to LiquidGauge Slang uniform `fillRatio`
    ui.dataContext().bind({shieldBar, "ship.shield", WidgetBindTarget::NumericValue, "", ""});
    ui.dataContext().bind({shieldBar, "ship.shield", WidgetBindTarget::MaterialScalar, "", "fillRatio"});
    ui.dataContext().setFloat("ship.shield", 0.72);

    UiDrawList drawList;
    for (int f = 0; f < 5; ++f) {
        ui.update(1.0f / 60.0f);
        ui.buildDrawList(drawList);
    }

    std::printf("SciFiHudWithSlangShaders: %zu primitives, %zu batches, %zu backdrop passes, %zu Slang material uniforms\n",
                drawList.primitives.size(), drawList.batches.size(), drawList.backdropPasses.size(),
                drawList.materials.size());
    return 0;
}
