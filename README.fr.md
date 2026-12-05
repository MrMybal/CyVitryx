<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel hors ligne</a><br>
      <a href="https://github.com/MrMybal/CyVitryx">Dépôt</a><br>
      <a href="https://github.com/MrMybal/CyVitryx/issues">Problèmes</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>C++20 · Slang</strong><br>
      <sub>UI en jeu · HUD · Panneaux 3D</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de la bibliothèque</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.2.0</strong></a><br><strong>Distribution des sources</strong></p>
      <p><a href="https://github.com/MrMybal/CyVitryx/archive/refs/heads/main.zip">Télécharger les sources</a><br><sub>Compilation avec CMake</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyVitryx</h1>

CyVitryx est une bibliothèque C++20 et Slang destinée aux développeurs de menus de jeu, de HUD et de panneaux 3D interactifs dans Cyngine. Elle associe arbre de widgets retenu, mise en page, styles, animations et liaisons de données, puis produit une `UiDrawList` regroupée en lots pour le moteur de rendu hôte.

> **Distribution des sources · 0.2.0**
>
> Compilez la bibliothèque et les exemples depuis les sources. Consultez les [notes de version et limites actuelles](VERSION.fr.md), notamment le périmètre de l’intégration Cyveyl optionnelle.

## À propos de CyVitryx

Créez une interface en C++ ou chargez un document `.cyui`, fournissez les dimensions d’affichage et les entrées, appelez `UiContext::update()`, puis consommez `UiContext::buildDrawList()` dans votre moteur de rendu. `CyVitryx::Core` utilise CySokl et CySkalyr sans dépendre de Vulkan. Les shaders Slang et un exécuteur Vulkan hors écran optionnel forment une voie GPU séparée.

Les exemples construisent des listes de dessin et exercent les fonctions de la bibliothèque ; ce sont des programmes console. Les API d’édition permettent l’inspection et la modification des documents dans une application hôte ; ce dépôt ne fournit pas d’éditeur visuel exécutable.

## Fonctionnalités

- **Mise en page et widgets :** Flexbox, Grid, ancres de canevas, zones sûres, mise à l’échelle DPI, contrôles, listes/grilles virtualisées et glisser-déposer typé.
- **Texte :** génération d’atlas de polices SDF/MSDF, balisage de texte enrichi et tables de traduction.
- **Matériaux et mouvement :** matériaux Slang, descriptions de flou d’arrière-plan, timelines, ressorts et transitions d’état, avec animation des paramètres des matériaux.
- **Documents :** JSON `.cyui`, codec binaire compact avec vérification XXH64, modèles et API d’édition pour l’hôte.
- **Entrées et panneaux 3D :** routage du pointeur, du clavier et de la manette, navigation spatiale et intersections de rayons avec des panneaux en coordonnées monde ou relatives à la caméra.
- **Diagnostic optionnel :** portées CPU CyInsightLib, compteurs de dessin et avertissements de documents, collectés par la session partagée de l’application hôte.

---

## Installation

La distribution des sources contient la bibliothèque, les exemples et un manuel anglais/français hors ligne. Aucune application CyVitryx précompilée n’est à installer. Windows x64 est l’environnement décrit dans le rapport de validation existant. Les chaînes de compilation Linux/macOS et l’assistant Android ARM64 sont proposés sous forme de sources ; validez-les pour votre cible.

