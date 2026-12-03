---
id: documents
title: Documents, modèles et édition hôte
description: Enregistrez une interface, rechargez-la dans un arbre et exposez les opérations d’édition.
section: Développement
order: 60
sourceRevision: 2
previous: materials-animation
next: input-world
---

## Enregistrer et charger une interface {#codecs}

`UiDocument` contient une version de schéma, un nom, un thème et un arbre déclaratif de valeurs `UiDocNode`. Les nœuds décrivent disposition, styles locaux, paramètres initiaux des matériaux, contenu, identifiants et enfants. `JsonUiDocCodec` encode un JSON `.cyui` déterministe ; `BinaryUiDocCodec` propose un format compact avec signature de format, version de schéma et vérification d’intégrité XXH64. Le schéma actuel est `kUiDocSchemaVersion` = 2, qui ajoute la transformation et la hauteur de ligne de chaque nœud ; les fichiers de version 1 se chargent toujours (transformation identité), et les versions plus récentes sont refusées. XXH64 détecte une corruption, pas une falsification : les deux décodeurs traitent l’entrée comme non fiable, limitent l’imbrication à `kUiDocMaxDepth` (128) et valident chaque compteur avant d’allouer. Les flottants sont écrits indépendamment de la locale, sous leur forme la plus courte relue à l’identique ; NaN et les infinis sont écrits sous forme des chaînes `"NaN"`, `"Infinity"` et `"-Infinity"`.

Capturez un arbre actif et encodez-le avec le codec JSON :

```cpp
auto document = cyvitryx::captureDocument(
    ui.tree(), ui.tree().root(), &ui.materials(), "Hud");
cyvitryx::JsonUiDocCodec codec;
auto encoded = codec.encodeToString(document);
```

Vérifiez le `Result` renvoyé avant d’accéder à sa valeur. Pour charger des données, décodez-les dans un `UiDocument`, vérifiez le `Status`, puis appelez `instantiateDocument` avec l’arbre de destination, le parent voulu et la bibliothèque de matériaux. Les entrées/sorties de fichiers, la recherche des ressources et la présentation des erreurs relèvent de l’hôte. L’empreinte d’intégrité binaire détecte les corruptions ; elle ne constitue pas une signature d’authenticité.

## Réutiliser un modèle {#templates}

`UiTemplateRegistry` stocke les modèles d’interface réutilisables. Les emplacements et surcharges permettent à l’hôte de remplir une structure commune avec différents contenus. Utilisez des `idKey` stables lorsque les liaisons de données, la sélection d’édition ou les cibles d’animation doivent survivre au rechargement. Résolvez les nouveaux identifiants d’exécution après avoir remplacé un sous-arbre ; les anciens identifiants détruits ne doivent pas être réutilisés.

## Intégrer des outils d’édition {#editor}

`EditorApi` expose inspection, modification de propriétés, détection des éléments pointés, manipulateurs de disposition et rechargement des documents. Construisez les panneaux de sélection et de propriétés de l’hôte autour de ces interfaces. Conservez modèle, politique d’annulation, boîtes de dialogue et persistance dans l’application hôte.

L’API fournit des opérations d’édition et non un éditeur visuel autonome. Un `IUiDocCodec` personnalisé peut intégrer une autre chaîne de ressources, notamment une intégration CyKive fournie séparément ; cette interface n’ajoute pas de dépendance CyKive au cœur.

Consultez les [interfaces publiques](doc:api#interfaces) et l’[identité des widgets](doc:widgets#tree).
