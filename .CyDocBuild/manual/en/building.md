---
id: building
title: Build and install the library
description: Select dependencies, optional modules and an installation prefix.
section: Introduction
parent: quickstart
order: 20
revision: 1
---

## Required packages {#requirements}

Use CMake 3.24 or later and a C++20 compiler. The Python helpers require Python 3. On Windows the default generator is Visual Studio 2022 x64; elsewhere it is Ninja. Install CySokl 0.2 and CySkalyr 0.10 first, with matching static/shared flavours.

CMake looks for their installed packages in sibling `build/install` directories, or `build/install-linux` on Linux. For another layout, provide installation prefixes through `CMAKE_PREFIX_PATH` or the helper's `--prefix-path` option.

```sh
python scripts/build.py --install build/install
```

This builds the core, CPU test programs and examples, then installs the package. Run the helper as `python3` on systems where that is the Python 3 command. The source configure does not download the C/C++ dependencies; stb_truetype, volk and Vulkan-Headers are already vendored.

## Select optional components {#options}

| CMake option | Default | Purpose |
| --- | --- | --- |
| `CYVITRYX_BUILD_TESTS` | OFF | CPU regression programs. |
| `CYVITRYX_BUILD_EXAMPLES` | OFF | Console integration examples. |
| `CYVITRYX_BUILD_GPU_TESTS` | OFF | Headless Vulkan 1.3 runner and GPU regression. |
| `CYVITRYX_BUILD_MEASUREMENTS` | OFF | Performance measurement program. |
| `CYVITRYX_ENABLE_CYVEYL` | OFF | Optional Cyveyl graph integration. |
| `CYVITRYX_SANITIZE_ADDRESS` | OFF | Compiler sanitizer configuration. |
| `CYVITRYX_REQUIRE_VALIDATION_LAYERS` | OFF | Fail GPU checks when Khronos validation is unavailable. |

The helper enables tests and examples unless `--no-tests` disables tests. `--gpu` enables the GPU path; `--cyveyl` enables the installed Cyveyl integration. For Android ARM64, `scripts/build_android.py --help` lists the NDK and cross-compiled dependency parameters; the helper defaults to API 28. Cross-platform source paths do not establish device compatibility.

## Slang and installed files {#installation}

Select Slang with `--slang-dir`, `CYVITRYX_SLANG_DIR`, `SLANG_DIR`, `VULKAN_SDK` or `PATH`. The CPU core can build without `slangc`; shader validation then remains disabled.

The installed package includes public headers, libraries, CMake targets, shaders, the vendored manifest and license notices. Its documentation is under `share/CyVitryx/Documentation`. `CyVitryx_SHADERS_DIR` and `CyVitryx_SLANG_INCLUDE_DIRS` expose installed shader/include locations. See [target selection](doc:api#targets) and [configuration remedies](doc:troubleshooting).
