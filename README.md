# CyVitryx

**Shader-Driven In-Game UI, HUD & Diegetic 3D UI Engine for Cyngine** (C++20 + Slang, MIT License).

Built on **`CySokl`** and **`CySkalyr`**, cleanly separated from editor ImGui (`CyUI`), designed from day one for WYSIWYG authoring (`.cyui`), Slang UI materials, complex animations, zero-allocation steady-state frames, and seamless rendering in **`Cyveyl`**.

## Key Capabilities
- **Slang Shaders at the Core (`CyVitryx::GpuShaders`)**: Analytical SDF primitives (rounded rects, borders, shadows, circles, radial gauges, cubic Bézier), MSDF/SDF text, Dual-Filter Kawase BackdropBlur, and `interface IUiMaterial` (`FrostedGlass`, `Hologram`, `LiquidGauge`, `Glitch`, `DissolveMask`, `ColorblindFilter`, plus custom user `.slang` shaders) with typed uniforms **directly animatable by `UiTimeline` and `StateTransition`**.
- **Complete Layout & Widget Suite**: Flexbox, Grid (`px`/`%`/`fr`/`auto`), Canvas/Anchors, Safe Area, High-DPI snapping, `Panel`, `ScrollView`, **`VirtualList` / `VirtualGrid` (10,000+ items in O(1))**, `Text`/`RichText` (`[color]`/`[b]`/`[i]`/`[icon]`/`[wave]`/`[shake]`) + i18n, `Image`/`NineSlice`, `VectorShape`, `Button`, `Toggle`, `Slider`, `ProgressBar`/`RadialGauge`, `TextInput`+IME, `Dropdown`, `TabView`, `Modal`/`Tooltip`, **`DragAndDrop`**, and `ViewportWidget`.
- **WYSIWYG & Declarative**: Strict Git-friendly `.cyui` JSON + XXH64-verified compact binary codec + `IUiDocCodec` (ready for `CyKive`), Styles/Themes, Templates/Prefabs with slots & overrides, reactive MVVM (`Observable<T>`, `DataContext`), and `EditorApi` (Z-order hit-test, property inspection/editing, layout gizmos, live Hot-Reload).
- **Complex Animations**: Multi-track `UiTimeline` (cubic Bézier curves + `EventTrack` → `IUiSoundSink`), `CriticallyDampedSpring`, and `StateTransitionController`.
- **Universal Navigation & Diegetic 3D UI**: 4-direction gamepad `SpatialFocus` + animated Focus Ring, `IPromptProvider` (ready for `CyPylor`), and LWC `WorldSpacePanel` (`Ray3f`/`DRay` → local UV).
- **Zero Vulkan in `CyVitryx::Core`**: Emits a batched, API-agnostic `UiDrawList` with **0 heap allocations per frame** in steady state.

## Quick Build & Validation
```bash
python scripts/validate.py
python scripts/validate.py --gpu --slang-dir <SLANG_ROOT> --vk-layer-path <VVL_DIR>
python scripts/validate.py --cyveyl --slang-dir <SLANG_ROOT>
```

See [docs/ConsumerHandoff.md](docs/ConsumerHandoff.md) and [docs/Validation.md](docs/Validation.md) for integration contracts and benchmark results.

## License
MIT License — Copyright © 2026 MrMybal CyberAlien.
