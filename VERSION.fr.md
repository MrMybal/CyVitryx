# CyVitryx 0.1.0

[English](VERSION.md) · [README](README.fr.md)

## Distribution

CyVitryx est distribué sous forme de bibliothèque C++20 et Slang en sources. Ce numéro de version désigne le paquet CMake et les en-têtes publics. Il ne désigne ni un éditeur autonome, ni une application précompilée.

## Fonctionnalités incluses

- Widgets retenus, mise en page, styles, texte, animations, liaisons de données et routage des entrées.
- Codecs de documents JSON `.cyui` et binaire compact, modèles et API d’intégration à un éditeur.
- Production de listes de dessin regroupées en lots, shaders Slang, sélection de panneaux 3D et exécuteur de tests Vulkan optionnel.
- Manuel anglais/français hors ligne généré avec **CyDoc 0.2.0**.
- Instrumentation CyInsightLib optionnelle pour les portées CPU, compteurs UI et diagnostics de documents, pilotée par une session possédée par l’application.

## Prérequis

CMake 3.24+, C++20, CySokl 0.2 et CySkalyr 0.10 avec des variantes statiques/partagées identiques. La compilation des shaders utilise Slang. Les tests GPU demandent Vulkan 1.3. L’intégration Cyveyl optionnelle demande son paquet installé.

## Limites actuelles

- L’hôte fournit le moteur de rendu et la boucle d’événements de la plateforme.
- L’extension Cyveyl est expérimentale : elle enregistre les chemins d’inclusion des shaders transmis à l’exécution et n’ajoute aucune passe au graphe de rendu. La composition UI dans Cyveyl demande des variantes bindless des shaders et reste à implémenter.
- Les exemples sont des programmes console d’intégration. Les API d’édition ne comprennent pas d’éditeur WYSIWYG autonome.
- L’absence d’allocation en régime établi dépend des capacités préallouées et de la charge ; créer des widgets, agrandir des tampons ou modifier des chaînes peut allouer.
- Windows x64 est l’environnement décrit dans le rapport de validation existant. Les assistants et sources pour les autres plateformes demandent une validation sur leurs cibles respectives.

## Problèmes connus

Cette distribution ne publie pas de liste détaillée des bogues. Consultez le [suivi des problèmes](https://github.com/MrMybal/CyVitryx/issues) et joignez une reproduction minimale, la configuration et les journaux pertinents à vos signalements. Les limites ci-dessus décrivent les fonctions actuelles, sans constituer des tickets de bogues vérifiés.
