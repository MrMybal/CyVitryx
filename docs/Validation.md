# CyVitryx Validation Report

Validated on **Windows x64 (MSVC 19.40 / VS 2022, `/W4 /permissive- /fp:precise`)** with **NVIDIA GeForce RTX 3090**, **Slang (`slangc` SPIR-V 1.6)**, and **Khronos Vulkan Validation Layers (`VK_LAYER_KHRONOS_validation`)**.

## 1. Automated Test Matrix

| Suite | Scope | Status |
| --- | --- | --- |
| `cyvitryx_contracts` | 16B C++20 ↔ Slang ABI `static_assert`s, CySokl/CySkalyr linkage & strict float env, StyleSheet/Theme cascade, UiMaterial uniform packing + hot-reload, WidgetTree lifecycle & dirty propagation | PASS |
| `cyvitryx_layout_widgets` | Exact Flexbox/Grid/Canvas/Anchors geometry, Safe Area insets, 2.0x High-DPI pixel snapping, clean subtree pruning, `VirtualList` & `VirtualGrid` (10,000 items in O(1)), full Inventory `DragAndDrop`, all controls, minimal `DrawListBuilder` batching | PASS |
| `cyvitryx_text_document` | `FontAtlas` SDF + MSDF (`stb_truetype` real TTF + procedural fallback), `RichText` markup/word-wrap/`[wave]`/`[shake]`/`[icon]`, live i18n locale switching, `Observable<T>` + MVVM `DataContext`, `.cyui` JSON ↔ Binary round-trip + XXH64 integrity check, `Templates` with slots & overrides, `EditorApi` Z-order hit-test / properties / gizmos / Hot-Reload | PASS |
| `cyvitryx_anim_focus` | Exact cubic Bézier solver, `UiTimeline` animating Transform + Color + **Slang shader uniforms** + `EventTrack` → `IUiSoundSink`, `CriticallyDampedSpring` monotonic convergence, `StateTransitionController`, 4-direction gamepad `SpatialFocus` on irregular grid + Focus Ring spring, `IPromptProvider`, LWC 100 km tilted 3D cockpit `WorldSpacePanel` raycast | PASS |
| `cyvitryx_gpu_ui_parity` | Headless Vulkan 1.3 offscreen compute render (`UiBackdropBlur` Kawase Downsample/Upsample + `UiComposite` SDF/MSDF/FrostedGlass/LiquidGauge/Hologram/Colorblind Achromatopsia) on RTX 3090 with **live `VK_LAYER_KHRONOS_validation`** | **PASS (0 VVL errors)** |
| `cyvitryx_measurements` | Performance benchmarks + global `operator new` override proving **0 heap allocations per frame** | **PASS (0 allocs/frame)** |
| `cyvitryx_cyveyl_extension` | Optional `CyVitryx::CyveylExtension` compiled against `Cyveyl 2.0.1` (`RenderStage::UiOverlay` + `TransparentAndVolumetric` RenderGraph pass recording) | PASS |
| Standalone Consumer | `find_package(CyVitryx CONFIG REQUIRED)` against installed `build/install` verifying headers, libraries, and `CyVitryx_SHADERS_DIR` | PASS |

## 2. Measured Performance & Zero-Allocation Proof (`cyvitryx_measurements`)

Measured in Release (`/O2`) on Windows x64:

| Workload | Steady-State Time | Heap Allocations / Frame |
| --- | --- | --- |
| Layout **2,000 widgets** (full dirty pass) | **0.092 ms / frame** | **0** |
| `VirtualList` **10,000 items** (21 pooled widgets) | **0.0005 ms / scroll** | **0** |
| **1,000 animated widgets** (`tickAnimations` + `layout` + `buildDrawList`, 1,000 prims / 1 batch) | **0.076 ms / frame** | **0** |
| Tile binning **1080p** (120 × 68 tiles, 1,000 primitives, 1.64 prims / tile) | **0.048 ms / frame** | **0** |
| Slider drag (**2,000 pointer moves**, `onValueChanged` with a 128-byte capture) | **0.0001 ms / move** | **0** |

## 3. Reproducing Validation

```bash
# CPU + Measurements + Clean Install + Standalone Consumer
python scripts/validate.py --slang-dir <SLANG_ROOT>

# + Headless Vulkan 1.3 GPU Parity with Validation Layers
python scripts/validate.py --gpu --slang-dir <SLANG_ROOT> --vk-layer-path <VVL_DIR>

# + Optional Cyveyl 2.0.1 RenderExtension
python scripts/validate.py --cyveyl --slang-dir <SLANG_ROOT>
```
