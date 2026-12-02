# CyVitryx — Plan d'Architecture & Spécification Complète

> **Document de référence & brief d'implémentation** destiné à guider le développement complet de **CyVitryx** (Moteur **UI In-Game, HUD & UI Diégétique 3D Shader-Driven en Slang** de **Cyngine**), bâti sur **`CySokl`** + **`CySkalyr`**, bien distinct de `CyUI` *(ImGui éditeur)* et conçu dès le jour 1 pour l'édition visuelle (WYSIWYG) et le rendu via **`Cyveyl`**.

---

## 1. Vision & Positionnement dans l'écosystème Cyngine

**CyVitryx** est une librairie **C++20 + Slang standalone (licence MIT)** combinant la puissance d'**Unreal UMG/Slate**, la fluidité vectorielle/animée de **Rive**, et la liberté totale de **shaders UI écrits directement en Slang** :

1. **Shaders Slang au cœur de l'UI** :
   * Primitives **SDF analytiques** (rectangles arrondis, bordures, ombres portées, cercles, jauges radiales, courbes Bézier) nettes à toute résolution (4K/8K/High-DPI).
   * **Matériaux & Effets UI personnalisables en `.slang`** (`interface IUiMaterial`) : verre dépoli / **Backdrop Kawase Blur** temps réel, hologrammes, glitch, scanlines, barres de vie liquides/énergie, masques de transition animés, filtres d'accessibilité daltonisme.
   * **Texte MSDF / SDF** vectoriel net à n'importe quel zoom + **RichText** *(couleurs, gras/italique, icônes inline, effets par caractère `[wave]`/`[shake]`)* + i18n.
2. **Pratique pour l'édition (WYSIWYG + Hot-Reload)** :
   * **Modèle Retenu déclaratif** (`.cyui` JSON propre Git-friendly + binaire rapide), Style Sheets / Thèmes, Templates réutilisables (Prefabs UI), **Data Binding réactif (MVVM)**, API d'inspection/hit-test éditeur, et Hot-Reload live.
