---
id: rendering
title: Rendu et intégration Cyveyl
description: Consommez les lots et distinguez le cœur, les shaders et les moteurs optionnels.
section: Intégration
order: 80
sourceRevision: 3
previous: input-world
next: tracing
---

## Consommer une liste de dessin {#draw-list}

`UiContext::buildDrawList` remplit `UiDrawList` avec les paramètres de l’image, primitives, rectangles de découpe, paramètres des matériaux, descriptions d’arrière-plan et lots. Les indices de découpe, de matériau et de texture sont portés par chaque primitive : un `UiDrawBatch` n’est donc coupé que par un changement de couche ou par une primitive de flou d’arrière-plan. Conservez l’ordre des couches et des lots fourni par la bibliothèque.

Chaque primitive porte sa transformation monde composée (`transform0` = matrice 2×2, `transform1.zw` = translation ; les enfants héritent des transformations de leurs parents) et `bounds`, sa boîte englobante transformée à l’écran, ombre, contour et anticrénelage compris. Utilisez `bounds` pour l’élimination et le découpage en tuiles ; pour une primitive ajoutée à la main, remplissez-le avec `computePrimitiveBounds()`. Les rectangles de découpe forment une chaîne de parents, de sorte que les découpes arrondies imbriquées sont toutes respectées. Les couleurs sont linéaires ; la composition de référence mélange en linéaire prémultiplié et encode en sRGB en sortie.

Le moteur hôte transfère les données, résout textures et polices, lie les ressources compatibles des shaders, exécute les passes d’arrière-plan requises et compose l’UI dans sa cible. Conservez liste et ressources valides jusqu’à la fin du rendu. N’effacez/reconstruisez une liste réutilisée qu’après sa consommation par le moteur.

`UiDrawList::reserve` préalloue les tampons de sortie ; `clear` conserve leur capacité. La capacité des espaces temporaires internes et les mises à jour de l’application influencent aussi les allocations. De nouveaux widgets, des tampons agrandis et des chaînes peuvent allouer, même si une image inchangée en régime établi ne le fait pas.

## Compiler les shaders correspondants {#shaders}

La bibliothèque Slang comprend `UiSdfPrimitives`, `UiMsdfText`, `UiMaterialInterface`, `UiEffectsLib`, `UiBackdropBlur` et `UiComposite`. L’assistant CMake compile les points d’entrée de réduction/agrandissement du flou et de composition si `slangc` est disponible. La sortie configurée utilise SPIR-V 1.6, une disposition scalaire et des matrices par lignes. `UiComposite` lit des listes de primitives par tuile (tuiles de 16×16 pixels construites côté CPU par `buildTileBins`, liaisons 8 et 9) et jusqu’à 8 textures échantillonnées pour les primitives Image, NineSlice et ViewportEmbed (liaison 10). Les dispositions de constantes de push `GpuUiCompositePush` et `GpuUiKawasePush` sont partagées dans `GpuUiDraw.h`.

Utilisez les structures GPU de `cyvitryx/shared/GpuUiDraw.h` et `GpuCommon.h`. Gardez les versions CPU et shader ensemble. Le paquet installé expose `CyVitryx_SHADERS_DIR` et `CyVitryx_SLANG_INCLUDE_DIRS` ; fournissez ces chemins pour compiler des matériaux personnalisés.

## Périmètre Cyveyl actuel {#cyveyl}

Activez `CYVITRYX_ENABLE_CYVEYL` pour compiler `CyVitryx::CyveylExtension`. Cette cible implémente `cyveyl::renderer::IRenderExtension` et enregistre, sur le périphérique Cyveyl existant, les chemins d’inclusion Slang transmis à l’exécution par `setShaderIncludeDirs()`. L’extension est expérimentale.

Soumettez l’UI superposée par `setOverlayDrawList`, fournissez l’atlas par `setFontAtlas` et gérez les entrées 3D avec `clearWorldPanels`/`addWorldPanel`. Ces API conservent des pointeurs ; l’appelant reste propriétaire de leur durée de vie.

**L’extension n’enregistre aucune passe dans le graphe de rendu.** Le contenu d’overlay, d’arrière-plan flouté ou de panneaux 3D qui lui est soumis est compté dans ses statistiques `skipped*`, sans être rendu. Les pipelines Cyveyl n’exposent que le jeu bindless global et des push constants : une composition visible demande des variantes bindless de `UiComposite.slang` et `UiBackdropBlur.slang`. `VulkanRunner` exécute une voie de test hors écran séparée ; ce n’est pas un moteur de production automatiquement branché à votre application.
