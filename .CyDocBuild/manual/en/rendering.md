---
id: rendering
title: Rendering and Cyveyl integration
description: Consume batches and understand the boundary between Core, shaders and optional backends.
section: Integration
order: 80
revision: 3
previous: input-world
next: tracing
---

## Consume a draw list {#draw-list}

`UiContext::buildDrawList` fills `UiDrawList` with frame uniforms, primitives, clip rectangles, material uniforms, backdrop descriptions and batches. Clip, material and texture indices are stored per primitive, so a `UiDrawBatch` only splits on a layer change or a backdrop-blur primitive; preserve the layer and batch order supplied by the library.

Each primitive carries its composed world transform (`transform0` = 2×2 matrix, `transform1.zw` = translation; children inherit their ancestors' transforms) and `bounds`, its transformed screen AABB including shadow, outline and anti-aliasing. Use `bounds` for culling and tile binning; for a primitive appended by hand, fill it with `computePrimitiveBounds()`. Clip rectangles form a parent chain so nested rounded clips are all honored. Colors are linear; the reference composite blends in premultiplied linear space and encodes sRGB on output.

The host backend uploads the data, resolves textures and fonts, binds compatible shader resources, executes required backdrop passes and composites the UI into its target. Keep the draw list and referenced resources valid until rendering completes. Clear/rebuild a reused list only when the renderer has finished consuming that frame.

`UiDrawList::reserve` preallocates output buffers; `clear` preserves their capacity. Internal scratch capacity and application updates also affect allocation behavior. New widgets, expanded buffers and strings may allocate even when an unchanged warmed-up frame does not.

## Compile matching shaders {#shaders}

The Slang library includes `UiSdfPrimitives`, `UiMsdfText`, `UiMaterialInterface`, `UiEffectsLib`, `UiBackdropBlur` and `UiComposite`. The CMake helper compiles backdrop downsample/upsample and composition entry points when `slangc` is available. The configured output is SPIR-V 1.6 with scalar layout and row-major matrices. `UiComposite` reads per-tile primitive lists (16×16 pixel tiles built on the CPU by `buildTileBins`, bindings 8 and 9) and up to 8 sampled textures for Image, NineSlice and ViewportEmbed primitives (binding 10). Push-constant layouts `GpuUiCompositePush` and `GpuUiKawasePush` are shared in `GpuUiDraw.h`.

Use the GPU layouts in `cyvitryx/shared/GpuUiDraw.h` and `GpuCommon.h`. Keep CPU and shader versions together. The installed package exposes `CyVitryx_SHADERS_DIR` and `CyVitryx_SLANG_INCLUDE_DIRS`; supply those paths when compiling custom materials.

## Current Cyveyl boundary {#cyveyl}

Enable `CYVITRYX_ENABLE_CYVEYL` to build `CyVitryx::CyveylExtension`. It implements `cyveyl::renderer::IRenderExtension` and registers the shader include paths passed at runtime with `setShaderIncludeDirs()` on the existing Cyveyl device. The extension is experimental.

Submit an overlay with `setOverlayDrawList`, supply a font atlas with `setFontAtlas`, and manage 3D entries with `clearWorldPanels`/`addWorldPanel`. These APIs retain pointers; the caller owns their lifetimes.

**The extension records no render-graph pass.** Overlay, backdrop and world-panel content submitted to it is counted in its `skipped*` statistics, not rendered. Cyveyl pipelines expose only the global bindless set and push constants, so visible composition requires bindless variants of `UiComposite.slang` and `UiBackdropBlur.slang`. The optional `VulkanRunner` executes a separate headless test path; it is not a production renderer automatically attached to your application.
