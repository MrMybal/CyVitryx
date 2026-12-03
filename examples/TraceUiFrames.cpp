// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "debug/Trace.h"
#include <cyvitryx/CyVitryx.h>

#if CYVITRYX_TRACE_ENABLED
#include <CyInsightLib/CyInsight.hpp>
#endif

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
#if CYVITRYX_TRACE_ENABLED
    cyi::Session session;
    cyi::Config config;
    config.file = argc > 1 ? argv[1] : "cyvitryx.cytrace";
    config.background_thread = false;
    config.events_per_thread = 4096;
    std::string error;
    const bool tracing = session.Start(config, error);
    if (!tracing)
        std::fprintf(stderr, "CyInsightLib: %s\n", error.c_str());
    CYI_THREAD_NAME("CyVitryx example");
#endif

    cyvitryx::UiContext ui;
    ui.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});
    const auto panel = cyvitryx::widgets::createPanel(ui.tree(), ui.tree().root(), "Hud");
    auto* node = ui.tree().get(panel);
    node->layout.width = cyvitryx::Length::px(320.0f);
    node->layout.height = cyvitryx::Length::px(120.0f);
    node->material = ui.materials().instantiate(ui.materials().frostedGlassId());
    node->hasCustomMaterial = true;
    cyvitryx::UiDrawList drawList;
    drawList.reserve(512);

    for (cyvitryx::u64 frame = 0; frame < 120; ++frame) {
#if CYVITRYX_TRACE_ENABLED
        CYI_FRAME_BEGIN(frame);
#endif
        {
            CYV_TRACE_SCOPE("CyVitryx.Example.frame");
            ui.update(1.0f / 60.0f);
            ui.buildDrawList(drawList);
        }
#if CYVITRYX_TRACE_ENABLED
        CYI_FRAME_END();
        if (tracing)
            session.Pump();
#endif
    }

#if CYVITRYX_TRACE_ENABLED
    if (tracing) {
        const auto snapshot = session.Read();
        std::printf("CyInsightLib: %llu events, %llu dropped, capture: %s\n",
                    static_cast<unsigned long long>(snapshot.events), static_cast<unsigned long long>(snapshot.dropped),
                    config.file.c_str());
    }
    session.Stop();
    if (!tracing)
        return EXIT_FAILURE;
#else
    std::puts("CyVitryx example: tracing disabled (configure CYVITRYX_TRACE=ON to capture)");
#endif
    return drawList.primitives.empty() ? EXIT_FAILURE : EXIT_SUCCESS;
}
