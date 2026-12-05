# CyVitryx integration guide for coding agents

CyVitryx 0.2.0 is a C++20 and Slang UI library. The human manual is `Documentation.html` with routes `#/en/overview` and `#/fr/overview`. All data and runtime files are in the adjacent `DocData` directory. Ship this entire documentation directory together.

Start with `quickstart`, then `widgets`, `materials-animation` and `rendering`. The `api` page identifies public headers and key contracts. The `building` and `troubleshooting` pages describe library configuration. Do not treat the architecture planning document as evidence of implemented functionality.

Use the installed CMake targets `CyVitryx::Core`, `CyVitryx::GpuShaders` or `CyVitryx::CyVitryx`. The base packages are CySokl 0.3.1 and CySkalyr 0.12.0, with matching static/shared flavours. Rendering remains the host's responsibility. The optional Cyveyl extension currently declares graph passes; its execution callbacks do not submit UI drawing or compute dispatches. The separate Vulkan test runner is not a production backend.

For source development, preserve existing work, read applicable repository instructions and inspect the actual public headers. Preserve third-party license notices. Keep the existing project identity and use repository-local commit settings.

Documentation sources and tooling live in `.CyDocBuild/` in the source distribution. They use the pinned CyDoc 0.2.0 archive. Edit the English sources and fully translate the matching French pages, retaining IDs, anchors and parent IDs. Run `npm ci`, `npm run build` and `npm run check` there. These commands write the export. Do not repair generated manifests or bundles by hand. Keep generation instructions, private notes and verification reports outside the human manual.
