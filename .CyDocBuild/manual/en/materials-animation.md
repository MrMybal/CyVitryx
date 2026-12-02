---
id: materials-animation
title: Materials and animation
description: Apply a Slang material and drive widget or shader properties over time.
section: Development
parent: widgets
order: 50
revision: 1
previous: text
next: documents
---

## Apply a material {#materials}

Obtain a material instance from `UiMaterialLibrary`, assign it to the widget and enable `hasCustomMaterial`. Built-in descriptions cover FrostedGlass, Hologram, LiquidGauge, Glitch, DissolveMask and ColorblindFilter. Their visible result depends on the renderer executing the matching Slang path.

```cpp
auto* node = ui.tree().get(panel);
node->material = ui.materials().instantiate(ui.materials().liquidGaugeId());
node->hasCustomMaterial = true;
```

The C++ material layout packs typed scalar/vector uniforms into GPU data. A custom `.slang` material implements `IUiMaterial`; keep parameter names, offsets and types aligned with its CPU description. FrostedGlass also produces backdrop-pass requirements. The host must provide the previous scene color and execute the blur/composite work; a material instance alone does not capture the background.

## Animate a property {#timeline}

Create `UiTimeline` tracks targeting a `WidgetId`. `TimelineProperty` selects transforms, opacity, colors, widget values or a material parameter. Keyframes contain time in seconds, a value and a cubic Bézier timing curve. Sort the timeline before playing it.

```cpp
cyvitryx::UiTimeline fade;
fade.name = "Reveal";
fade.durationSec = 0.4f;
cyvitryx::TimelineTrack track;
track.target = panel;
track.property = cyvitryx::TimelineProperty::Opacity;
track.keyframes = {
    cyvitryx::TimelineKeyframe::scalar(0.0f, 0.0f),
    cyvitryx::TimelineKeyframe::scalar(0.4f, 1.0f)
};
fade.tracks.push_back(track);
fade.sortKeyframesAndEvents();
const auto animation = ui.timelines().addTimeline(fade);
ui.timelines().play(animation, true);
```

`UiContext::update` advances the player. For shader animation, select `MaterialScalar` or `MaterialColor` and set `materialParam` to the declared parameter name. Avoid assigning the same property from a data binding and a timeline unless you intentionally control their update order.

## Interaction and sound {#interaction}

Use springs for smooth target following and `StateTransitionController` for widget state changes. Timeline event tracks can notify an event callback and `IUiSoundSink`; the host supplies actual audio playback. Accessibility settings expose reduced motion and colorblind modes to the UI pipeline. Confirm your chosen renderer and material implement the intended visual response.
