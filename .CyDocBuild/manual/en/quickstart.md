---
id: quickstart
title: Integrate a first panel
description: Link an installed package and generate a draw list from a small interface.
section: Introduction
parent: overview
order: 10
revision: 1
previous: overview
next: widgets
---

## Prepare the package {#package}

Install CySokl 0.3.1, CySkalyr 0.12.0 and CyVitryx with compatible compiler, runtime and static/shared settings. Add their installation prefixes to `CMAKE_PREFIX_PATH`. The [build guide](doc:building) explains the library-side options.

Create an application with this `CMakeLists.txt` and the `main.cpp` below:

```cmake
cmake_minimum_required(VERSION 3.24)
project(MyHud LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(CyVitryx 0.2 CONFIG REQUIRED)
add_executable(MyHud main.cpp)
target_link_libraries(MyHud PRIVATE CyVitryx::CyVitryx)
```

## Generate draw data {#first-panel}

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

Configure and build with CMake, then run `MyHud`. The program prints a nonzero primitive count. It generates draw data; opening a window and displaying those primitives is the [renderer's responsibility](doc:rendering).

## Continue in the host loop {#frame-loop}

Keep `UiContext` and `UiDrawList` alive between frames. Feed platform events through `pushInput`, call `update(dt)` once, then `buildDrawList(drawList)`. `update` already advances animations; do not also tick them for the same elapsed interval. Refresh display metrics after resizing or changing DPI.

Reserve expected capacities before steady-state rendering. Keep referenced fonts and submitted draw lists alive while the host uses them. Next, [add widgets and data bindings](doc:widgets).
