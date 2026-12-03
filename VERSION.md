# CyVitryx 0.1.0

[Français](VERSION.fr.md) · [README](README.md)

## Distribution

CyVitryx is distributed as a C++20 and Slang source library. This version number identifies the CMake package and public headers. It does not designate a standalone editor or a prebuilt application.

## Included functionality

- Retained widgets, layout, styles, text, animations, data binding and input routing.
- `.cyui` JSON and compact binary document codecs, templates and editor integration APIs.
- Batched draw-list generation, Slang UI shaders, world-space panel picking and an optional Vulkan test runner.
- An English/French offline manual generated with **CyDoc 0.2.0**.
- Optional CyInsightLib instrumentation for CPU scopes, UI counters and document diagnostics, controlled by an application-owned session.

## Requirements

CMake 3.24+, C++20, CySokl 0.2 and CySkalyr 0.10 with matching static/shared flavours. Shader compilation uses Slang. GPU tests require Vulkan 1.3. The optional Cyveyl integration requires its installed package.

## Current limitations

- The host supplies the rendering backend and platform event loop.
- The Cyveyl extension is experimental: it registers shader include paths passed at runtime and records no render-graph pass. Cyveyl UI composition requires bindless shader variants and remains to be implemented.
- Examples are console integration programs. Editor APIs do not include a standalone WYSIWYG editor executable.
- Zero-allocation steady-state operation depends on preallocated capacities and workload; creating widgets, growing buffers or changing string data can allocate.
- Windows x64 is the environment described by the existing validation report. Other platform helpers and source paths require validation on their target platforms.

## Known issues

This distribution does not publish an issue-by-issue bug list. Consult the [issue tracker](https://github.com/MrMybal/CyVitryx/issues) and include a minimal reproduction, configuration and relevant logs when reporting a problem. The limitations above describe current functionality rather than verified bug tickets.
