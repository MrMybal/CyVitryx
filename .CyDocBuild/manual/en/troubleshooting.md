---
id: troubleshooting
title: Troubleshooting integration
description: Resolve missing packages, invisible output, text issues and frame allocations.
section: Introduction
parent: quickstart
order: 100
revision: 1
previous: api
next: licenses
---

## CMake cannot find a dependency {#packages}

Check that CySokl and CySkalyr are installed packages, not just source directories. Point `CMAKE_PREFIX_PATH` at installation prefixes or set their `CySokl_DIR`/`CySkalyr_DIR` package directories. Use versions compatible with 0.2 and 0.10 respectively. If CMake reports a flavour mismatch, rebuild both dependencies with the same static/shared configuration. Configure into a fresh build directory after changing toolchain or architecture.

## The program runs but no UI is visible {#invisible}

First check whether `UiDrawList::primitives` is empty. If it is, inspect widget sizes, visibility, parent attachment and dirty state; call `update` before constructing draw data. If it contains primitives, inspect your renderer's uploads, resource bindings, output target and composition passes.

The examples are console programs. The current Cyveyl extension declares passes but does not execute UI rendering dispatches. Running either does not open a graphical interface automatically. See [the rendering contract](doc:rendering#cyveyl).

## Shaders or text are missing {#resources}

If configuration cannot find `slangc`, set `CYVITRYX_SLANG_DIR`, `SLANG_DIR` or the helper's `--slang-dir`. Confirm that the installed shader paths exist and that CPU/GPU layouts match. GPU tests also need a Vulkan 1.3-capable device and driver.

For text, attach a live font atlas and upload its texture in the backend. Check glyph coverage, font size, wrapping width and DPI. The fallback atlas covers ASCII demonstration text, not every translated character.

## Layout stays stale or input misses a panel {#updates}

Use the widget mutation helpers where possible. After directly modifying a node, mark the appropriate dirty state and update the UI. Keep display metrics and pointer coordinates in the same logical space. For world panels, compare logical resolutions, centimeters, camera origins and front/back settings on both picking and drawing paths.

## Frames still allocate memory {#allocations}

Warm up the workload and reserve draw-list capacity. Check for widget creation, growing pools, string changes, application callbacks and changing text/atlas resources. A steady-state property applies to a bounded workload and prepared capacities, not every operation performed during a frame.

When reporting a problem, include a small reproduction, package versions, enabled options and the relevant error message. Remove local credentials and unrelated personal data from shared logs.
