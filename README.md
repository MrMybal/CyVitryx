<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual (offline)</a><br>
      <a href="https://github.com/MrMybal/CyVitryx">Repository</a><br>
      <a href="https://github.com/MrMybal/CyVitryx/issues">Issues</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>C++20 · Slang</strong><br>
      <sub>In-game UI · HUD · World-space panels</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Library license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>0.2.0</strong></a><br><strong>Source distribution</strong></p>
      <p><a href="https://github.com/MrMybal/CyVitryx/archive/refs/heads/main.zip">Download sources</a><br><sub>Build with CMake</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyVitryx</h1>

CyVitryx is a C++20 and Slang library for developers building game menus, HUDs and interactive 3D panels in Cyngine. It combines a retained widget tree, layout, styling, animation and data binding, then produces a batched `UiDrawList` for the host renderer.

> **Source distribution · 0.2.0**
>
> Build the library and examples from source. Read the [version notes and current limitations](VERSION.md), including the current scope of the optional Cyveyl integration.

## About CyVitryx

Create an interface in C++ or load a `.cyui` document, supply display metrics and input, call `UiContext::update()`, then consume `UiContext::buildDrawList()` in your rendering backend. `CyVitryx::Core` uses CySokl and CySkalyr and has no Vulkan dependency. Slang shaders and an optional headless Vulkan runner provide a separate GPU path.

The examples build draw lists and exercise library workflows; they are console programs rather than standalone graphical applications. The editor APIs support inspection and document editing inside a host application; this repository does not ship a visual editor executable.

## Features

- **Layout and widgets:** Flexbox, Grid, canvas anchors, safe areas, DPI scaling, controls, virtual lists/grids and typed drag and drop.
- **Text:** SDF/MSDF font-atlas generation, rich-text markup and localization tables.
- **Materials and motion:** Slang UI materials, backdrop descriptors, timelines, springs and widget state transitions, including animated material parameters.
- **Documents:** JSON `.cyui`, a compact binary codec with XXH64 verification, templates and host editor APIs.
- **Input and 3D panels:** Pointer, keyboard and gamepad routing, spatial focus and camera-relative/world-space panel raycasts.
- **Optional diagnostics:** CyInsightLib CPU scopes, draw counters and document warnings, collected by the host application's shared session.

---

## Installation

The source distribution contains the library, examples and an offline English/French manual. There is no prebuilt CyVitryx application to install. Windows x64 is the environment documented in the existing validation report. Linux/macOS toolchains and an Android ARM64 helper are available as source build paths; validate them for your target.

