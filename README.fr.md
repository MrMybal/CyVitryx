# CyVitryx

**Moteur d'UI In-Game, HUD & UI Diégétique 3D piloté par Shaders Slang pour Cyngine** (C++20 + Slang, licence MIT).

Bâti sur **`CySokl`** et **`CySkalyr`**, bien distinct de l'UI éditeur (`CyUI`/ImGui), conçu dès le jour 1 pour l'édition visuelle WYSIWYG (`.cyui`), les matériaux Slang animables, les animations complexes, le zéro-allocation par frame et l'intégration native dans **`Cyveyl`**.

## Fonctionnalités Clés
- **Shaders Slang au cœur de l'UI (`CyVitryx::GpuShaders`)** : primitives SDF analytiques, texte MSDF/SDF (`stb_truetype` vendored), Kawase Dual-Filter BackdropBlur et `interface IUiMaterial` (`FrostedGlass`, `Hologram`, `LiquidGauge`, `Glitch`, `DissolveMask`, `ColorblindFilter`, matériaux `.slang` custom) dont les paramètres uniformes sont **directement animables par la Timeline et les transitions d'état**.
- **Layout & Widgets Complets** : Flexbox, Grid, Canvas/Anchors, Safe Area, High-DPI, `VirtualList`/`VirtualGrid` (10 000+ items en O(1)), `RichText` (`[color]`/`[b]`/`[i]`/`[icon]`/`[wave]`/`[shake]`) + i18n, `DragAndDrop`, `ViewportWidget`, et tous les contrôles interactifs.
- **Éditabilité WYSIWYG & Déclarative** : format `.cyui` JSON strict Git-friendly + binaire compact vérifié XXH64 + `IUiDocCodec` (prêt pour `CyKive`), Thèmes/StyleSheets, Templates/Prefabs avec slots & overrides, Data Binding MVVM (`Observable<T>`), et `EditorApi` (hit-test Z-order, introspection/édition live, gizmos layout, Hot-Reload).
- **Animations, Manette & UI Diégétique 3D** : `UiTimeline` (courbes Bézier cubiques + EventTracks → `IUiSoundSink`/`CyPhonyr`), `CriticallyDampedSpring`, `StateTransition`, `SpatialFocus` manette + `IPromptProvider` (`CyPylor`), et `WorldSpacePanel` LWC (`Ray3f`/`DRay` → UV locale).
- **Zéro Vulkan dans `CyVitryx::Core`** : produit une `UiDrawList` batchée agnostique d'API avec **0 allocation heap par frame** en régime établi.

## Build & Validation
```bash
python scripts/validate.py
python scripts/validate.py --gpu --slang-dir <SLANG_ROOT> --vk-layer-path <VVL_DIR>
python scripts/validate.py --cyveyl --slang-dir <SLANG_ROOT>
```

Voir [docs/ConsumerHandoff.md](docs/ConsumerHandoff.md) et [docs/Validation.md](docs/Validation.md) pour les contrats d'intégration et les mesures de performance.

## Licence
Licence MIT — Copyright © 2026 MrMybal CyberAlien.
