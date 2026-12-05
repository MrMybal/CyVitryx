---
id: licenses
title: Licences et distribution
description: Conservez la licence de l’application et les notices de chaque composant choisi.
section: Référence
order: 110
sourceRevision: 2
previous: troubleshooting
next:
---

## CyVitryx {#library}

CyVitryx est sous [licence MIT](assets/licenses/CyVitryx.LICENSE.txt), copyright © 2026 MrMybal CyberAlien. Conservez l’avis de copyright et l’autorisation avec les copies ou parties substantielles du logiciel.

## Notices des composants {#components}

| Composant | Conditions | Périmètre |
| --- | --- | --- |
| CySokl 0.3.1 | [MIT](assets/licenses/cysokl.LICENSE.txt) | Bibliothèque de base installée requise par Core. |
| CySkalyr 0.12.0 | [MIT](assets/licenses/cyskalyr.LICENSE.txt) | Bibliothèque mathématique installée requise par Core. |
| stb_truetype 1.26 | [MIT OR Unlicense](assets/licenses/stb.LICENSE.txt) | Analyse des polices et génération d’atlas intégrées aux sources. |
| volk, vulkan-sdk-1.4.350.0 | [MIT](assets/licenses/volk.LICENSE.md) | Chargeur intégré pour VulkanRunner optionnel. |
| Vulkan-Headers, vulkan-sdk-1.4.350.0 | [Apache-2.0 OR MIT](assets/licenses/vulkan-headers.LICENSE.md) | Déclarations intégrées pour VulkanRunner optionnel. |
| Cyveyl | [MIT](assets/licenses/cyveyl.LICENSE.txt) | Intégration optionnelle au moteur de rendu installé. |
| CyInsightLib 0.1.1 | [MIT](assets/licenses/cyinsightlib.LICENSE.txt) | Runtime de suivi optionnel partagé avec l’application hôte. |
| CyDoc 0.2.0 | [MIT](assets/licenses/CyDoc.LICENSE.txt) | Générateur du manuel et lecteur distribué. |

Le fichier `third_party/manifest.json` de la distribution des sources identifie les fichiers C/C++ intégrés et leurs empreintes. Ce tableau est un index ; conservez les conditions complètes et les autres notices fournies pour la compilation retenue. L’outillage documentaire est distinct de l’exécution C++.

## Distribuer le manuel {#manual}

Conservez `Documentation.html`, `DocAI.md` et le dossier `DocData` complet ensemble. Le manuel humain fonctionne depuis les fichiers locaux sans demander la chaîne de génération. L’installation CMake copie ce dossier dans `share/CyVitryx/Documentation` lorsque le manuel généré est présent.

Si vous distribuez des polices, textures, sons ou autres ressources applicatives, conservez également leurs autorisations et notices propres. Ces ressources sont choisies par votre application ; les référencer dans l’UI ne les place pas sous la licence de CyVitryx.