1. Téléchargez l’[archive des sources](https://github.com/MrMybal/CyVitryx/archive/refs/heads/main.zip) ou clonez le dépôt.
2. Fournissez les paquets installés **CySokl 0.3.1** et **CySkalyr 0.12.0**, avec des variantes statiques/partagées identiques.
3. Compilez et installez avec CMake en suivant les instructions ci-dessous.

Pour le manuel, extrayez l’archive complète et ouvrez `Documentation/Documentation.html`. Conservez son dossier `DocData/` à côté. GitHub présente le fichier HTML comme un fichier du dépôt ; sa lecture locale ne demande ni serveur, ni Node.js, ni compte.

## Sources, compilation et bibliothèques nécessaires

### Prérequis

- CMake 3.24+, un compilateur C++20 et Python 3 pour les scripts d’assistance.
- Visual Studio 2022 sous Windows ; Ninja et un compilateur adapté pour l’assistant portable.
- CySokl 0.3.1 et CySkalyr 0.12.0 installés. La compilation cherche dans les dossiers voisins `CySokl/build/install` et `CySkalyr/build/install` (`install-linux` sous Linux).
- Le compilateur Slang `slangc` pour produire le SPIR-V et effectuer la validation GPU. Le cœur CPU peut être compilé sans lui.

```sh
git clone https://github.com/MrMybal/CyVitryx.git
cd CyVitryx
python scripts/build.py --install build/install
```

L’assistant compile les tests CPU et les exemples. Lancez les tests séparément :

```sh
ctest --test-dir build/windows-x64-release -C Release --output-on-failure
```

<details>
<summary>Emplacements personnalisés, modules optionnels et intégration</summary>

Utilisez `--prefix-path` pour les paquets hors de l’arborescence voisine. `--slang-dir` ou `SLANG_DIR` indique où trouver Slang. Sous Linux/macOS, lancez les assistants avec `python3` ; le dossier de compilation par défaut est `build/portable-release`.

```sh
python scripts/build.py --gpu
python scripts/build.py --cyveyl
python scripts/build.py --asan
python scripts/build.py --trace --prefix-path <préfixe-cyinsightlib>
```

L’assistant transmet chaque option `CYVITRYX_*` explicitement à `ON` ou `OFF` : une option omise au lancement suivant est réellement désactivée. Chaque variante a son propre dossier (`build/windows-x64-gpu`, `-cyveyl`, `-asan`, `-release-trace`…), identique à celui des préréglages CMake (`cmake --preset windows-x64-asan`, `ctest --preset windows-x64-asan`).

Les tests GPU demandent un périphérique et un pilote Vulkan 1.3 ainsi que Slang ; `--vk-layer-path` désigne si nécessaire le dossier du manifeste des couches de validation Khronos. Le suivi utilise un CyInsightLib installé (`--prefix-path`) ; ajoutez `--trace-fetch` pour autoriser plutôt le téléchargement du runtime figé. L’option Cyveyl demande son paquet installé. Son extension est expérimentale : elle enregistre les dossiers d’inclusion des shaders CyVitryx (à fournir avec `CyveylUiExtension::setShaderIncludeDirs()`, par exemple depuis `${CyVitryx_SHADERS_DIR}`), mais n’ajoute encore aucune passe au graphe de rendu et ne dessine donc pas l’interface.

Liez un paquet installé à votre application :

```cmake
find_package(CyVitryx 0.2 CONFIG REQUIRED)
add_executable(MyHud main.cpp)
target_link_libraries(MyHud PRIVATE CyVitryx::CyVitryx)
```

Définissez `CMAKE_PREFIX_PATH` avec les préfixes des paquets installés. Consultez le [manuel d’intégration](Documentation/Documentation.html#/fr/quickstart) et les [options CMake](Documentation/Documentation.html#/fr/building).

Le suivi est désactivé par défaut. `--trace` réutilise un runtime CyInsightLib fourni/installé ou récupère la révision d’intégration figée depuis GitHub. Lancez `cyvitryx_example_trace` dans la compilation instrumentée pour écrire une capture `.cytrace` ; consultez la [gestion de session et le déploiement](Documentation/Documentation.html#/fr/tracing). Cette option n’instrumente pas les dépendances.

</details>

---

## Licence

CyVitryx utilise la [licence MIT](LICENSE), copyright © 2026 MrMybal CyberAlien.

| Bibliothèque · sources | Licence · texte | Utilisation / périmètre |
| --- | --- | --- |
| CySokl 0.3.1 | [MIT](third_party/licenses/cysokl.LICENSE.txt) | Paquet de base installé requis ; lié à Core. |
| CySkalyr 0.12.0 | [MIT](third_party/licenses/cyskalyr.LICENSE.txt) | Paquet mathématique installé requis ; lié à Core. |
| [stb_truetype 1.26](https://github.com/nothings/stb) | [MIT OR Unlicense](third_party/licenses/stb.LICENSE.txt) | Sources intégrées ; lecture des polices et génération d’atlas dans Core. |
| [volk](https://github.com/zeux/volk) | [MIT](third_party/licenses/volk.LICENSE.md) | Chargeur Vulkan intégré ; uniquement pour VulkanRunner optionnel. |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | [Apache-2.0 OR MIT](third_party/licenses/vulkan-headers.LICENSE.md) | Déclarations Vulkan intégrées ; uniquement pour VulkanRunner optionnel. |
| Cyveyl | [MIT](third_party/licenses/cyveyl.LICENSE.txt) | Intégration optionnelle au moteur de rendu installé. |
| [CyInsightLib 0.1.1](https://github.com/MrMybal/CyInsightLib) | [MIT](third_party/licenses/cyinsightlib.LICENSE.txt) | Runtime de suivi optionnel partagé avec l’application hôte. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/v0.2.0) | [MIT](Documentation/DocData/assets/licenses/CyDoc.LICENSE.txt) | Génération du manuel et lecteur distribué ; indépendant de l’exécution C++. |

Conservez les notices complètes fournies avec ces composants. Le [manifeste des sources intégrées](third_party/manifest.json) indique les versions et les empreintes SHA-256 des dépendances C/C++ incluses.

## Références et liens

- [Manuel français](Documentation/Documentation.html#/fr/overview) · [English manual](Documentation/Documentation.html#/en/overview)
- [Notes de version](VERSION.fr.md) · [Dépôt des sources](https://github.com/MrMybal/CyVitryx) · [Suivi des problèmes](https://github.com/MrMybal/CyVitryx/issues)
- [Notes d’intégration pour les projets consommateurs](docs/ConsumerHandoff.md)
