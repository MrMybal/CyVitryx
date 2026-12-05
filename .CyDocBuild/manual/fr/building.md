---
id: building
title: Compiler et installer la bibliothèque
description: Choisissez les dépendances, les modules optionnels et le préfixe d’installation.
section: Introduction
parent: quickstart
order: 20
sourceRevision: 3
---

## Paquets requis {#requirements}

Utilisez CMake 3.24 ou plus et un compilateur C++20. Les assistants demandent Python 3. Sous Windows, le générateur par défaut est Visual Studio 2022 x64 ; ailleurs, c’est Ninja. Installez d’abord CySokl 0.3.1 et CySkalyr 0.12.0, avec des variantes statiques/partagées identiques.

CMake cherche leurs paquets installés dans les dossiers voisins `build/install`, ou `build/install-linux` sous Linux. Pour une autre organisation, fournissez les préfixes d’installation avec `CMAKE_PREFIX_PATH` ou l’option `--prefix-path` de l’assistant.

```sh
python scripts/build.py --install build/install
```

Cette commande compile le cœur, les programmes de tests CPU et les exemples, puis installe le paquet. Utilisez `python3` sur les systèmes où cette commande désigne Python 3. La compilation normale ne télécharge pas de dépendances C/C++ ; stb_truetype, volk et Vulkan-Headers sont déjà intégrés aux sources. Le suivi optionnel utilise un CyInsightLib installé ; sa récupération pendant la configuration doit être activée explicitement, comme décrit dans le [guide du suivi](doc:tracing).

## Choisir les composants optionnels {#options}

| Option CMake | Défaut | Rôle |
| --- | --- | --- |
| `CYVITRYX_BUILD_TESTS` | OFF | Programmes de régression CPU. |
| `CYVITRYX_BUILD_EXAMPLES` | OFF | Exemples console d’intégration. |
| `CYVITRYX_BUILD_GPU_TESTS` | OFF | Exécuteur Vulkan 1.3 hors écran et régression GPU. |
| `CYVITRYX_BUILD_MEASUREMENTS` | OFF | Programme de mesures des performances. |
| `CYVITRYX_ENABLE_CYVEYL` | OFF | Extension Cyveyl expérimentale (enregistre les dossiers d’inclusion des shaders, n’ajoute encore aucune passe de rendu). |
| `CYVITRYX_SANITIZE_ADDRESS` | OFF | Configuration des outils de détection du compilateur. |
| `CYVITRYX_REQUIRE_VALIDATION_LAYERS` | OFF | Échec des contrôles GPU si la validation Khronos est absente. |
| `CYVITRYX_TRACE` | OFF | Instrumentation de CyVitryx avec le runtime CyInsightLib possédé par l’hôte. |
| `CYVITRYX_TRACE_FETCH` | OFF | Autorisation de récupération du runtime figé si aucune cible n’est fournie/installée. |

L’assistant active les tests et les exemples ; `--no-tests` et `--no-examples` les désactivent. `--gpu` active la voie GPU ; `--cyveyl` active l’intégration Cyveyl installée ; `--asan` active l’outil de détection ; `--trace` active le suivi et `--trace-fetch` autorise la récupération du runtime. Chaque option est transmise explicitement à `ON` ou `OFF` : une option absente d’un lancement ultérieur est désactivée au lieu d’être conservée dans le cache CMake. Chaque combinaison utilise son propre dossier de compilation (par exemple `build/windows-x64-asan` ou `build/windows-x64-release-trace`), le même que celui des préréglages CMake : `cmake --preset windows-x64-asan`, `cmake --build --preset windows-x64-asan`, `ctest --preset windows-x64-asan`. Les préréglages Windows ne sont proposés que sur un hôte Windows ; `portable-release` utilise Ninja ailleurs. Pour Android ARM64, `scripts/build_android.py --help` décrit les paramètres du NDK et des dépendances compilées pour la cible ; le niveau d’API par défaut est 28. La présence de ces sources ne prouve pas la compatibilité avec un appareil.

## Slang et fichiers installés {#installation}

Sélectionnez Slang avec `--slang-dir`, `CYVITRYX_SLANG_DIR`, `SLANG_DIR`, `VULKAN_SDK` ou `PATH`. Le cœur CPU peut être compilé sans `slangc` ; la validation des shaders reste alors désactivée.

Le paquet installé comprend les en-têtes publics, bibliothèques, cibles CMake, shaders, manifeste des sources intégrées et notices de licences. Son manuel se trouve dans `share/CyVitryx/Documentation`. `CyVitryx_SHADERS_DIR` et `CyVitryx_SLANG_INCLUDE_DIRS` exposent les emplacements des shaders et en-têtes installés ; transmettez-les à l’exécution aux composants qui compilent des shaders, comme `CyveylUiExtension::setShaderIncludeDirs()`. Tant que CyVitryx est en 0.x, la version du paquet suit la compatibilité `SameMinorVersion` : demander 0.1 n’accepte pas 0.2. L’exécuteur `VulkanRunner` hors écran est un outil de test de l’arborescence de compilation et n’est pas installé. Consultez le [choix des cibles](doc:api#targets) et les [solutions aux erreurs de configuration](doc:troubleshooting).
