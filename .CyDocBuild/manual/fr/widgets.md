---
id: widgets
title: Widgets, disposition et données
description: Disposez les contrôles retenus et liez leurs propriétés aux valeurs de l’application.
section: Développement
order: 30
sourceRevision: 1
previous: quickstart
next: text
---

## Construire un arbre retenu {#tree}

Conservez un `WidgetTree` dans le contexte UI. Créez les enfants avec les fonctions de `widgets/Containers.h` et `widgets/Controls.h`, en passant explicitement leur parent. Utilisez les identifiants `WidgetId` pour retrouver les nœuds avec `tree.get(id)` ; vérifiez le pointeur si le widget a pu être détruit. Ne conservez pas de pointeurs de nœuds pendant des opérations susceptibles d’agrandir ou de réorganiser l’arbre.

`destroyWidget` supprime un sous-arbre. `reparent` déplace un enfant existant et refuse les cycles. `setIdKey` et `findByIdKey` relient les noms stables des documents aux identifiants d’exécution. Après une modification directe de propriété, marquez le nœud concerné comme modifié pour actualiser la mise en page, les styles et les ancêtres.

## Choisir les règles de disposition {#layout}

Utilisez Flexbox pour les lignes et colonnes, Grid pour les pistes, et les ancres de canevas pour le placement explicite. `Length::px`, les longueurs en pourcentage/fraction/automatiques, les espacements intérieurs, marges et intervalles déterminent la géométrie. Configurez les dimensions logiques, les DPI et les zones sûres avant de mettre à jour l’UI.

Pour un inventaire défilant, utilisez `VirtualListController` ou `VirtualGridController`. Leur fonction de liaison repeuple les widgets visibles du pool ; elle doit remplacer les données de l’élément courant sans supposer qu’une cellule représente toujours le même indice. Conservez les identités des objets dans votre modèle et actualisez le contrôleur quand la plage visible change.

## Lier une valeur {#binding}

À partir d’un `UiContext ui` existant, ce code crée une barre de progression liée à une clé de données :

```cpp
const auto bar = cyvitryx::widgets::createProgressBar(
    ui.tree(), ui.tree().root(), 0.0f, "Shield");
ui.tree().get(bar)->layout.width = cyvitryx::Length::px(240.0f);
ui.tree().get(bar)->layout.height = cyvitryx::Length::px(24.0f);
ui.dataContext().bind({bar, "ship.shield",
    cyvitryx::WidgetBindTarget::NumericValue, "", ""});
ui.dataContext().setFloat("ship.shield", 0.72);
ui.update(1.0f / 60.0f);
```

`DataContext` peut cibler texte, valeurs numériques, état coché, visibilité, opacité, couleurs et paramètres nommés des matériaux. `Observable<T>` fournit des abonnements aux valeurs de l’application ; désabonnez les écouteurs quand leurs propriétaires disparaissent. Retirez les liaisons d’un widget avec `unbindWidget` lorsque vous retirez cette interface.

Pour les contrôles, préférez les fonctions de modification telles que `setText`, `setProgress` et `setSliderValue`. Branchez les rappels d’interaction avec `UiContext::setCallbacks`. Consultez le [texte](doc:text), les [matériaux](doc:materials-animation) et le [routage des entrées](doc:input-world).