1. Download the [source ZIP](https://github.com/MrMybal/CyVitryx/archive/refs/heads/main.zip) or clone the repository.
2. Provide installed **CySokl 0.3.1** and **CySkalyr 0.12.0** packages, using matching static/shared flavours.
3. Build and install with CMake using the instructions below.

For the manual, extract the complete source archive and open `Documentation/Documentation.html`. Keep its `DocData/` directory alongside it. GitHub displays the HTML file as repository content; local reading requires no server, Node.js or account.

## Source, build and required libraries

### Requirements

- CMake 3.24+, a C++20 compiler and Python 3 for the helper scripts.
- Visual Studio 2022 on Windows; Ninja and a suitable compiler for the portable helper.
- Installed CySokl 0.3.1 and CySkalyr 0.12.0. The build looks in sibling `CySokl/build/install` and `CySkalyr/build/install` directories (`install-linux` on Linux).
- Slang's `slangc` for SPIR-V compilation and GPU validation. The CPU core can build without it.

```sh
git clone https://github.com/MrMybal/CyVitryx.git
cd CyVitryx
python scripts/build.py --install build/install
```

The helper builds CPU tests and examples. Run the tests separately:

```sh
ctest --test-dir build/windows-x64-release -C Release --output-on-failure
```

<details>
<summary>Custom dependency locations, optional modules and integration</summary>

Use `--prefix-path` for packages outside the sibling layout. Use `--slang-dir` or `SLANG_DIR` to locate Slang. On Linux/macOS, invoke the helpers with `python3`; the default build directory is `build/portable-release`.

```sh
python scripts/build.py --gpu
python scripts/build.py --cyveyl
python scripts/build.py --asan
python scripts/build.py --trace --prefix-path <cyinsightlib-prefix>
```

The helper passes every `CYVITRYX_*` option explicitly `ON` or `OFF`, so a flag omitted on the next run is really disabled. Each flavour gets its own directory (`build/windows-x64-gpu`, `-cyveyl`, `-asan`, `-release-trace`...), matching the CMake presets (`cmake --preset windows-x64-asan`, `ctest --preset windows-x64-asan`).

GPU tests need a Vulkan 1.3 device/driver and Slang; `--vk-layer-path` selects a directory containing the Khronos validation-layer manifest when needed. Tracing uses an installed CyInsightLib (`--prefix-path`); add `--trace-fetch` to allow downloading the pinned runtime instead. The Cyveyl option needs an installed Cyveyl package. Its extension is experimental: it registers the CyVitryx shader include directories (pass them with `CyveylUiExtension::setShaderIncludeDirs()`, for example from `${CyVitryx_SHADERS_DIR}`) but records no render-graph pass yet, so it does not draw the UI.

Link an installed package from your application:

```cmake
find_package(CyVitryx 0.2 CONFIG REQUIRED)
add_executable(MyHud main.cpp)
target_link_libraries(MyHud PRIVATE CyVitryx::CyVitryx)
```

Set `CMAKE_PREFIX_PATH` to the installed package prefixes. See the [integration manual](Documentation/Documentation.html#/en/quickstart) and [CMake options](Documentation/Documentation.html#/en/building).

Tracing is OFF by default. `--trace` reuses a provided/installed CyInsightLib runtime or retrieves the pinned integration revision from GitHub. Run `cyvitryx_example_trace` from the trace build to write a `.cytrace`; see [session ownership and deployment](Documentation/Documentation.html#/en/tracing). Dependencies are not instrumented by this option.

</details>

---

## License

CyVitryx uses the [MIT License](LICENSE), copyright © 2026 MrMybal CyberAlien.

| Library · source | License · terms | Use / scope |
| --- | --- | --- |
| CySokl 0.3.1 | [MIT](third_party/licenses/cysokl.LICENSE.txt) | Required installed foundation package; linked by Core. |
| CySkalyr 0.12.0 | [MIT](third_party/licenses/cyskalyr.LICENSE.txt) | Required installed math package; linked by Core. |
| [stb_truetype 1.26](https://github.com/nothings/stb) | [MIT OR Unlicense](third_party/licenses/stb.LICENSE.txt) | Vendored font parsing and atlas generation in Core. |
| [volk](https://github.com/zeux/volk) | [MIT](third_party/licenses/volk.LICENSE.md) | Vendored Vulkan loader; optional VulkanRunner only. |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | [Apache-2.0 OR MIT](third_party/licenses/vulkan-headers.LICENSE.md) | Vendored Vulkan declarations; optional VulkanRunner only. |
| Cyveyl | [MIT](third_party/licenses/cyveyl.LICENSE.txt) | Optional installed renderer integration. |
| [CyInsightLib 0.1.1](https://github.com/MrMybal/CyInsightLib) | [MIT](third_party/licenses/cyinsightlib.LICENSE.txt) | Optional tracing runtime shared with the host application. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/v0.2.0) | [MIT](Documentation/DocData/assets/licenses/CyDoc.LICENSE.txt) | Documentation generation and bundled reader; independent of the C++ runtime. |

Retain the complete notices supplied with these components. The [vendored-source manifest](third_party/manifest.json) records the source versions and SHA-256 values for the bundled C/C++ dependencies.

## References and links

- [English manual](Documentation/Documentation.html#/en/overview) · [Manuel français](Documentation/Documentation.html#/fr/overview)
- [Version notes](VERSION.md) · [Source repository](https://github.com/MrMybal/CyVitryx) · [Issue tracker](https://github.com/MrMybal/CyVitryx/issues)
- [Consumer integration notes](docs/ConsumerHandoff.md)
