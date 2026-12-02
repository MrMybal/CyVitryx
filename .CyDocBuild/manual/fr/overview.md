---
id: overview
title: CyVitryx
description: Créez des interfaces de jeu avec la bibliothèque UI C++20 et Slang.
section: Introduction
order: 0
sourceRevision: 1
next: quickstart
---

## Choisir un point de départ {#start}

CyVitryx 0.1.0 fournit les widgets, la mise en page et les interactions d’une interface de jeu. Votre application possède la fenêtre, la boucle d’événements, le périphérique graphique et la présentation finale. Utilisez les fonctions de création C++ ou des documents `.cyui` pour décrire menus, HUD et panneaux interactifs dans le monde 3D.

- [Intégrer un premier panneau](doc:quickstart).
- [Configurer la compilation de la bibliothèque](doc:building).
- [Disposer les widgets et lier les données](doc:widgets).
- [Connecter un moteur de rendu](doc:rendering).
- [Retrouver les interfaces publiques](doc:api).

## De l’interface à l’image {#pipeline}

```diagram
{"type":"flow","title":"Image de l’interface","description":"L’hôte fournit les entrées, fait avancer l’UI et affiche la liste de dessin obtenue.","nodes":[{"id":"host","label":"Entrées de l’hôte","x":0,"y":0},{"id":"context","label":"Mise à jour UiContext","x":220,"y":0},{"id":"list","label":"UiDrawList","x":440,"y":0},{"id":"renderer","label":"Rendu de l’hôte","x":660,"y":0}],"edges":[{"from":"host","to":"context"},{"from":"context","to":"list"},{"from":"list","to":"renderer"}]}
```

`CyVitryx::Core` dépend de CySokl et de CySkalyr. Il calcule la mise en page, route les entrées et produit des données de dessin indépendantes de l’API graphique. Les shaders Slang et l’exécuteur de tests Vulkan optionnel sont des composants séparés. L’extension Cyveyl optionnelle déclare actuellement les passes du graphe de rendu ; l’exécution complète des commandes UI dans ces passes reste à implémenter.

## Utiliser ce manuel {#reading}

Ouvrez `Documentation.html` en conservant son dossier `DocData` complet à côté. Utilisez l’arbre de navigation ou le champ de recherche ; Ctrl+K ouvre la recherche. Le sélecteur de langue passe entre les éditions anglaise et française complètes. Les liens conservent des identifiants de pages et de sections stables.

Les exemples de la distribution sont des programmes console d’intégration. Les API d’édition sont prévues pour un éditeur fourni par l’hôte ; aucun éditeur graphique autonome n’est inclus. Consultez les [limites du rendu](doc:rendering#cyveyl) et les [notices de licences](doc:licenses).
