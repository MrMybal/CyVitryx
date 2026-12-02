---
id: rendering
title: Rendering and Cyveyl integration
description: Consume batches and understand the boundary between Core, shaders and optional backends.
section: Integration
order: 80
revision: 1
previous: input-world
next: api
---

## Consume a draw list {#draw-list}

`UiContext::buildDrawList` fills `UiDrawList` with frame uniforms, primitives, clip rectangles, material uniforms, backdrop descriptions and batches. `UiDrawBatch` identifies ranges and associated clip, material and texture/font state. Preserve the layer and batching order supplied by the library.

The host backend uploads the data, resolves textures and fonts, binds compatible shader resources, executes required backdrop passes and composites the UI into its target. Keep the draw list and referenced resources valid until rendering completes. Clear/rebuild a reused list only when the renderer has finished consuming that frame.

`UiDrawList::reserve` preallocates output buffers; `clear` preserves their capacity. Internal scratch capacity and application updates also affect allocation behavior. New widgets, expanded buffers and strings may allocate even when an unchanged warmed-up frame does not.

## Compile matching shaders {#shaders}

The Slang library includes `UiSdfPrimitives`, `UiMsdfText`, `UiMaterialInterface`, `UiEffectsLib`, `UiBackdropBlur` and `UiComposite`. The CMake helper compiles backdrop downsample/upsample and composition entry points when `slangc` is available. The configured output is SPIR-V 1.6 with scalar layout and row-major matrices.

Use the GPU layouts in `cyvitryx/shared/GpuUiDraw.h` and `GpuCommon.h`. Keep CPU and shader versions together. The installed package exposes `CyVitryx_SHADERS_DIR` and `CyVitryx_SLANG_INCLUDE_DIRS`; supply those paths when compiling custom materials.

## Current Cyveyl boundary {#cyveyl}

Enable `CYVITRYX_ENABLE_CYVEYL` to build `CyVitryx::CyveylExtension`. It implements `cyveyl::renderer::IRenderExtension`, registers shader include paths and declares passes for `UiOverlay` and `TransparentAndVolumetric` on the existing Cyveyl device.

Submit an overlay with `setOverlayDrawList`, supply a font atlas with `setFontAtlas`, and manage 3D entries with `clearWorldPanels`/`addWorldPanel`. These APIs retain pointers; the caller owns their lifetimes.

**The current execution callbacks do not bind UI pipelines or issue draw/compute dispatches.** Pass declaration and counters do not establish final rendering. Implement that backend work before expecting visible Cyveyl UI composition. The optional `VulkanRunner` executes a separate headless test path; it is not a production renderer automatically attached to your application.
