---
id: quickstart
title: Intégrer un premier panneau
description: Liez un paquet installé et produisez une liste de dessin à partir d’une petite interface.
section: Introduction
parent: overview
order: 10
sourceRevision: 1
previous: overview
next: widgets
---

## Préparer le paquet {#package}

Installez CySokl 0.3.1, CySkalyr 0.12.0 et CyVitryx avec des réglages compatibles de compilateur, de bibliothèque d’exécution et de liaison statique/partagée. Ajoutez leurs préfixes d’installation à `CMAKE_PREFIX_PATH`. Le [guide de compilation](doc:building) explique les options de la bibliothèque.

Créez une application avec ce `CMakeLists.txt` et le `main.cpp` ci-dessous :

```cmake
cmake_minimum_required(VERSION 3.24)
project(MyHud LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(CyVitryx 0.2 CONFIG REQUIRED)
add_executable(MyHud main.cpp)
target_link_libraries(MyHud PRIVATE CyVitryx::CyVitryx)
```

## Produire les données de dessin {#first-panel}

```cpp
#include <cyvitryx/CyVitryx.h>
#include <cstdio>

int main() {
    using namespace cyvitryx;
    UiContext ui;
    ui.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});
    const auto panel = widgets::createPanel(ui.tree(), ui.tree().root(), "Hud");
    auto* node = ui.tree().get(panel);
    node->layout.width = Length::px(300.0f);
    node->layout.height = Length::px(120.0f);
    node->material = ui.materials().instantiate(ui.materials().frostedGlassId());
    node->hasCustomMaterial = true;

    UiDrawList drawList;
    drawList.reserve(512);
    ui.update(1.0f / 60.0f);
    ui.buildDrawList(drawList);
    std::printf("Primitives: %zu\n", drawList.primitives.size());
    return drawList.primitives.empty() ? 1 : 0;
}
```

Configurez et compilez avec CMake, puis lancez `MyHud`. Le programme affiche un nombre de primitives supérieur à zéro. Il produit les données de dessin ; ouvrir une fenêtre et afficher ces primitives relève du [moteur de rendu](doc:rendering).

## Poursuivre dans la boucle hôte {#frame-loop}

Conservez `UiContext` et `UiDrawList` entre les images. Transmettez les événements de la plateforme avec `pushInput`, appelez `update(dt)` une seule fois, puis `buildDrawList(drawList)`. `update` fait déjà avancer les animations ; ne les faites pas avancer une seconde fois pour le même intervalle. Actualisez les dimensions d’affichage après un redimensionnement ou un changement de DPI.

Réservez les capacités attendues avant le rendu en régime établi. Conservez les polices référencées et les listes de dessin soumises tant que l’hôte les utilise. Ensuite, [ajoutez des widgets et des liaisons de données](doc:widgets).
