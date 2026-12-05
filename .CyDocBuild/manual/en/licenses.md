---
id: licenses
title: Licenses and distribution
description: Retain the application license and the notices for each selected component.
section: Reference
order: 110
revision: 2
previous: troubleshooting
next:
---

## CyVitryx {#library}

CyVitryx is licensed under the [MIT License](assets/licenses/CyVitryx.LICENSE.txt), copyright © 2026 MrMybal CyberAlien. Keep the copyright and permission notice with copies or substantial portions of the software.

## Component notices {#components}

| Component | Terms | Scope |
| --- | --- | --- |
| CySokl 0.3.1 | [MIT](assets/licenses/cysokl.LICENSE.txt) | Installed foundation library required by Core. |
| CySkalyr 0.12.0 | [MIT](assets/licenses/cyskalyr.LICENSE.txt) | Installed math library required by Core. |
| stb_truetype 1.26 | [MIT OR Unlicense](assets/licenses/stb.LICENSE.txt) | Vendored font parsing and atlas generation. |
| volk, vulkan-sdk-1.4.350.0 | [MIT](assets/licenses/volk.LICENSE.md) | Vendored loader for optional VulkanRunner. |
| Vulkan-Headers, vulkan-sdk-1.4.350.0 | [Apache-2.0 OR MIT](assets/licenses/vulkan-headers.LICENSE.md) | Vendored declarations for optional VulkanRunner. |
| Cyveyl | [MIT](assets/licenses/cyveyl.LICENSE.txt) | Optional installed renderer integration. |
| CyInsightLib 0.1.1 | [MIT](assets/licenses/cyinsightlib.LICENSE.txt) | Optional tracing runtime shared with the host application. |
| CyDoc 0.2.0 | [MIT](assets/licenses/CyDoc.LICENSE.txt) | Manual generator and bundled documentation reader. |

The source distribution's `third_party/manifest.json` identifies the vendored C/C++ source files and their hashes. The table is an index; retain each component's full terms and any additional notices supplied with your selected build. Documentation tooling is separate from the C++ runtime.

## Distribute documentation {#manual}

Keep `Documentation.html`, `DocAI.md` and the complete `DocData` directory together. The human manual works from local files and does not require the generation toolchain. The CMake installation copies this directory under `share/CyVitryx/Documentation` when the generated manual is present.

If you distribute fonts, textures, audio or other application assets, preserve their own permissions and notices as well. Those assets are selected by your application and are not licensed by CyVitryx merely because the UI references them.
