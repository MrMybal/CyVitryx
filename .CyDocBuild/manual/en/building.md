---
id: building
title: Build and install the library
description: Select dependencies, optional modules and an installation prefix.
section: Introduction
parent: quickstart
order: 20
revision: 3
---

## Required packages {#requirements}

Use CMake 3.24 or later and a C++20 compiler. The Python helpers require Python 3. On Windows the default generator is Visual Studio 2022 x64; elsewhere it is Ninja. Install CySokl 0.3.1 and CySkalyr 0.12.0 first, with matching static/shared flavours.

CMake looks for their installed packages in sibling `build/install` directories, or `build/install-linux` on Linux. For another layout, provide installation prefixes through `CMAKE_PREFIX_PATH` or the helper's `--prefix-path` option.

```sh
python scripts/build.py --install build/install
```

This builds the core, CPU test programs and examples, then installs the package. Run the helper as `python3` on systems where that is the Python 3 command. Normal builds do not download C/C++ dependencies; stb_truetype, volk and Vulkan-Headers are already vendored. Optional tracing uses an installed CyInsightLib; retrieving it during configuration must be enabled explicitly, as described in the [tracing guide](doc:tracing).

## Select optional components {#options}

| CMake option | Default | Purpose |
| --- | --- | --- |
| `CYVITRYX_BUILD_TESTS` | OFF | CPU regression programs. |
| `CYVITRYX_BUILD_EXAMPLES` | OFF | Console integration examples. |
| `CYVITRYX_BUILD_GPU_TESTS` | OFF | Headless Vulkan 1.3 runner and GPU regression. |
| `CYVITRYX_BUILD_MEASUREMENTS` | OFF | Performance measurement program. |
| `CYVITRYX_ENABLE_CYVEYL` | OFF | Experimental Cyveyl extension (shader include registration; records no render pass yet). |
| `CYVITRYX_SANITIZE_ADDRESS` | OFF | Compiler sanitizer configuration. |
| `CYVITRYX_REQUIRE_VALIDATION_LAYERS` | OFF | Fail GPU checks when Khronos validation is unavailable. |
| `CYVITRYX_TRACE` | OFF | Instrument CyVitryx with the host-owned CyInsightLib runtime. |
| `CYVITRYX_TRACE_FETCH` | OFF | Allow pinned runtime retrieval when tracing has no provided/installed target. |

The helper enables tests and examples unless `--no-tests` or `--no-examples` disables them. `--gpu` enables the GPU path; `--cyveyl` enables the installed Cyveyl integration; `--asan` enables the sanitizer; `--trace` enables tracing and `--trace-fetch` allows the runtime retrieval. Every option is passed explicitly `ON` or `OFF`, so an option left out of a later run is disabled rather than kept from the CMake cache. Each combination uses its own build directory (for example `build/windows-x64-asan` or `build/windows-x64-release-trace`), the same as the CMake presets: `cmake --preset windows-x64-asan`, `cmake --build --preset windows-x64-asan`, `ctest --preset windows-x64-asan`. The Windows presets are only listed on Windows hosts; `portable-release` uses Ninja elsewhere. For Android ARM64, `scripts/build_android.py --help` lists the NDK and cross-compiled dependency parameters; the helper defaults to API 28. Cross-platform source paths do not establish device compatibility.

## Slang and installed files {#installation}

Select Slang with `--slang-dir`, `CYVITRYX_SLANG_DIR`, `SLANG_DIR`, `VULKAN_SDK` or `PATH`. The CPU core can build without `slangc`; shader validation then remains disabled.

The installed package includes public headers, libraries, CMake targets, shaders, the vendored manifest and license notices. Its documentation is under `share/CyVitryx/Documentation`. `CyVitryx_SHADERS_DIR` and `CyVitryx_SLANG_INCLUDE_DIRS` expose installed shader/include locations; pass them at runtime to components that compile shaders, such as `CyveylUiExtension::setShaderIncludeDirs()`. The package version follows `SameMinorVersion` compatibility while CyVitryx is 0.x: requesting 0.1 does not accept 0.2. The headless `VulkanRunner` is a build-tree test tool and is not installed. See [target selection](doc:api#targets) and [configuration remedies](doc:troubleshooting).
