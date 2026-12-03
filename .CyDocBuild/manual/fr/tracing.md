---
id: tracing
title: Suivre CyVitryx avec CyInsightLib
description: Capturez les temps UI, les compteurs de dessin et les diagnostics dans une session possédée par l’application.
section: Intégration
parent: rendering
order: 85
sourceRevision: 1
previous: rendering
next: api
---

## Activer l’instrumentation {#enable}

Configurez `CYVITRYX_TRACE=ON`, ou utilisez l’assistant de compilation :

```sh
python scripts/build.py --trace
```

Sous Windows, le préréglage CMake `windows-x64-trace` sélectionne aussi ce mode. La collecte est indépendante de l’optimisation ; ce préréglage compile en Release. Lorsque le suivi est désactivé, les arguments d’instrumentation ne sont pas évalués, aucun runtime CyInsightLib n’est lié et CyInsightLib n’est pas récupéré.

Avec le suivi actif, CyVitryx réutilise d’abord une cible `CyInsightLib::CyInsightLib` existante, puis cherche un paquet CyInsightLib 0.1.0 installé. Sinon, il récupère la révision `fc67532b4e4d4a848820e537b594ccb003ef3895` depuis le dépôt GitHub privé et compile un runtime partagé. Utilisez vos identifiants Git habituels. Définissez `CYVITRYX_TRACE_FETCH=OFF` pour imposer une cible fournie ou un paquet installé. La surcharge standard `FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB` accepte une copie locale des sources.

## Confier la session à l’application {#session}

CyVitryx enregistre des événements sans créer de session, délimiter les images de l’application ou ouvrir de fichiers de capture. L’application lie le même runtime et pilote la collecte. Après avoir créé `UiContext ui` et `UiDrawList drawList`, l’hôte peut utiliser :

```cpp
#include <CyInsightLib/CyInsight.hpp>

cyi::Session session;
cyi::Config config;
config.file = "ui.cytrace";
config.background_thread = false;
std::string error;
const bool tracing = session.Start(config, error);
CYI_THREAD_NAME("Main");
for (std::uint64_t frame = 0; frame < 120; ++frame) {
    CYI_FRAME_BEGIN(frame);
    ui.update(1.0f / 60.0f);
    ui.buildDrawList(drawList);
    CYI_FRAME_END();
    if (tracing) session.Pump();
}
if (tracing) {
    const auto snapshot = session.Read();
    // Afficher ou examiner snapshot hors du travail UI mesuré.
}
session.Stop();
```

Signalez `error` si le démarrage échoue et poursuivez le travail applicatif. Une chaîne `config.file` vide sélectionne la collecte en direct uniquement. La configuration par défaut utilise plutôt une collecte en arrière-plan ; `Pump()` est nécessaire explicitement lorsque `background_thread=false`. `Read()` peut allouer et doit rester dans le code de contrôle/affichage de l’hôte, hors des opérations mesurées.

Fermez les portées des producteurs, rejoignez les travailleurs et arrêtez la session avant de décharger les modules possédant les métadonnées. Ne gérez jamais une session dans `DllMain` ou un destructeur statique de DLL.

## Examiner une capture {#capture}

L’exemple console `cyvitryx_example_trace` exécute 120 images UI et accepte un nom de fichier de sortie. Depuis la racine du dépôt sous Windows :

```sh
build/windows-x64-release-trace/Release/cyvitryx_example_trace.exe build/ui.cytrace
```

Ouvrez le fichier `.cytrace` obtenu avec CyInsights. Les portées CPU portent le préfixe `CyVitryx.` et couvrent actualisation, disposition, dessin, animations, liaisons de données, texte, documents, virtualisation, glisser-déposer, navigation et sélection des panneaux 3D. Les fonctions de l’extension Cyveyl et le travail VulkanRunner optionnels exposent aussi des portées CPU ; il ne s’agit pas de mesures d’horodatage GPU.

Les compteurs comprennent `CyVitryx.InputEvents`, `CyVitryx.Widgets` et `CyVitryx.Draw.Primitives`, `Batches`, `ClipRects`, `Materials` et `BackdropPasses`. Les événements d’entrée s’accumulent pendant la session ; les jauges décrivent le dernier contexte ou la dernière liste actualisés. Les documents JSON/binaires invalides émettent des avertissements fixes sans copier leur contenu. Adaptez les capacités de session et examinez les événements perdus pour les charges plus importantes. Les captures contiennent des emplacements de sources et sont exclues de Git.

## Partager le runtime entre modules {#runtime}

Dans une application parente fournissant déjà le runtime commun, définissez `CYVITRYX_TRACE=ON` avant d’ajouter CyVitryx et liez l’application à ce même runtime. Seules les cibles d’implémentation de CyVitryx reçoivent ses réglages privés d’instrumentation ; CySokl, CySkalyr, Cyveyl et les sources tierces ne sont pas instrumentés par cette intégration.

Pour une application utilisant DLL ou plugins, résolvez un seul fichier de runtime partagé par processus. Les exemples Windows copient les DLL nécessaires à côté de leur exécutable. L’hôte assure le déploiement de ses propres binaires ; maintenez compilateur, ABI, runtime C/C++ et variantes Debug/Release compatibles.

Un paquet CyVitryx instrumenté installé expose `CyVitryx_TRACE_ENABLED=ON` et résout le runtime commun dans sa configuration de paquet. Installez séparément un paquet CyInsightLib compatible et ajoutez son préfixe à `CMAKE_PREFIX_PATH` ; CyVitryx n’installe pas de runtime privé. Les paquets normaux désactivés ne dépendent pas de CyInsightLib. Consultez le [guide d’intégration CyInsightLib](https://github.com/MrMybal/CyInsightLib/blob/main/docs/Integration.md).
