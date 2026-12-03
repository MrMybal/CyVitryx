---
id: api
title: Public API map
description: Find installed targets, public headers and the main runtime contracts.
section: Reference
kind: api
order: 90
revision: 2
previous: tracing
next: troubleshooting
---

## Select a CMake target {#targets}

| Target | Contract |
| --- | --- |
| `CyVitryx::Core` | Retained UI, text, animation, documents, input and draw-list construction. No Vulkan dependency. |
| `CyVitryx::GpuShaders` | Core plus shader-path integration for the Slang library. |
| `CyVitryx::CyVitryx` | Convenience target combining Core and GpuShaders. |
| `CyVitryx::VulkanRunner` | Headless Vulkan test tool of the build tree, built with GPU tests enabled; not installed or exported. |
| `CyVitryx::CyveylExtension` | Optional Cyveyl render-graph integration, with the current [execution boundary](doc:rendering#cyveyl). |

## Runtime entry points {#runtime}

Include `<cyvitryx/CyVitryx.h>` for the umbrella API, or include individual public headers. The following signatures are selected integration entry points, not a complete compiler-generated index:

```cpp
void UiContext::setDisplayMetrics(const DisplayMetrics& metrics) noexcept;
bool UiContext::pushInput(const UiInputEvent& ev);
void UiContext::update(f32 dt);
void UiContext::buildDrawList(UiDrawList& outList);
void UiContext::setFontAtlas(const FontAtlas* atlas) noexcept;
void UiContext::setSoundSink(IUiSoundSink* sink) noexcept;
```

`dt` is elapsed time in seconds. `pushInput` reports whether the UI consumed an event. `buildDrawList` writes to caller-owned storage. Fonts and sinks remain caller-owned; the context stores their pointers. Configure object lifetimes before using these calls.

## Find an interface {#interfaces}

| Public header under `cyvitryx/` | Main types / purpose |
| --- | --- |
| `runtime/UiContext.h` | `UiContext`, callbacks, display and accessibility settings. |
| `widgets/Widget.h`, `widgets/Controls.h`, `widgets/Containers.h` | `WidgetTree`, node handles and control factories. |
| `widgets/Virtualized.h`, `widgets/DragAndDrop.h` | Virtualized controllers and drag/drop payloads. |
| `layout/LayoutEngine.h` | Retained layout computation. |
| `style/Style.h`, `style/UiMaterial.h` | Themes, styles and material descriptions/instances. |
| `text/FontAtlas.h`, `text/RichText.h`, `text/Localization.h` | Glyph atlas, rich text and translations. |
| `anim/Timeline.h`, `anim/SpringAnimator.h`, `anim/StateTransition.h` | Timeline, spring and state animation. |
| `binding/DataBinding.h` | `Observable<T>`, `DataContext`, `WidgetBinding`. |
| `document/UiDocument.h`, `document/Templates.h`, `document/EditorApi.h` | Codecs, templates and host editor operations. |
| `render/DrawListBuilder.h`, `shared/GpuUiDraw.h` | Draw-list batches and CPU/GPU data layouts. |
| `input/UiInput.h`, `input/SpatialFocus.h` | Events and directional navigation. |
| `world/WorldSpaceUi.h` | Panel poses, ray hits and coordinate conversion. |
| `integration/CyveylUiExtension.h` | Optional integration; requires Cyveyl headers. |

Inspect the installed header matching your library version for complete declarations and return types. Check `Status`/`Result` values on operations that can fail. The [first-panel tutorial](doc:quickstart) shows ownership and call order in a complete program.
