---
id: troubleshooting
title: Résoudre les problèmes d’intégration
description: Corrigez paquets manquants, sortie invisible, problèmes de texte et allocations par image.
section: Introduction
parent: quickstart
order: 100
sourceRevision: 1
previous: api
next: licenses
---

## CMake ne trouve pas une dépendance {#packages}

Vérifiez que CySokl et CySkalyr sont des paquets installés, pas seulement des dossiers de sources. Donnez à `CMAKE_PREFIX_PATH` les préfixes d’installation, ou définissez leurs dossiers de paquets `CySokl_DIR`/`CySkalyr_DIR`. Utilisez des versions compatibles avec 0.2 et 0.10 respectivement. Si CMake signale des variantes incompatibles, recompilez les deux dépendances avec le même réglage statique/partagé. Utilisez un dossier de compilation neuf après un changement de chaîne d’outils ou d’architecture.

## Le programme fonctionne mais aucune UI n’apparaît {#invisible}

Vérifiez d’abord si `UiDrawList::primitives` est vide. Dans ce cas, examinez tailles, visibilité, rattachement au parent et état de modification des widgets ; appelez `update` avant de produire les données de dessin. Si des primitives existent, contrôlez transferts, liaisons de ressources, cible de sortie et passes de composition dans votre moteur de rendu.

Les exemples sont des programmes console. L’extension Cyveyl actuelle déclare des passes sans exécuter les commandes de rendu UI. Leur lancement n’ouvre donc pas automatiquement une interface graphique. Consultez le [contrat de rendu](doc:rendering#cyveyl).

## Les shaders ou le texte manquent {#resources}

Si la configuration ne trouve pas `slangc`, définissez `CYVITRYX_SLANG_DIR`, `SLANG_DIR` ou l’option `--slang-dir` de l’assistant. Vérifiez les chemins installés des shaders et la correspondance des structures CPU/GPU. Les tests GPU demandent aussi un périphérique et un pilote compatibles Vulkan 1.3.

Pour le texte, associez un atlas de police toujours vivant et transférez sa texture dans le moteur. Vérifiez couverture de glyphes, taille de police, largeur de retour à la ligne et DPI. L’atlas de repli couvre du texte ASCII de démonstration, pas tous les caractères traduits.

## La disposition reste ancienne ou les entrées ratent un panneau {#updates}

Utilisez les fonctions de modification des widgets si possible. Après une modification directe d’un nœud, marquez l’état concerné et actualisez l’UI. Gardez dimensions d’affichage et coordonnées du pointeur dans le même espace logique. Pour les panneaux 3D, comparez résolutions logiques, centimètres, origines caméra et réglages avant/arrière des chemins de sélection et de rendu.

## Les images allouent encore de la mémoire {#allocations}

Stabilisez d’abord la charge et réservez la capacité de la liste de dessin. Cherchez créations de widgets, agrandissements de pools, changements de chaînes, rappels applicatifs et modifications de texte ou d’atlas. Une propriété de régime établi concerne une charge bornée et des capacités préparées, pas toutes les opérations réalisées pendant une image.

Pour signaler un problème, joignez une petite reproduction, les versions des paquets, les options actives et le message d’erreur pertinent. Retirez les identifiants locaux et les données personnelles sans rapport des journaux partagés.
