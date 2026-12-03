---
id: api
title: Carte de l’API publique
description: Retrouvez les cibles installées, les en-têtes publics et les contrats principaux d’exécution.
section: Référence
kind: api
order: 90
sourceRevision: 2
previous: tracing
next: troubleshooting
---

## Choisir une cible CMake {#targets}

| Cible | Contrat |
| --- | --- |
| `CyVitryx::Core` | UI retenue, texte, animations, documents, entrées et construction des listes de dessin. Sans dépendance Vulkan. |
| `CyVitryx::GpuShaders` | Core et chemins d’intégration de la bibliothèque de shaders Slang. |
| `CyVitryx::CyVitryx` | Cible pratique regroupant Core et GpuShaders. |
| `CyVitryx::VulkanRunner` | Outil de test Vulkan hors écran de l’arborescence de compilation, compilé avec les tests GPU ; ni installé ni exporté. |
| `CyVitryx::CyveylExtension` | Intégration optionnelle au graphe Cyveyl, avec son [périmètre d’exécution actuel](doc:rendering#cyveyl). |

## Points d’entrée d’exécution {#runtime}

Incluez `<cyvitryx/CyVitryx.h>` pour l’API globale, ou les en-têtes publics individuels. Les signatures suivantes sont une sélection de points d’intégration, pas un index complet produit par un compilateur :

```cpp
void UiContext::setDisplayMetrics(const DisplayMetrics& metrics) noexcept;
bool UiContext::pushInput(const UiInputEvent& ev);
void UiContext::update(f32 dt);
void UiContext::buildDrawList(UiDrawList& outList);
void UiContext::setFontAtlas(const FontAtlas* atlas) noexcept;
void UiContext::setSoundSink(IUiSoundSink* sink) noexcept;
```

`dt` est le temps écoulé en secondes. `pushInput` indique si l’UI a consommé un événement. `buildDrawList` écrit dans le stockage de l’appelant. Polices et sorties audio restent la propriété de l’appelant ; le contexte conserve leurs pointeurs. Préparez les durées de vie avant d’utiliser ces appels.

## Retrouver une interface {#interfaces}

| En-tête public sous `cyvitryx/` | Principaux types / rôle |
| --- | --- |
| `runtime/UiContext.h` | `UiContext`, rappels, réglages d’affichage et d’accessibilité. |
| `widgets/Widget.h`, `widgets/Controls.h`, `widgets/Containers.h` | `WidgetTree`, identifiants des nœuds et fonctions de création. |
| `widgets/Virtualized.h`, `widgets/DragAndDrop.h` | Contrôleurs virtualisés et charges utiles du glisser-déposer. |
| `layout/LayoutEngine.h` | Calcul de la mise en page retenue. |
| `style/Style.h`, `style/UiMaterial.h` | Thèmes, styles et descriptions/instances des matériaux. |
| `text/FontAtlas.h`, `text/RichText.h`, `text/Localization.h` | Atlas de glyphes, texte enrichi et traductions. |
| `anim/Timeline.h`, `anim/SpringAnimator.h`, `anim/StateTransition.h` | Animations par timeline, ressort et état. |
| `binding/DataBinding.h` | `Observable<T>`, `DataContext`, `WidgetBinding`. |
| `document/UiDocument.h`, `document/Templates.h`, `document/EditorApi.h` | Codecs, modèles et opérations d’édition hôte. |
| `render/DrawListBuilder.h`, `shared/GpuUiDraw.h` | Lots de dessin et structures CPU/GPU. |
| `input/UiInput.h`, `input/SpatialFocus.h` | Événements et navigation directionnelle. |
| `world/WorldSpaceUi.h` | Poses de panneaux, impacts de rayons et conversions de coordonnées. |
| `integration/CyveylUiExtension.h` | Intégration optionnelle ; demande les en-têtes Cyveyl. |

Consultez l’en-tête installé correspondant à votre version pour les déclarations et types de retour complets. Vérifiez les valeurs `Status`/`Result` des opérations susceptibles d’échouer. Le [tutoriel du premier panneau](doc:quickstart) illustre la propriété des objets et l’ordre des appels dans un programme complet.
