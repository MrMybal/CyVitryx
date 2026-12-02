---
id: text
title: Texte, polices et traduction
description: Fournissez un atlas de police, formatez le texte enrichi et changez la langue de l’interface.
section: Développement
parent: widgets
order: 40
sourceRevision: 1
previous: widgets
next: materials-animation
---

## Fournir un atlas {#atlas}

`FontAtlas` analyse les données TTF/OTF avec stb_truetype intégré aux sources et prépare les glyphes SDF/MSDF. Construisez et conservez l’atlas avant de l’associer par `UiContext::setFontAtlas(&atlas)`. Sa durée de vie doit couvrir les mises à jour et le rendu qui l’utilisent. Le moteur de rendu doit transférer les pixels de l’atlas et associer la texture de police attendue aux primitives des glyphes.

Pour une démonstration minimale sans fichier de police externe :

```cpp
cyvitryx::FontAtlas atlas;
atlas.buildFallbackAsciiAtlas();
ui.setFontAtlas(&atlas);
cyvitryx::widgets::createText(ui.tree(), ui.tree().root(), "OK", 20.0f);
```

Le repli procédural est un atlas ASCII de démonstration. Fournissez la police et la couverture de glyphes prévues pour les interfaces traduites ; il ne remplace ni une police multilingue complète, ni un moteur de composition des écritures complexes.

## Formater le texte {#rich-text}

Utilisez `createText` pour du contenu simple et `createRichText` pour du balisage. Les balises prises en charge comprennent `[color]`, `[b]`, `[i]`, `[icon]`, `[wave]` et `[shake]`. Utilisez `widgets::setText` lors d’un remplacement pour invalider l’état concerné.

```cpp
cyvitryx::widgets::createRichText(ui.tree(), ui.tree().root(),
    "[color=#33E0FF][b]STATUT[/b][/color] [wave]ACTIF[/wave]", 22.0f);
```

Le choix de police, les glyphes disponibles, la largeur de retour à la ligne et les DPI influencent le résultat. Préparez le texte et les ressources des atlas hors de la boucle en régime établi si les allocations sont déterminantes.

## Traduire un écran {#localization}

Placez les traductions dans `LocalizationTable` et utilisez des clés stables sur les documents ou contenus des widgets. Changez la langue active dans la table et actualisez l’UI concernée. Distinguez les clés littérales du texte affiché et fournissez les glyphes de chaque langue proposée.

L’hôte reste responsable de la saisie de texte et des événements IME de la plateforme. Les fonctions `TextInput` modifient les données UTF-8 et l’état du curseur/de la sélection ; consultez le [guide des entrées](doc:input-world#input) avant de brancher les événements du système.
