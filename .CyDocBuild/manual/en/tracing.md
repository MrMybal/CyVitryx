---
id: tracing
title: Trace CyVitryx with CyInsightLib
description: Capture UI timings, draw counters and document diagnostics in an application-owned session.
section: Integration
parent: rendering
order: 85
revision: 1
previous: rendering
next: api
---

## Enable instrumentation {#enable}

Configure `CYVITRYX_TRACE=ON`, or use the build helper:

```sh
python scripts/build.py --trace
```

On Windows, the `windows-x64-trace` CMake preset also selects this mode. Trace collection is independent of optimization; this preset builds Release. With tracing OFF, instrumentation arguments are not evaluated, no CyInsightLib runtime is linked and CyInsightLib is not retrieved.

With tracing ON, CyVitryx first reuses an existing `CyInsightLib::CyInsightLib` target, then looks for an installed CyInsightLib 0.1.0 package. Otherwise it fetches revision `fc67532b4e4d4a848820e537b594ccb003ef3895` from the private GitHub repository, building one shared runtime. Use your normal Git credentials. Set `CYVITRYX_TRACE_FETCH=OFF` to require a provided target or installed package. The standard `FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB` override accepts a local checkout.

## Let the application own the session {#session}

CyVitryx records events but does not create sessions, mark application frames or open capture files. The application links the same runtime and controls collection. After creating `UiContext ui` and `UiDrawList drawList`, a host can use:

```cpp
#include <CyInsightLib/CyInsight.hpp>

cyi::Session session;
cyi::Config config;
config.file = "ui.cytrace";
config.background_thread = false;
std::string error;
const bool tracing = session.Start(config, error);
CYI_THREAD_NAME("Main");
for (std::uint64_t frame = 0; frame < 120; ++frame) {
    CYI_FRAME_BEGIN(frame);
    ui.update(1.0f / 60.0f);
    ui.buildDrawList(drawList);
    CYI_FRAME_END();
    if (tracing) session.Pump();
}
if (tracing) {
    const auto snapshot = session.Read();
    // Display or inspect snapshot outside the measured UI work.
}
session.Stop();
```

Report `error` when starting collection fails and continue application work. An empty `config.file` selects live-only collection. The default configuration instead uses background collection; explicit `Pump()` is needed when `background_thread=false`. `Read()` may allocate and belongs in host control/UI code, outside the measured operations.

Finish producer scopes, join worker threads and stop the session before unloading modules that own instrumentation metadata. Never manage a session from `DllMain` or a DLL static destructor.

## Inspect a capture {#capture}

The `cyvitryx_example_trace` console example runs 120 UI frames and accepts an output filename. From the repository root on Windows:

```sh
build/windows-x64-release-trace/Release/cyvitryx_example_trace.exe build/ui.cytrace
```

Open the resulting `.cytrace` with CyInsights. CPU scopes use the `CyVitryx.` prefix and cover update, layout, drawing, animations, data binding, text, documents, virtualization, drag/drop, focus and world-panel picking. Optional Cyveyl extension callbacks and VulkanRunner work also expose CPU scopes; these are not GPU timestamp measurements.

Counters include `CyVitryx.InputEvents`, `CyVitryx.Widgets` and `CyVitryx.Draw.Primitives`, `Batches`, `ClipRects`, `Materials` and `BackdropPasses`. Input events accumulate during the session; gauges describe the most recently updated context/draw list. Invalid JSON/binary documents emit fixed warning messages without copying the document content. Set appropriate session capacities and inspect dropped-event counts for larger workloads. Captures contain source locations and are excluded from Git.

## Share the runtime across modules {#runtime}

In a parent application that already provides the common runtime, set `CYVITRYX_TRACE=ON` before adding CyVitryx and link the application to that same runtime. Only CyVitryx implementation targets receive its private instrumentation settings; CySokl, CySkalyr, Cyveyl and vendored sources are not instrumented by this integration.

For DLL/plugin applications, resolve one shared runtime file per process. Windows examples copy runtime DLLs next to their executable. The host owns deployment for its own binaries; keep compiler, ABI, C/C++ runtime and Debug/Release variants compatible.

An installed traced CyVitryx package advertises `CyVitryx_TRACE_ENABLED=ON` and resolves the common runtime through its package configuration. Install a compatible CyInsightLib package separately and include its prefix in `CMAKE_PREFIX_PATH`; CyVitryx does not install a private runtime. Normal OFF packages have no CyInsightLib dependency. See the [CyInsightLib integration guide](https://github.com/MrMybal/CyInsightLib/blob/main/docs/Integration.md).
