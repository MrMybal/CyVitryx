// CyVitryx - anim/Timeline.h
// Multi-track UiTimeline / Sequencer with cubic Bezier curves on Transform, Color, Opacity,
// and named Slang shader uniforms, plus EventTracks dispatched to IUiSoundSink.
// Zero heap allocations per frame in tick().
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/input/SoundSink.h"
#include "cyvitryx/widgets/Widget.h"

#include <cysokl/containers/SlotMap.h>
#include <string>
#include <vector>

namespace cyvitryx {

// Cubic Bezier timing curve P0=(0,0), P1=(x1,y1), P2=(x2,y2), P3=(1,1) evaluated deterministically via CySkalyr.
struct CubicBezierCurve {
    f32 x1 = 0.25f;
    f32 y1 = 0.10f;
    f32 x2 = 0.25f;
    f32 y2 = 1.00f;

    [[nodiscard]] static constexpr CubicBezierCurve linear() noexcept { return {0.0f, 0.0f, 1.0f, 1.0f}; }
    [[nodiscard]] static constexpr CubicBezierCurve easeInOut() noexcept { return {0.42f, 0.0f, 0.58f, 1.0f}; }
    [[nodiscard]] static constexpr CubicBezierCurve easeOutCubic() noexcept { return {0.33f, 1.0f, 0.68f, 1.0f}; }
    [[nodiscard]] static constexpr CubicBezierCurve easeOutBack() noexcept { return {0.34f, 1.56f, 0.64f, 1.0f}; }

    // Evaluates curve Y for normalized time x in [0, 1] using deterministic Newton-Raphson + bisection.
    [[nodiscard]] f32 evaluate(f32 x) const noexcept;
};

enum class TimelineProperty : u8 {
    TranslateX = 0,
    TranslateY = 1,
    ScaleX = 2,
    ScaleY = 3,
    RotationRad = 4,
    Opacity = 5,
    BackgroundColor = 6,
    BorderColor = 7,
    TextColor = 8,
    MaterialScalar = 9, // Animates UiMaterialInstance::setScalar(materialParam, v.x)
    MaterialColor = 10, // Animates UiMaterialInstance::setVec4(materialParam, v)
    WidgetValue = 11,   // Animates payload.value (ProgressBar / RadialGauge / Slider)
};

struct TimelineKeyframe {
    f32 timeSec = 0.0f;
    Vec4 value{0.0f, 0.0f, 0.0f, 0.0f};
    CubicBezierCurve curve = CubicBezierCurve::easeInOut();

    [[nodiscard]] static constexpr TimelineKeyframe scalar(f32 t, f32 v,
                                                           CubicBezierCurve c = CubicBezierCurve::easeInOut()) noexcept {
        return {t, {v, 0.0f, 0.0f, 0.0f}, c};
    }
    [[nodiscard]] static constexpr TimelineKeyframe color(f32 t, Color col,
                                                          CubicBezierCurve c = CubicBezierCurve::easeInOut()) noexcept {
        return {t, col.toVec4(), c};
    }
};

struct TimelineTrack {
    WidgetId target{};
    TimelineProperty property = TimelineProperty::Opacity;
    Name materialParam{}; // Used when property is MaterialScalar or MaterialColor
    std::vector<TimelineKeyframe> keyframes;

    // Evaluates track at `timeSec` with 0 heap allocations.
    [[nodiscard]] Vec4 sample(f32 timeSec) const noexcept;
};

struct TimelineEvent {
    f32 timeSec = 0.0f;
    Name eventName{};
    Name soundCue{};
    WidgetId sourceWidget{};
    f32 volume = 1.0f;
    f32 pitch = 1.0f;
};

struct UiTimeline {
    std::string name;
    f32 durationSec = 1.0f;
    f32 currentTime = 0.0f;
    f32 playbackSpeed = 1.0f;
    bool looping = false;
    bool pingPong = false;
    bool playing = false;
    bool reverseDir = false;

    std::vector<TimelineTrack> tracks;
    std::vector<TimelineEvent> events;

    void sortKeyframesAndEvents();
};

using TimelineEventCallback = void (*)(const TimelineEvent& ev, void* user);

class UiTimelinePlayer {
public:
    TimelineId addTimeline(UiTimeline timeline);
    bool removeTimeline(TimelineId id) noexcept;
    [[nodiscard]] UiTimeline* get(TimelineId id) noexcept;
    [[nodiscard]] const UiTimeline* get(TimelineId id) const noexcept;

    void play(TimelineId id, bool resetToStart = false) noexcept;
    void pause(TimelineId id) noexcept;
    void stop(TimelineId id) noexcept;
    void seek(TimelineId id, f32 timeSec, WidgetTree& tree) noexcept;

    void setSoundSink(IUiSoundSink* sink) noexcept { soundSink_ = sink; }
    void setEventCallback(TimelineEventCallback cb, void* user) noexcept {
        eventCb_ = cb;
        eventUser_ = user;
    }

    // Advances all playing timelines and applies evaluated tracks directly into `tree`.
    // Zero heap allocations per frame!
    void tick(f32 dt, WidgetTree& tree) noexcept;

    [[nodiscard]] usize activeTimelineCount() const noexcept;

private:
    void applyTrack(const TimelineTrack& track, f32 timeSec, WidgetTree& tree) const noexcept;
    void dispatchEventsInRange(const UiTimeline& tl, f32 prevTime, f32 nextTime, bool forward) const noexcept;

    cysokl::SlotMap<TimelineId, UiTimeline> timelines_;
    IUiSoundSink* soundSink_ = nullptr;
    TimelineEventCallback eventCb_ = nullptr;
    void* eventUser_ = nullptr;
};

} // namespace cyvitryx