3. **Animations Complexes** :
   * **Timeline / Sequencer multi-pistes** (keyframes Bézier cubiques sur transform, couleurs, opacité **et tous les paramètres uniformes d'un shader Slang** + Event Tracks audio vers **`CyPhonyr`**).
   * **Ressorts physiques** (`CriticallyDampedSpring` de `CySkalyr`) + State Machine d'états (`Normal / Hovered / Pressed / Focused / Disabled / Selected`).
4. **Bibliothèque Complète de Layout & Widgets** :
   * **Flexbox**, **Grid**, **Canvas/Anchors**, **Safe Area** *(TV / encoche Android)*, **High-DPI**.
   * Tous les widgets de base + **`VirtualList` / `VirtualGrid`** *(10 000+ items d'inventaire en O(1))*, **`DragAndDrop`**, **`ViewportWidget`** *(rendu 3D dans un menu)*, **Navigation spatiale Manette/Clavier/Souris/Tactile**, et **UI Diégétique 3D (`WorldSpaceUi`)** *(écrans de cockpit/terminaux avec raycast 3D)*.

---

## 2. Standards d'ingénierie (alignés sur `CyDSP`, `CySokl` & `Cyveyl`)

* **Langage & Build** : CMake **3.24+**, **C++20** + **Slang**, bibliothèques statiques portables exportées via `find_package(CyVitryx CONFIG REQUIRED)`.
* **Dépendances de base** : **`CySokl::CySokl`** (`../CySokl/build/install`) et **`CySkalyr::CySkalyr`** (`../CySkalyr/build/install`).
* **Zéro dépendance Vulkan dans `CyVitryx::Core`** : produit une **`UiDrawList` batchée minimale** agnostique d'API (100 % testable en headless !).
* **Dépendances tierces minimales vendored *(zéro téléchargement réseau au configure CMake)*** :
  * `stb_truetype.h` *(MIT / Public Domain, vendored dans `third_party/stb/` avec notice)* pour le chargement TTF/OTF et la génération d'atlas SDF/MSDF.
  * `volk` *(MIT, vendored uniquement si `CYVITRYX_BUILD_GPU_TESTS=ON`)* pour le runner de tests GPU headless.
* **Zéro allocation par frame en régime établi** dans `layout()` / `tickAnimations()` / `buildDrawList()` (buffers de commande et pools préalloués).
* **Plateformes cibles** : Windows x64, Linux x64, macOS (ARM64/x64), Android ARM64.
* **Validation opt-in** : `CYVITRYX_BUILD_TESTS`, `CYVITRYX_BUILD_GPU_TESTS`, `CYVITRYX_BUILD_MEASUREMENTS`, `CYVITRYX_SANITIZE_ADDRESS` (OFF par défaut).
* **Licence** : MIT, Copyright © 2026 MrMybal CyberAlien.

---

## 3. Architecture des Cibles CMake & Arborescence

### 3.1 Cibles exportées
| Cible CMake | Rôle | Dépendances |
| --- | --- | --- |
| `CyVitryx::Core` | Arbre de widgets retenu, Layout (Flexbox/Grid/Canvas/SafeArea/DPI), Styles/Thèmes, Data Binding MVVM, Animations (Timeline/Springs/States), Tous les Widgets + VirtualList/DragAndDrop, RichText + Atlas SDF/MSDF + i18n, Navigation spatiale Manette/Clavier/Souris/Touch, UI Diégétique 3D, Format `.cyui` + EditorApi, `UiDrawList` batchée + structs C++20 ↔ Slang. | `CySokl::CySokl`, `CySkalyr::CySkalyr`, `stb_truetype` (vendored) |
| `CyVitryx::GpuShaders` | Bibliothèque de shaders Slang (`CyVitryxShared`, `UiSdfPrimitives`, `UiMsdfText`, `UiBackdropBlur`, `UiMaterialInterface`, effets intégrés `FrostedGlass`, `Hologram`, `LiquidGauge`, `Glitch`, `ColorblindFilter`, `UiComposite`) + export `CyVitryx_SHADERS_DIR`. | `CyVitryx::Core` |
| `CyVitryx::VulkanRunner` *(opt-in tests GPU)* | Runner Vulkan 1.3 headless pour valider le rendu des shaders Slang UI (SDF, MSDF, BackdropBlur, Custom Material) + 0 erreur Validation Layers. | `CyVitryx::GpuShaders`, `volk` |
| `CyVitryx::CyveylExtension` *(opt-in, OFF par défaut)* | Implémente `cyveyl::IRenderExtension` (`RenderStage::UiOverlay` + UI Diégétique 3D, lecture `FrameBlackboard` pour BackdropBlur) sans jamais créer de second `VkDevice`. | `CyVitryx::GpuShaders`, `Cyveyl::Core` |
| `CyVitryx::CyVitryx` | Cible principale (`Core` + `GpuShaders`). | — |

### 3.2 Arborescence du dépôt (`CyVitryx/`)
```text
CyVitryx/
├── CMakeLists.txt
├── CMakePresets.json
├── LICENSE
├── README.md
├── README.fr.md
├── VERSION.md
├── .clang-format
├── .gitignore
├── cmake/
│   ├── CyVitryxConfig.cmake.in
│   ├── SlangShaders.cmake
│   └── toolchains/
├── docs/
│   ├── Architecture.md
│   ├── SlangUiShadersAndEffects.md    # IUiMaterial, SDF, MSDF, Backdrop Kawase Blur, paramètres animables
│   ├── LayoutAndWidgetsGuide.md       # Flexbox, Grid, Canvas, SafeArea, VirtualList, DragAndDrop
│   ├── AnimationsAndTimeline.md       # Sequencer, courbes Bézier, Springs, State Machine, Audio triggers
│   ├── DeclarativeFormatAndEditor.md  # Format .cyui, Templates, MVVM DataBinding, API WYSIWYG, Hot-Reload
│   ├── GamepadAndWorldSpaceUi.md      # Focus spatial manette, Prompts CyPylor, UI Diégétique 3D
│   ├── ConsumerHandoff.md             # Contrat prêt pour Cyveyl, CyngineCore, CyngineEditor, CyPylor, CyPhonyr
│   └── Validation.md
├── include/
│   └── cyvitryx/
│       ├── CyVitryx.h                 # Umbrella header
│       ├── core/
│       │   ├── Types.h                # WidgetId, StyleId, MaterialId, Rect2f, Edges, Color, UiStateFlags
│       │   └── Version.h
│       ├── shared/
│       │   ├── GpuCommon.h            # Macros compatibilité C++20 <-> Slang
│       │   └── GpuUiDraw.h            # GpuUiPrimitive (SDF/Quad/Glyph/Mask), GpuUiMaterialUniforms (align 16B)
│       ├── style/
│       │   ├── Style.h                # StyleProps, StyleSheet, Theme, Variants, StateOverrides
│       │   └── UiMaterial.h           # Descripteur shader .slang, paramètres nommés animables, BackdropBlurDesc
│       ├── layout/
│       │   ├── LayoutEngine.h         # Flexbox, Grid, Canvas/Anchors, SafeArea, High-DPI, dirty propagation
│       │   └── LayoutTypes.h          # Length (px / % / fr / auto), FlexProps, GridProps, AnchorProps
│       ├── text/
│       │   ├── FontAtlas.h            # Chargement TTF/OTF + génération atlas SDF/MSDF + cache glyphes
│       │   ├── RichText.h             # Parseur balises [color]/[b]/[i]/[icon]/[wave]/[shake] + word-wrap
│       │   └── Localization.h         # StringTable i18n + résolution dynamique par clé
│       ├── anim/
│       │   ├── Timeline.h             # UiTimeline multi-pistes (Transform, Color, Opacity, ShaderUniforms) + EventTracks
│       │   ├── SpringAnimator.h       # Micro-interactions via CriticallyDampedSpring (CySkalyr)
│       │   └── StateTransition.h      # Transitions automatiques Normal/Hovered/Pressed/Focused/Disabled/Selected
│       ├── binding/
│       │   └── DataBinding.h          # Observable<T>, DataContext MVVM, expressions & formatage réactif
│       ├── widgets/
│       │   ├── Widget.h               # Classe de base retenue (hiérarchie, dirty flags, clip, material, transform 2D)
│       │   ├── Containers.h           # Panel, Canvas, FlexBox, HBox, VBox, Grid, ScrollView, TabView, Modal, Tooltip
│       │   ├── Virtualized.h          # VirtualList & VirtualGrid (10 000+ items en O(1))
│       │   ├── Controls.h             # Text, RichText, Image, NineSlice, VectorShape, Button, Toggle, Slider, ProgressBar, RadialGauge, TextInput, Dropdown, ViewportWidget
│       │   └── DragAndDrop.h          # Payload typé, DropTarget, Ghost preview, annulation
│       ├── input/
│       │   ├── UiInput.h              # Événements agnostiques (Pointeur, Clavier, Texte/IME, Manette, Tactile)
│       │   ├── SpatialFocus.h         # Navigation spatiale D-Pad / Stick + Focus Ring animé
│       │   ├── PromptProvider.h       # Interface IPromptProvider (prête pour CyPylor::PromptResolver)
│       │   └── SoundSink.h            # Interface IUiSoundSink (prête pour CyPhonyr)
│       ├── document/
│       │   ├── UiDocument.h           # Chargement/Sauvegarde .cyui (JSON strict + binaire) + IUiDocCodec (futur CyKive)
│       │   ├── Templates.h            # Prefabs/Templates UI réutilisables avec slots & overrides
│       │   └── EditorApi.h            # Hit-test Z-order, introspection/édition propriétés, gizmos layout, Hot-Reload
│       ├── render/
│       │   └── DrawListBuilder.h      # Génération UiDrawList batchée (tri couches, clip/masks, backdrop passes, custom shaders)
│       ├── world/
│       │   └── WorldSpaceUi.h         # UI Diégétique 3D (panel transform LWC, raycast Ray3f -> UV locale)
│       ├── runtime/
│       │   └── UiContext.h            # Façade principale update(dt), pushInput(), buildDrawList(), accessibility
│       └── integration/
│           └── CyveylUiExtension.h    # Cible optionnelle CyVitryx::CyveylExtension (RenderStage::UiOverlay)
├── shaders/
│   └── cyvitryx/
│       ├── CyVitryxShared.slang       # Importe include/cyvitryx/shared/*
│       ├── UiMaterialInterface.slang  # interface IUiMaterial + helpers SDF/UV/Noise/Time
│       ├── UiSdfPrimitives.slang      # Rect arrondi, bordure, ombre douce, cercle, jauge radiale, Bézier
│       ├── UiMsdfText.slang           # Rendu texte MSDF/SDF + contour + ombre + effets RichText
│       ├── UiBackdropBlur.slang       # Kawase Dual-Filter Blur pour verre dépoli derrière panneaux
│       ├── UiEffectsLib.slang         # Effets prêts: FrostedGlass, Hologram, LiquidGauge, Glitch, DissolveMask, Colorblind
│       └── UiComposite.slang          # Composition finale alpha/premultiplied/masques sur LDR/HDR
├── src/
│   ├── core/
│   ├── style/
│   ├── layout/
│   ├── text/
│   ├── anim/
│   ├── binding/
│   ├── widgets/
│   ├── input/
│   ├── document/
│   ├── render/
│   ├── world/
│   ├── runtime/
│   └── integration/
├── examples/
│   ├── SciFiHudWithSlangShaders.cpp
│   ├── InventoryVirtualGridDragDrop.cpp
│   ├── TimelineAndSpringAnimationDemo.cpp
│   └── WorldSpaceCockpitPanel.cpp
├── tests/
│   ├── Contracts.cpp                  # Alignement 16B C++<->Slang, UiDrawList, Style/Material ABI
│   ├── LayoutAndWidgetsRegression.cpp # Flexbox, Grid, Anchors, SafeArea, High-DPI, VirtualList 10k items, DragDrop
│   ├── TextAndDocumentRegression.cpp  # Atlas SDF/MSDF, RichText, i18n, round-trip .cyui JSON/binaire, Templates, MVVM
│   ├── AnimationAndFocusRegression.cpp# Timeline Bézier + ShaderUniforms, Springs, StateTransition, Focus spatial manette, WorldSpace raycast
│   ├── GpuUiParityRegression.cpp      # Vulkan headless: compilation Slang + rendu SDF/MSDF/BackdropBlur/CustomMaterial + 0 VL errors
│   └── Measurements.cpp               # Layout 2 000 widgets + VirtualList 10 000 items + 1 000 widgets animés ms/frame + 0 alloc
├── scripts/
│   ├── build.py
│   ├── validate.py
│   └── build_android.py
└── third_party/
    ├── manifest.json
    ├── licenses/
    └── stb/                           # stb_truetype.h (MIT/Public Domain) + volk si GPU tests ON
```

---

## 4. Feuille de Route par Jalons (Exécution Séquentielle)

### Jalon 0 — Socle Projet, Liaison `CySokl` + `CySkalyr`, Structs C++ ↔ Slang & Arbre de Widgets
* [ ] Initialiser le dépôt (`LICENSE` MIT © 2026 MrMybal CyberAlien, `CMakeLists.txt`, `CMakePresets.json`, export `CyVitryxConfig.cmake`, `SlangShaders.cmake`).
* [ ] Brancher `CySokl::CySokl` (`../CySokl/build/install`) et `CySkalyr::CySkalyr` (`../CySkalyr/build/install`).
* [ ] Implémenter `core/`, `shared/GpuUiDraw.h` + `shaders/cyvitryx/CyVitryxShared.slang`, `style/` (`Style`, `UiMaterial`), `widgets/Widget.h`.
* **Validation** : `Contracts.cpp` (`static_assert` 16B C++ ↔ Slang, cycle de vie arbre de widgets, zéro fuite ASan).

### Jalon 1 — Moteur de Layout Complet & Tous les Widgets de Base + `VirtualList` / `DragAndDrop`
* [ ] Implémenter `layout/LayoutEngine.h` (Flexbox, Grid, Canvas/Anchors, Safe Area, High-DPI, dirty propagation).
* [ ] Implémenter `widgets/Containers.h`, `widgets/Virtualized.h` (`VirtualList`/`VirtualGrid`), `widgets/Controls.h`, `widgets/DragAndDrop.h` et `render/DrawListBuilder.h` (batching minimal, clips/masks, backdrop markers, custom materials).
* **Validation** : `LayoutAndWidgetsRegression.cpp` (tests géométriques exacts Flexbox/Grid/Anchors/SafeArea, `VirtualList` 10 000 items ne créant que ~20 widgets visibles, scénario complet `DragAndDrop` inventaire).

### Jalon 2 — Texte SDF/MSDF, RichText, i18n, Format `.cyui`, Templates, MVVM & `EditorApi`
* [ ] Implémenter `text/FontAtlas.h` (`stb_truetype` vendored + génération champs de distance SDF/MSDF), `text/RichText.h`, `text/Localization.h`.
* [ ] Implémenter `binding/DataBinding.h` (MVVM réactif), `document/UiDocument.h` (JSON strict & binaire `.cyui` + `IUiDocCodec` futur `CyKive`), `document/Templates.h` et `document/EditorApi.h` (hit-test, édition propriétés, Hot-Reload).
* **Validation** : `TextAndDocumentRegression.cpp` (word-wrap/RichText, i18n switch live, round-trip `.cyui` JSON ↔ binaire, propagation MVVM, Templates avec overrides).

### Jalon 3 — Animations Complexes (Timeline + Springs + States), Focus Manette & UI Diégétique 3D
* [ ] Implémenter `anim/Timeline.h` (pistes Transform/Couleur/Opacité/**ShaderUniforms** + courbes Bézier + EventTracks vers `IUiSoundSink`), `anim/SpringAnimator.h` (`CriticallyDampedSpring` de `CySkalyr`), `anim/StateTransition.h`.
* [ ] Implémenter `input/UiInput.h`, `input/SpatialFocus.h` (navigation spatiale D-Pad/Stick + focus ring), `input/PromptProvider.h`, `world/WorldSpaceUi.h` (raycast 3D `CySkalyr` → UV locale), `runtime/UiContext.h` (accessibilité + filtres daltonisme).
* **Validation** : `AnimationAndFocusRegression.cpp` (évaluation exacte courbes Bézier & paramètres shaders animés, ressorts convergents, navigation D-Pad 4 directions sur grille irrégulière, raycast 3D sur panneau de cockpit incliné).

### Jalon 4 — Bibliothèque de Shaders Slang (`CyVitryx::GpuShaders`) & Validation GPU Headless
* [ ] Écrire tous les shaders Slang dans `shaders/cyvitryx/` (`UiMaterialInterface`, `UiSdfPrimitives`, `UiMsdfText`, `UiBackdropBlur` Kawase, `UiEffectsLib` FrostedGlass/Hologram/LiquidGauge/Glitch/Dissolve/Colorblind, `UiComposite`).
* [ ] Implémenter `CyVitryx::VulkanRunner` *(opt-in tests GPU, `volk` vendored)* et `tests/GpuUiParityRegression.cpp` (rendu offscreen d'un HUD complet avec SDF arrondi + texte MSDF + BackdropBlur + shader Slang custom + **0 erreur Vulkan Validation Layers**).

### Jalon 5 — Extension **`Cyveyl`**, Benchmarks & Handoff **Cyngine**
* [ ] Préparer la cible optionnelle `CyVitryx::CyveylExtension` (`CYVITRYX_ENABLE_CYVEYL=OFF` par défaut, auto-activable quand `../Cyveyl/build/install` est présent) implémentant `cyveyl::IRenderExtension` (`RenderStage::UiOverlay` + UI Diégétique 3D + lecture `FrameBlackboard`).
* [ ] Implémenter `tests/Measurements.cpp` (layout 2 000 widgets, `VirtualList` 10 000 items, 1 000 widgets animés + preuve **0 alloc par frame**), `examples/`, `scripts/build.py`, `scripts/validate.py`, `scripts/build_android.py` et `docs/ConsumerHandoff.md`.

---

## 5. Consignes Opérationnelles pour l'Agent d'Implémentation

1. **Zéro Vulkan dans `CyVitryx::Core`** : `Core` produit une `UiDrawList` purement agnostique et passe 100 % de ses tests CPU en headless.
2. **Shaders Slang de première classe** : tout widget/conteneur doit pouvoir recevoir un `UiMaterial` Slang personnalisé dont les paramètres uniformes sont directement animables par `UiTimeline` et `StateTransition`.
3. **Éditabilité WYSIWYG native** : aucun état UI ne doit être enfermé dans du code impératif opaque — tout (hiérarchie, styles, matériaux Slang, timelines, bindings) doit faire un round-trip propre dans `.cyui` JSON/binaire via `EditorApi`.
4. **Avancer jalon par jalon** : compiler sans warnings critiques (`/W4` / `-Wall -Wextra`) et passer 100 % des tests du jalon `N` avant d'ouvrir le jalon `N+1`.
