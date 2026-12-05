# CyVitryx Consumer Handoff Guide

Contract offered by **CyVitryx 0.2.0** (MIT — Copyright © 2026 MrMybal CyberAlien) to downstream **Cyngine** modules: **`Cyveyl`**, **`CyngineCore`**, **`CyngineEditor`**, **`CyPylor`**, and **`CyPhonyr`**.

Start with the complete [English manual](../Documentation/Documentation.html#/en/overview) or [French manual](../Documentation/Documentation.html#/fr/overview). The generated manual is installed under `share/CyVitryx/Documentation`. This document records integration contracts; the Cyveyl execution boundary below describes the current implementation.

---

## 1. Installed Package Layout (`build/install`)

```text
<prefix>/
├── include/cyvitryx/              # Public C++20 headers (ZERO Vulkan / OS headers in Core)
│   ├── CyVitryx.h                 # Umbrella header
│   ├── core/                      # Types.h, Version.h
│   ├── shared/                    # Dual-language C++20 <-> Slang 16B-aligned structs (GpuUiDraw.h)
│   ├── style/                     # Style.h (StyleSheet/Theme), UiMaterial.h (IUiMaterial uniforms)
│   ├── layout/                    # LayoutTypes.h, LayoutEngine.h (Flexbox/Grid/Canvas/SafeArea/DPI)
│   ├── text/                      # FontAtlas.h (SDF/MSDF via stb_truetype), RichText.h, Localization.h
│   ├── anim/                      # Timeline.h, SpringAnimator.h, StateTransition.h
│   ├── binding/                   # DataBinding.h (Observable<T>, DataContext MVVM)
│   ├── widgets/                   # Widget.h, Containers.h, Virtualized.h, Controls.h, DragAndDrop.h
│   ├── input/                     # UiInput.h, SpatialFocus.h, PromptProvider.h, SoundSink.h
│   ├── document/                  # UiDocument.h (.cyui JSON/Binary + IUiDocCodec), Templates.h, EditorApi.h
│   ├── render/                    # DrawListBuilder.h (batched API-agnostic UiDrawList)
│   ├── world/                     # WorldSpaceUi.h (LWC 3D diegetic panels + Ray3f -> UV)
│   ├── runtime/                   # UiContext.h (unified runtime facade)
│   └── integration/               # CyveylUiExtension.h (only linked when CYVITRYX_ENABLE_CYVEYL=ON)
├── lib/
│   ├── CyVitryxCore.lib           # Static library (zero Vulkan dependency)
│   └── cmake/CyVitryx/            # CyVitryxConfig.cmake, CyVitryxTargets.cmake, SlangShaders.cmake
└── share/CyVitryx/
    ├── shaders/cyvitryx/          # Complete Slang UI shader library (CyVitryx_SHADERS_DIR)
    ├── licenses/                  # Third-party notices (stb_truetype, volk, Vulkan-Headers)
    ├── manifest.json              # Vendored SHA-256 manifest
    ├── LICENSE
    └── VERSION.md
```

### Exported CMake Targets & Variables
| Target / Variable | Role |
| --- | --- |
| `CyVitryx::Core` | Pure C++20 retained UI engine (links `CySokl::CySokl`, `CySkalyr::CySkalyr`, `Threads::Threads`). Zero Vulkan. |
| `CyVitryx::GpuShaders` | Slang shader library (`CyVitryxShared`, `UiMaterialInterface`, `UiSdfPrimitives`, `UiMsdfText`, `UiBackdropBlur`, `UiEffectsLib`, `UiComposite`) + compile definitions `CYVITRYX_SHADERS_DIR` & `CYVITRYX_SHARED_INCLUDE_DIR`. |
| `CyVitryx::CyVitryx` | Umbrella target (`Core` + `GpuShaders`). |
| `CyVitryx::CyveylExtension` | Experimental opt-in (`CYVITRYX_ENABLE_CYVEYL=ON`, OFF by default). Implements `cyveyl::renderer::IRenderExtension`; registers shader include dirs passed at runtime via `setShaderIncludeDirs()` and records no render pass yet. |
| `CyVitryx_SHADERS_DIR` | Installed path to `shaders/` for Slang `-I` include discovery. |
| `CyVitryx_SLANG_INCLUDE_DIRS` | Both `${CyVitryx_SHADERS_DIR}` and `${CyVitryx_INCLUDE_DIR}` for dual-language `#include "cyvitryx/shared/GpuUiDraw.h"`. |

### Minimal Consumer `CMakeLists.txt`
```cmake
find_package(CyVitryx 0.2 CONFIG REQUIRED) # finds CySokl 0.3.1 & CySkalyr 0.12.0 automatically

add_executable(MyGameHud main.cpp)
target_link_libraries(MyGameHud PRIVATE CyVitryx::CyVitryx)
```
Configure with:
```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH="<CyVitryx_INSTALL_PREFIX>;<CySkalyr_INSTALL_PREFIX>;<CySokl_INSTALL_PREFIX>"
```

---

## 2. Contract for **Cyveyl** (Rendering & Slang Shaders)

- **Zero second `VkDevice`**: Link `CyVitryx::CyveylExtension` (built with `-DCYVITRYX_ENABLE_CYVEYL=ON`) and register `cyvitryx::integration::CyveylUiExtension` on `cyveyl::renderer::Renderer::registerExtension(...)`.
- **RenderGraph injection stages**:
  - `RenderStage::TransparentAndVolumetric`: declares HDR color/depth dependencies and computes camera-relative panel matrices. It does not currently bind a pipeline or draw the panels.
  - `RenderStage::UiOverlay`: declares backdrop and overlay passes using `FrameBlackboard::ldrOutputTarget`. Its execution callbacks do not currently issue `UiBackdropBlur` or `UiComposite` compute dispatches.
- **Execution boundary**: the extension is experimental. It registers the shader include paths given to `setShaderIncludeDirs()` (feed it `CyVitryx_SHADERS_DIR` / `CyVitryx_SLANG_INCLUDE_DIRS` from the package) and records **no** render-graph pass: UI composition in Cyveyl needs bindless variants of `UiComposite.slang` / `UiBackdropBlur.slang`. The headless VulkanRunner is a build-tree test tool, not installed or exported.
- **Shared Slang modules**: Pass `${CyVitryx_SLANG_INCLUDE_DIRS}` to `ShaderSystem::addDefaultIncludeDir(...)` so game/VFX UI shaders can `import UiMaterialInterface;` and implement `interface IUiMaterial`.
- **Pinned 16B GPU ABI** (`include/cyvitryx/shared/GpuUiDraw.h`): `GpuUiFrameUniforms` (64B), `GpuUiClipRect` (32B), `GpuUiMaterialUniforms` (160B), `GpuUiPrimitive` (192B), `GpuUiBackdropPassDesc` (32B).

---

## 3. Contract for **CyngineCore** (Runtime Loop, MVVM, LWC & Serialization)

- **Zero-allocation steady-state frame loop**:
  ```cpp
  cyvitryx::UiContext ui;
  cyvitryx::UiDrawList drawList;
  drawList.reserve(2048, 64, 256, 256);

  // After warming up a bounded workload and reserving sufficient capacity:
  ui.update(dt);            // tickAnimations + reactive MVVM + style cascade + incremental layout
  ui.buildDrawList(drawList);
  ```
- **Data Binding (MVVM)**: Feed gameplay state into `ui.dataContext().setFloat/setInt/setString/setBool/setColor(...)` or `Observable<T>`. Bindings can directly drive text formatting (`"HP: {}%"`), progress bars, visibility, colors, and **Slang shader uniforms** (`WidgetBindTarget::MaterialScalar` / `MaterialColor`).
- **Diegetic 3D UI (LWC)**: `WorldSpacePanel` stores a `cyskalyr::WorldRigidTransform` (`f64` world translation in cm, `f32` `Quat`, left-handed +X forward / +Y right / +Z up). Call `panel.raycastWorld(worldRay, hit)` or `panel.raycastCameraRelative(ray, camOrigin, hit)` and forward `WorldSpacePanel::makePointerEvent(hit, ...)` directly into `ui.pushInput(...)`.
- **Future `CyKive` Integration**: Implement `cyvitryx::IUiDocCodec` to plug binary/chunked asset serialization into `.cyui` documents alongside the built-in `JsonUiDocCodec` and `BinaryUiDocCodec` (XXH64-verified).

---

## 4. Contract for **CyngineEditor** (WYSIWYG Authoring & Live Hot-Reload)

These are host-facing editing APIs. This repository does not ship a standalone visual editor executable.

- **Declarative `.cyui` round-trip**: `captureDocument(tree, root, &materials)` and `instantiateDocument(doc, tree, parent, &materials)` preserve hierarchy, layout props, inline styles, Slang material bindings + animated uniform defaults, i18n keys, and content payloads with zero opaque imperative state.
- **WYSIWYG Viewport & Inspector (`EditorApi`)**:
  - `editor.hitTest(tree, mousePos)` / `hitTestAll(...)`: exact front-to-back Z-order picking respecting `UiLayer`, `zOrder`, tree paint order, and `clipChildren`.
  - `editor.inspectProperties(tree, id)` & `editor.setProperty(tree, id, name, value)`: uniform introspection/editing including live Slang shader parameters (`"material.<paramName>"`).
  - `editor.computeLayoutGizmo(tree, id)`: returns border box, content box, margin box, parent content box, anchor endpoints, and pivot for editor overlay gizmos.
  - `editor.hotReload(tree, parent, editedDoc, selectedWidget, &materials)`: rebuilds the live UI tree and automatically restores editor selection via `idKey`.
- **Templates / Prefabs**: Register reusable blueprints with named slots (`UiTemplateRegistry`) and instantiate with per-instance `idKey` prefixes, slot content injection, and property overrides.

---

## 5. Contract for **CyPylor** (Input Routing & Device-Aware Prompts)

- **Input Ingestion**: Map `CyPylor` pointer, keyboard, IME text commit, touch, and gamepad events into `cyvitryx::UiInputEvent` and call `ui.pushInput(ev)`.
- **Spatial Focus**: `SpatialFocusManager` handles 4-direction D-Pad / left-stick navigation across irregular layouts, explicit neighbor overrides, modal focus scopes, and a spring-animated Focus Ring.
- **Button Prompt Resolution**: Implement `cyvitryx::IPromptProvider` backed by `CyPylor::PromptResolver` and attach via `ui.setPromptProvider(&myResolver)`. `ui.resolvePrompt(Name("ui.accept"), glyph)` automatically tracks `ui.activeInputDevice()` (`KeyboardMouse`, `GamepadXbox`, `GamepadPlayStation`, `GamepadSwitch`, `Touch`).

---

## 6. Contract for **CyPhonyr** (UI Audio Feedback & Timeline EventTracks)

- Implement `cyvitryx::IUiSoundSink`:
  ```cpp
  class CyPhonyrUiSoundSink final : public cyvitryx::IUiSoundSink {
  public:
      void playUiSound(const cyvitryx::UiSoundEvent& ev) override {
          // Route ev.soundCue (e.g. "ui.hover", "ui.click", "ui.focus", or Timeline cue),
          // ev.volume, ev.pitch, and ev.screenPosition into CyPhonyr's 2D/spatial UI bus.
      }
  };
  ```
- Register once via `ui.setSoundSink(&soundSink)`. Automatically receives interaction cues (`ui.hover`, `ui.click`, `ui.focus`, `ui.cancel`) and frame-accurate `UiTimeline` `EventTrack` triggers.

---

## 7. Build and Runtime Constraints
- Normal C++ builds use installed/vendored dependencies. Optional `CYVITRYX_TRACE=ON` may fetch pinned CyInsightLib when the host has not provided a target or installed package. The host owns its session and runtime deployment; see the [tracing guide](../Documentation/Documentation.html#/en/tracing). Documentation generation has a separate Node.js toolchain.
- Zero Vulkan headers exposed by `CyVitryx::Core` or `CyVitryx::CyVitryx`.
- Strict IEEE floating-point (`/fp:precise`, `-fno-fast-math -ffp-contract=off`), matching `CySkalyr` determinism.
- **0 heap allocations per frame** applies to the prepared steady-state workloads in the measurement program. Widget creation, buffer growth and string updates can allocate.
