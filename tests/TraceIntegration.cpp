// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "debug/Trace.h"
#include <cyvitryx/CyVitryx.h>

#include <cstdio>
#include <cstdlib>

#if CYVITRYX_TRACE_ENABLED
#include <CyInsightLib/Trace.hpp>
#include <algorithm>
#include <unordered_map>

namespace {
struct CaptureVisitor final : cyi::TraceVisitor {
    std::unordered_map<std::uint64_t, std::string> sites;
    std::vector<cyi::TraceEvent> events;
    void Site(const cyi::SiteInfo& site) override { sites.emplace(site.id, site.name); }
    void Event(const cyi::TraceEvent& event) override { events.push_back(event); }
};
} // namespace
#endif

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "Trace integration: %s\n", message);
            ++failures;
        }
    };

    cyvitryx::UiContext ui;
    ui.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});
    const auto panel = cyvitryx::widgets::createPanel(ui.tree(), ui.tree().root(), "Panel");
    auto* node = ui.tree().get(panel);
    node->layout.width = cyvitryx::Length::px(300.0f);
    node->layout.height = cyvitryx::Length::px(120.0f);
    node->material = ui.materials().instantiate(ui.materials().frostedGlassId());
    node->hasCustomMaterial = true;
    cyvitryx::UiDrawList drawList;
    drawList.reserve(512);
    cyvitryx::JsonUiDocCodec codec;
    cyvitryx::UiDocument document;

#if CYVITRYX_TRACE_ENABLED
    cyi::Session session;
    cyi::Config config;
    config.file = "cyvitryx-trace-integration.cytrace";
    config.background_thread = false;
    config.events_per_thread = 4096;
    config.history_frames = 8;
    std::string error;
    if (!session.Start(config, error)) {
        std::fprintf(stderr, "Trace session: %s\n", error.c_str());
        return EXIT_FAILURE;
    }
    CYI_THREAD_NAME("Integration owner");
#else
    int sideEffects = 0;
    CYV_TRACE_SCOPE((++sideEffects, "disabled"));
    CYV_TRACE_COUNTER_ADD(unavailableCounter, ++sideEffects);
    CYV_TRACE_COUNTER_SET(unavailableCounter, ++sideEffects);
    CYV_TRACE_LOG(Warning, "disabled", (++sideEffects, "not evaluated"));
    check(sideEffects == 0, "disabled instrumentation evaluated arguments");
#endif

    for (cyvitryx::u64 frame = 0; frame < 4; ++frame) {
#if CYVITRYX_TRACE_ENABLED
        CYI_FRAME_BEGIN(frame);
#endif
        {
            CYV_TRACE_SCOPE("Host.Update");
            cyvitryx::UiInputEvent input{};
            input.kind = cyvitryx::UiInputEventKind::PointerMove;
            input.position = {1.0f, 1.0f};
            (void)ui.pushInput(input);
            ui.update(1.0f / 60.0f);
            ui.buildDrawList(drawList);
            if (frame == 0)
                check(!codec.decodeFromString("{", document).ok(), "invalid JSON accepted");
        }
#if CYVITRYX_TRACE_ENABLED
        CYI_FRAME_END();
        session.Pump();
#endif
    }
    check(!drawList.primitives.empty(), "instrumentation changed draw output");

#if CYVITRYX_TRACE_ENABLED
    const auto snapshot = session.Read();
    check(snapshot.error.empty(), "live collector error");
    check(snapshot.dropped == 0 && snapshot.oversized == 0 && snapshot.live_dropped == 0, "events were lost");
    check(snapshot.frames.size() == 4, "library changed application frame ownership");
    for (const auto& frame : snapshot.frames)
        check(frame.complete, "incomplete application frame");
    const auto inputValue = std::find_if(snapshot.values.begin(), snapshot.values.end(),
                                         [](const auto& value) { return value.name == "CyVitryx.InputEvents"; });
    check(inputValue != snapshot.values.end(), "missing input counter");
    if (inputValue != snapshot.values.end())
        check(inputValue->value.AsSigned() == 4, "incorrect input counter");
    const auto primitiveValue = std::find_if(snapshot.values.begin(), snapshot.values.end(), [](const auto& value) {
        return value.name == "CyVitryx.Draw.Primitives";
    });
    check(primitiveValue != snapshot.values.end(), "missing draw primitive counter");
    if (primitiveValue != snapshot.values.end())
        check(primitiveValue->value.AsSigned() == static_cast<std::int64_t>(drawList.primitives.size()),
              "incorrect primitive counter");
    session.Stop();

    CaptureVisitor capture;
    cyi::TraceSummary summary;
    check(cyi::ReadTrace(config.file, capture, summary, error, false), "capture could not be read");
    check(summary.complete && summary.dropped == 0, "incomplete capture");
    const auto hasScope = [&](const char* name) {
        return std::any_of(capture.events.begin(), capture.events.end(), [&](const auto& event) {
            return event.kind == cyi::Kind::Scope && event.frame == 0 && capture.sites[event.site] == name;
        });
    };
    check(hasScope("CyVitryx.UiContext.update"), "application session did not receive library update");
    check(hasScope("CyVitryx.LayoutEngine.layout"), "missing layout scope");
    check(hasScope("CyVitryx.DrawListBuilder.build"), "missing draw scope");
    check(hasScope("CyVitryx.JsonUiDocCodec.decodeFromString"), "missing document scope");
    const auto host = std::find_if(capture.events.begin(), capture.events.end(), [&](const auto& event) {
        return event.kind == cyi::Kind::Scope && event.frame == 0 && capture.sites[event.site] == "Host.Update";
    });
    check(host != capture.events.end(), "missing host scope");
    if (host != capture.events.end()) {
        const auto child = std::find_if(capture.events.begin(), capture.events.end(), [&](const auto& event) {
            return event.kind == cyi::Kind::Scope && event.frame == 0 &&
                   capture.sites[event.site] == "CyVitryx.UiContext.update";
        });
        if (child != capture.events.end())
            check(child->parent == host->scope, "library scope lost its host parent");
    }
    check(std::any_of(capture.events.begin(), capture.events.end(),
                      [](const auto& event) {
                          return event.kind == cyi::Kind::Log && event.level == cyi::Level::Warning &&
                                 event.text == "Malformed JSON document";
                      }),
          "missing document diagnostic");
#endif
    std::puts(failures == 0 ? "CyVitryx trace integration PASSED" : "CyVitryx trace integration FAILED");
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
