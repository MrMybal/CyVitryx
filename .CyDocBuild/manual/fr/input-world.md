---
id: input-world
title: Entrées et panneaux dans le monde
description: Routez les événements de l’hôte et convertissez un rayon 3D en coordonnées logiques d’interface.
section: Intégration
order: 70
sourceRevision: 1
previous: documents
next: rendering
---

## Router les entrées {#input}

Convertissez les événements de la plateforme en `UiInputEvent` et transmettez-les à `UiContext::pushInput`. Les coordonnées du pointeur doivent utiliser le même espace logique que la mise en page. Transmettez depuis l’hôte les informations du clavier, du texte, de l’IME et de la manette, puis faites avancer l’UI une fois par image.

Branchez `UiContextCallbacks` par `setCallbacks` pour clics, changements de valeurs, bascules et modifications de texte. Utilisez `SpatialFocusManager` pour la navigation directionnelle et `IPromptProvider` pour résoudre les indications d’action. Un fournisseur par défaut est disponible ; votre fournisseur propre à la plateforme peut ajouter les correspondances voulues sans imposer de dépendance à CyPylor.

Activez les états interactif et sélectionnable sur les contrôles concernés. Pour le glisser-déposer typé, configurez les rappels de `DragDropManager` afin d’accepter les charges utiles compatibles et d’actualiser le modèle après un dépôt réussi. Les cellules virtualisées recyclées doivent toujours porter l’identité de l’objet courant.

## Placer un panneau dans le monde {#world}

`WorldSpacePanelDesc` associe pose dans le monde, taille physique, résolution logique, côtés interactifs et distance d’interaction. Les dimensions physiques et positions du monde utilisent les centimètres. La convention du panneau est +X avant/normale, +Y droite/+U et +Z haut/−V, dans un repère main gauche. L’UV `(0,0)` correspond au coin supérieur gauche.

Utilisez `raycastWorld` pour un rayon monde en double précision. Utilisez `raycastCameraRelative` avec l’origine de la caméra pour un rayon flottant près d’une origine mobile. Un `WorldUiRayHit` réussi contient UV, coordonnées logiques en pixels, distance et informations géométriques.

Convertissez un impact valide avec `WorldSpacePanel::makePointerEvent`, puis transmettez l’événement au contexte UI du panneau. Utilisez la même résolution logique dans la description du panneau et les dimensions UI ; sinon sélection et affichage ne coïncident pas.

## Aligner sélection et rendu {#alignment}

`cameraRelativeModelMatrix` fournit la transformation destinée au moteur de rendu, et `uvToWorldPoint` ramène un point de la surface vers le monde. Gardez origines caméra, unités et poses cohérentes entre sélection et affichage. La prise en charge des rayons n’affiche pas à elle seule un panneau 3D ; connectez un [moteur de rendu](doc:rendering).
