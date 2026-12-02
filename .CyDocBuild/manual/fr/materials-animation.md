---
id: materials-animation
title: Matériaux et animations
description: Appliquez un matériau Slang et animez les propriétés des widgets ou des shaders.
section: Développement
parent: widgets
order: 50
sourceRevision: 1
previous: text
next: documents
---

## Appliquer un matériau {#materials}

Obtenez une instance depuis `UiMaterialLibrary`, affectez-la au widget et activez `hasCustomMaterial`. Les descriptions intégrées comprennent FrostedGlass, Hologram, LiquidGauge, Glitch, DissolveMask et ColorblindFilter. Leur résultat visible dépend de l’exécution du chemin Slang correspondant par le moteur de rendu.

```cpp
auto* node = ui.tree().get(panel);
node->material = ui.materials().instantiate(ui.materials().liquidGaugeId());
node->hasCustomMaterial = true;
```

La description C++ regroupe les paramètres scalaires/vectoriels typés dans les données GPU. Un matériau `.slang` personnalisé implémente `IUiMaterial` ; maintenez les noms, positions et types de ses paramètres en accord avec la description CPU. FrostedGlass émet aussi des besoins de passes d’arrière-plan. L’hôte doit fournir la couleur de la scène précédente et exécuter le flou puis la composition ; instancier le matériau ne capture pas l’arrière-plan.

## Animer une propriété {#timeline}

Créez des pistes `UiTimeline` ciblant un `WidgetId`. `TimelineProperty` sélectionne transformations, opacité, couleurs, valeurs des widgets ou paramètres des matériaux. Chaque clé contient un temps en secondes, une valeur et une courbe temporelle de Bézier cubique. Triez la timeline avant de la lancer.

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

`UiContext::update` fait avancer le lecteur. Pour un shader, sélectionnez `MaterialScalar` ou `MaterialColor` et donnez à `materialParam` le nom déclaré du paramètre. Évitez qu’une liaison de données et une timeline écrivent la même propriété, sauf si vous maîtrisez volontairement leur ordre d’actualisation.

## Interactions et son {#interaction}

Utilisez les ressorts pour suivre une cible en douceur et `StateTransitionController` pour les changements d’état des widgets. Les pistes d’événements peuvent notifier un rappel et `IUiSoundSink` ; l’hôte assure la lecture audio réelle. Les réglages d’accessibilité transmettent la réduction des animations et les modes daltonisme au traitement UI. Vérifiez que le moteur de rendu et le matériau retenus produisent la réponse visuelle voulue.
