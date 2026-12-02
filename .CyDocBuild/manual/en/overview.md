---
id: overview
title: CyVitryx
description: Build game interfaces with the C++20 and Slang UI library.
section: Introduction
order: 0
revision: 1
next: quickstart
---

## Choose a starting point {#start}

CyVitryx 0.1.0 provides the widget, layout and interaction layer for a game interface. Your application owns the window, event loop, graphics device and final presentation. Use C++ factories or `.cyui` documents to describe menus, HUDs and interactive world-space panels.

- [Integrate a first panel](doc:quickstart).
- [Configure the library build](doc:building).
- [Arrange widgets and bind data](doc:widgets).
- [Connect a renderer](doc:rendering).
- [Find public interfaces](doc:api).

## From interface to frame {#pipeline}

```diagram
{"type":"flow","title":"Interface frame","description":"The host supplies input, advances the UI and renders the resulting draw list.","nodes":[{"id":"host","label":"Host input","x":0,"y":0},{"id":"context","label":"UiContext update","x":220,"y":0},{"id":"list","label":"UiDrawList","x":440,"y":0},{"id":"renderer","label":"Host renderer","x":660,"y":0}],"edges":[{"from":"host","to":"context"},{"from":"context","to":"list"},{"from":"list","to":"renderer"}]}
```

`CyVitryx::Core` depends on CySokl and CySkalyr. It computes layout, routes input and emits API-independent draw data. Slang shaders and the optional Vulkan test runner are separate components. The optional Cyveyl extension currently declares render-graph passes; full UI dispatch in those callbacks remains to be implemented.

## Use this manual {#reading}

Open `Documentation.html` with its complete `DocData` directory alongside it. Use the navigation tree or search field; Ctrl+K opens search. The language selector switches between complete English and French editions. Links retain stable page and section identifiers.

The examples in the source distribution are console programs demonstrating integration. Editor APIs are intended for an editor supplied by the host; no standalone graphical editor is included. See [rendering boundaries](doc:rendering#cyveyl) and [license notices](doc:licenses).
