// CyVitryx Example — TimelineAndSpringAnimationDemo.cpp
// Demonstrates multi-track UiTimeline animating Slang shader uniforms + EventTracks to IUiSoundSink
// alongside CriticallyDampedSpring micro-interactions.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cstdio>

namespace {
struct ConsoleSoundSink final : cyvitryx::IUiSoundSink {
    int played = 0;
    void playUiSound(const cyvitryx::UiSoundEvent& ev) override {
        ++played;
        std::printf("  [Audio -> CyPhonyr] cue='%.*s' vol=%.2f pitch=%.2f\n",
                    static_cast<int>(ev.soundCue.view().size()), ev.soundCue.view().data(), ev.volume, ev.pitch);
    }
};
} // namespace

int main() {
    using namespace cyvitryx;

    ConsoleSoundSink audio;
    UiContext ui;
    ui.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});
    ui.setSoundSink(&audio);

    const WidgetId card = widgets::createPanel(ui.tree(), ui.tree().root(), "HoloCard");
    ui.tree().get(card)->layout.anchor = AnchorProps::center();
    ui.tree().get(card)->layout.width = Length::px(320.0f);
    ui.tree().get(card)->layout.height = Length::px(180.0f);
    ui.tree().get(card)->material = ui.materials().instantiate(ui.materials().dissolveMaskId());
    ui.tree().get(card)->hasCustomMaterial = true;

    UiTimeline tl;
    tl.name = "CardDissolveReveal";
    tl.durationSec = 0.8f;

    TimelineTrack dissolve{card, TimelineProperty::MaterialScalar, Name("dissolveProgress"), {}};
    dissolve.keyframes.push_back(TimelineKeyframe::scalar(0.0f, 1.0f, CubicBezierCurve::easeOutCubic()));
    dissolve.keyframes.push_back(TimelineKeyframe::scalar(0.8f, 0.0f, CubicBezierCurve::linear()));
    tl.tracks.push_back(std::move(dissolve));
    tl.events.push_back({0.4f, Name("RevealPeak"), Name("ui.holo_reveal"), card, 0.9f, 1.0f});

    const TimelineId tlId = ui.timelines().addTimeline(std::move(tl));
    ui.timelines().play(tlId, true);
    ui.springs().setTarget(card, SpringProperty::ScaleX, 0.85f, 1.0f, 20.0f);

    for (int f = 0; f < 60; ++f) {
        ui.update(1.0f / 60.0f);
    }

    std::printf("TimelineAndSpringAnimationDemo: final dissolve=%.3f scaleX=%.3f soundsPlayed=%d\n",
                ui.tree().get(card)->material.getScalar(Name("dissolveProgress")),
                ui.tree().get(card)->transform.scale.x, audio.played);
    return audio.played == 1 ? 0 : 1;
}
