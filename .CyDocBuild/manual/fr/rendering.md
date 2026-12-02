---
id: rendering
title: Rendu et intégration Cyveyl
description: Consommez les lots et distinguez le cœur, les shaders et les moteurs optionnels.
section: Intégration
order: 80
sourceRevision: 1
previous: input-world
next: api
---

## Consommer une liste de dessin {#draw-list}

`UiContext::buildDrawList` remplit `UiDrawList` avec les paramètres de l’image, primitives, rectangles de découpe, paramètres des matériaux, descriptions d’arrière-plan et lots. `UiDrawBatch` identifie les plages et les états de découpe, de matériau et de texture/police associés. Conservez l’ordre des couches et des lots fourni par la bibliothèque.

Le moteur hôte transfère les données, résout textures et polices, lie les ressources compatibles des shaders, exécute les passes d’arrière-plan requises et compose l’UI dans sa cible. Conservez liste et ressources valides jusqu’à la fin du rendu. N’effacez/reconstruisez une liste réutilisée qu’après sa consommation par le moteur.

`UiDrawList::reserve` préalloue les tampons de sortie ; `clear` conserve leur capacité. La capacité des espaces temporaires internes et les mises à jour de l’application influencent aussi les allocations. De nouveaux widgets, des tampons agrandis et des chaînes peuvent allouer, même si une image inchangée en régime établi ne le fait pas.

## Compiler les shaders correspondants {#shaders}

La bibliothèque Slang comprend `UiSdfPrimitives`, `UiMsdfText`, `UiMaterialInterface`, `UiEffectsLib`, `UiBackdropBlur` et `UiComposite`. L’assistant CMake compile les points d’entrée de réduction/agrandissement du flou et de composition si `slangc` est disponible. La sortie configurée utilise SPIR-V 1.6, une disposition scalaire et des matrices par lignes.

Utilisez les structures GPU de `cyvitryx/shared/GpuUiDraw.h` et `GpuCommon.h`. Gardez les versions CPU et shader ensemble. Le paquet installé expose `CyVitryx_SHADERS_DIR` et `CyVitryx_SLANG_INCLUDE_DIRS` ; fournissez ces chemins pour compiler des matériaux personnalisés.

## Périmètre Cyveyl actuel {#cyveyl}

Activez `CYVITRYX_ENABLE_CYVEYL` pour compiler `CyVitryx::CyveylExtension`. Cette cible implémente `cyveyl::renderer::IRenderExtension`, enregistre les chemins d’inclusion Slang et déclare des passes pour `UiOverlay` et `TransparentAndVolumetric` sur le périphérique Cyveyl existant.

Soumettez l’UI superposée par `setOverlayDrawList`, fournissez l’atlas par `setFontAtlas` et gérez les entrées 3D avec `clearWorldPanels`/`addWorldPanel`. Ces API conservent des pointeurs ; l’appelant reste propriétaire de leur durée de vie.

**Les fonctions d’exécution actuelles ne lient pas les pipelines UI et n’émettent pas de commandes de dessin ou de calcul.** Déclarer les passes et incrémenter des compteurs ne garantit pas le rendu final. Implémentez cette partie du moteur avant d’attendre une composition UI visible dans Cyveyl. `VulkanRunner` exécute une voie de test hors écran séparée ; ce n’est pas un moteur de production automatiquement branché à votre application.
