// CyVitryx - src/anim/Timeline.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/anim/Timeline.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
#include <cyskalyr/extra/Curves.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace cyvitryx {

f32 CubicBezierCurve::evaluate(f32 x) const noexcept {
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    if (x1 == y1 && x2 == y2) return x; // linear fast path

    // Solve Bx(u) = x for u in [0, 1] via Newton-Raphson with safe bisection fallback.
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    f32 u = x;
    for (int iter = 0; iter < 8; ++iter) {
        const f32 bx = cyskalyr::bezierCubic(0.0f, x1, x2, 1.0f, u);
        const f32 err = bx - x;
        if (cyskalyr::abs(err) < 1e-6f) {
            break;
        }
        if (err < 0.0f) {
            lo = u;
        } else {
            hi = u;
        }
        const f32 dbx = cyskalyr::bezierCubicDerivative(0.0f, x1, x2, 1.0f, u);
        if (cyskalyr::abs(dbx) > 1e-5f) {
            const f32 next = u - err / dbx;
            u = (next > lo && next < hi) ? next : 0.5f * (lo + hi);
        } else {
            u = 0.5f * (lo + hi);
        }
    }
    return cyskalyr::bezierCubic(0.0f, y1, y2, 1.0f, u);
}

Vec4 TimelineTrack::sample(f32 timeSec) const noexcept {
    if (keyframes.empty()) {
        return {0.0f, 0.0f, 0.0f, 0.0f};
    }
    if (keyframes.size() == 1 || timeSec <= keyframes.front().timeSec) {
        return keyframes.front().value;
    }
    if (timeSec >= keyframes.back().timeSec) {
        return keyframes.back().value;
    }

    // Binary search for segment [k0, k1]
    usize lo = 0;
    usize hi = keyframes.size() - 1;
    while (lo + 1 < hi) {
        const usize mid = lo + (hi - lo) / 2;
        if (keyframes[mid].timeSec <= timeSec) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    const TimelineKeyframe& k0 = keyframes[lo];
    const TimelineKeyframe& k1 = keyframes[lo + 1];
    const f32 span = k1.timeSec - k0.timeSec;
    if (!(span > 1e-6f)) {
        return k1.value;
    }
    const f32 rawT = cyskalyr::saturate((timeSec - k0.timeSec) / span);
    const f32 easedT = k0.curve.evaluate(rawT);
    return k0.value + (k1.value - k0.value) * easedT;
}

namespace {

[[nodiscard]] bool isFinite(f32 v) noexcept { return std::isfinite(v); }

[[nodiscard]] bool hasValidDuration(const UiTimeline& tl) noexcept {
    return tl.durationSec > 0.0f && isFinite(tl.durationSec);
}

// Where playback starts: 0, or durationSec when the timeline plays backwards (playbackSpeed < 0).
[[nodiscard]] f32 startTimeOf(const UiTimeline& tl) noexcept {
    return (tl.playbackSpeed < 0.0f && hasValidDuration(tl)) ? tl.durationSec : 0.0f;
}

// NaN timestamps would break the strict weak ordering required by the sort.
template <typename T>
void sanitizeTimes(std::vector<T>& items) noexcept {
    for (T& item : items) {
        if (std::isnan(item.timeSec)) {
            item.timeSec = 0.0f; // +/-inf is ordered and kept as is
        }
    }
}

// Stable insertion sort by timeSec: no temporary buffer (std::stable_sort cannot allocate over-aligned Vec4
// keyframes on MSVC), linear on the already-sorted / nearly-sorted data timelines usually hold.
template <typename T>
void stableSortByTime(std::vector<T>& items) noexcept {
    for (usize i = 1; i < items.size(); ++i) {
        if (!(items[i].timeSec < items[i - 1].timeSec)) {
            continue;
        }
        T moving = std::move(items[i]);
        usize j = i;
        while (j > 0 && moving.timeSec < items[j - 1].timeSec) {
            items[j] = std::move(items[j - 1]);
            --j;
        }
        items[j] = std::move(moving);
    }
}

} // namespace

void UiTimeline::sortKeyframesAndEvents() {
    for (auto& track : tracks) {
        sanitizeTimes(track.keyframes);
        stableSortByTime(track.keyframes);
    }
    sanitizeTimes(events);
    stableSortByTime(events);
    needsSort = false;
}

TimelineId UiTimelinePlayer::addTimeline(UiTimeline timeline) {
    timeline.sortKeyframesAndEvents();
    // A fresh backwards timeline left at t = 0 would sit at its END and stop on the first tick.
    if (timeline.currentTime == 0.0f && !timeline.reverseDir) {
        timeline.currentTime = startTimeOf(timeline);
    }
    return timelines_.emplace(std::move(timeline));
}

bool UiTimelinePlayer::removeTimeline(TimelineId id) noexcept { return timelines_.erase(id); }

UiTimeline* UiTimelinePlayer::get(TimelineId id) noexcept {
    UiTimeline* tl = timelines_.find(id);
    if (tl) {
        tl->needsSort = true; // caller may edit keyframes / events through this pointer
    }
    return tl;
}

const UiTimeline* UiTimelinePlayer::get(TimelineId id) const noexcept { return timelines_.find(id); }

void UiTimelinePlayer::markModified(TimelineId id) noexcept {
    if (UiTimeline* tl = timelines_.find(id)) {
        tl->sortKeyframesAndEvents();
    }
}

void UiTimelinePlayer::play(TimelineId id, bool resetToStart) noexcept {
    if (UiTimeline* tl = timelines_.find(id)) {
        if (resetToStart) {
            tl->reverseDir = false;
            tl->currentTime = startTimeOf(*tl);
        }
        tl->playing = true;
    }
}

void UiTimelinePlayer::pause(TimelineId id) noexcept {
    if (UiTimeline* tl = timelines_.find(id)) {
        tl->playing = false;
    }
}

void UiTimelinePlayer::stop(TimelineId id) noexcept {
    if (UiTimeline* tl = timelines_.find(id)) {
        tl->playing = false;
        tl->currentTime = startTimeOf(*tl); // durationSec for a backwards timeline, like play(id, true)
        tl->reverseDir = false;
    }
}

void UiTimelinePlayer::seek(TimelineId id, f32 timeSec, WidgetTree& tree) noexcept {
    if (UiTimeline* tl = timelines_.find(id)) {
        if (tl->needsSort) {
            tl->sortKeyframesAndEvents();
        }
        const f32 maxTime = hasValidDuration(*tl) ? tl->durationSec : 0.0f;
        tl->currentTime = (timeSec == timeSec) ? cyskalyr::clamp(timeSec, 0.0f, maxTime) : 0.0f;
        for (const auto& track : tl->tracks) {
            applyTrack(track, tl->currentTime, tree);
        }
    }
}

usize UiTimelinePlayer::activeTimelineCount() const noexcept {
    usize n = 0;
    for (const auto& tl : timelines_) {
        if (tl.playing) ++n;
    }
    return n;
}

void UiTimelinePlayer::applyTrack(const TimelineTrack& track, f32 timeSec, WidgetTree& tree) const noexcept {
    WidgetNode* node = tree.get(track.target);
    if (!node) return;
    const Vec4 v = track.sample(timeSec);
    switch (track.property) {
    case TimelineProperty::TranslateX:
        node->transform.translation.x = v.x;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::TranslateY:
        node->transform.translation.y = v.x;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::ScaleX:
        node->transform.scale.x = v.x;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::ScaleY:
        node->transform.scale.y = v.x;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::RotationRad:
        node->transform.rotationRad = v.x;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::Opacity:
        node->inlineStyle.setOpacity(cyskalyr::saturate(v.x));
        node->resolvedStyle.opacity = cyskalyr::saturate(v.x);
        node->computedOpacity = cyskalyr::saturate(v.x);
        tree.markDirty(track.target, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::BackgroundColor:
        node->inlineStyle.setBackground(Color(v));
        node->resolvedStyle.backgroundColor = Color(v);
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::BorderColor:
        node->inlineStyle.setBorder(node->resolvedStyle.borderWidth, Color(v));
        node->resolvedStyle.borderColor = Color(v);
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::TextColor:
        node->inlineStyle.setTextColor(Color(v));
        node->resolvedStyle.textColor = Color(v);
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::MaterialScalar:
        node->material.setScalar(track.materialParam, v.x);
        node->hasCustomMaterial = true;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::MaterialColor:
        node->material.setVec4(track.materialParam, v);
        node->hasCustomMaterial = true;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    case TimelineProperty::WidgetValue:
        node->payload.value = v.x;
        tree.markDirty(track.target, WidgetDirtyFlags::Visual);
        break;
    }
}

void UiTimelinePlayer::queueEventsInRange(const UiTimeline& tl, f32 fromTime, f32 toTime, bool forward,
                                          bool includeFrom) {
    for (const auto& ev : tl.events) {
        const bool crossed = forward ? (ev.timeSec > fromTime && ev.timeSec <= toTime)
                                     : (ev.timeSec < fromTime && ev.timeSec >= toTime);
        if (crossed || (includeFrom && ev.timeSec == fromTime)) {
            pendingEvents_.push_back(ev);
        }
    }
}

// Advances `tl` by `distance` timeline seconds (>= 0) in its current playback direction. Returns the time at
// which tracks must be sampled.
f32 UiTimelinePlayer::advance(UiTimeline& tl, f32 distance) {
    const bool speedNegative = tl.playbackSpeed < 0.0f;
    if (!hasValidDuration(tl)) {
        // Degenerate timeline: apply its end state immediately and stop.
        for (const auto& ev : tl.events) {
            if (ev.timeSec <= 0.0f) {
                pendingEvents_.push_back(ev);
            }
        }
        tl.currentTime = 0.0f;
        tl.reverseDir = false;
        tl.playing = false;
        return speedNegative ? std::numeric_limits<f32>::lowest() : std::numeric_limits<f32>::max();
    }
    const f32 duration = tl.durationSec;
    f32 t = (tl.currentTime == tl.currentTime) ? cyskalyr::clamp(tl.currentTime, 0.0f, duration) : 0.0f;
    if (!(distance > 0.0f) || !isFinite(distance)) {
        tl.currentTime = t;
        return t;
    }

    // Large steps on cyclic timelines: drop whole cycles (fmod) so that at most kMaxEventCyclesPerTick
    // cycles of events are dispatched.
    if (tl.looping) {
        const f32 period = tl.pingPong ? (2.0f * duration) : duration;
        if (distance > period) {
            distance = period + std::fmod(distance - period, period);
        }
    }

    const f32 origin = speedNegative ? duration : 0.0f;
    bool includeFrom = (t == origin) && !tl.reverseDir;
    for (u32 segment = 0; segment < 16u && distance > 0.0f && tl.playing; ++segment) {
        const bool towardsEnd = (!speedNegative) != tl.reverseDir; // moving towards durationSec?
        const f32 boundary = towardsEnd ? duration : 0.0f;
        const f32 room = towardsEnd ? (duration - t) : t;
        if (distance < room) {
            const f32 next = towardsEnd ? (t + distance) : (t - distance);
            queueEventsInRange(tl, t, next, towardsEnd, includeFrom);
            t = next;
            break;
        }
        queueEventsInRange(tl, t, boundary, towardsEnd, includeFrom);
        distance -= room;
        t = boundary;
        includeFrom = false;

        if (!tl.reverseDir) {
            // Reached the far end (in the playback-speed direction).
            if (tl.pingPong) {
                tl.reverseDir = true;
            } else if (tl.looping) {
                t = origin;
                includeFrom = true; // a new cycle starts: events at the origin fire again
            } else {
                tl.playing = false;
            }
        } else {
            // Came back to the origin after a pingPong bounce.
            if (tl.looping) {
                tl.reverseDir = false;
            } else {
                tl.playing = false;
            }
        }
    }
    tl.currentTime = t;
    return t;
}

void UiTimelinePlayer::flushPendingEvents() noexcept {
    // Index-based: callbacks may add / remove timelines (nested ticks are rejected by `ticking_`).
    for (usize i = 0; i < pendingEvents_.size(); ++i) {
        const TimelineEvent ev = pendingEvents_[i];
        if (soundSink_ && !ev.soundCue.empty()) {
            UiSoundEvent sev{};
            sev.soundCue = ev.soundCue;
            sev.sourceWidget = ev.sourceWidget;
            sev.volume = ev.volume;
            sev.pitch = ev.pitch;
            soundSink_->playUiSound(sev);
        }
        if (eventCb_) {
            eventCb_(ev, eventUser_);
        }
    }
    pendingEvents_.clear();
}

void UiTimelinePlayer::tick(f32 dt, WidgetTree& tree) noexcept {
    CYV_TRACE_SCOPE("CyVitryx.UiTimelinePlayer.tick");
    if (ticking_ || !(dt > 0.0f) || !isFinite(dt)) return;
    ticking_ = true;
    for (UiTimeline& tl : timelines_) {
        if (!tl.playing) continue;
        if (tl.needsSort) {
            tl.sortKeyframesAndEvents();
        }
        const f32 speed = isFinite(tl.playbackSpeed) ? cyskalyr::abs(tl.playbackSpeed) : 0.0f;
        const f32 sampleTime = advance(tl, dt * speed);
        for (const auto& track : tl.tracks) {
            applyTrack(track, sampleTime, tree);
        }
    }
    flushPendingEvents();
    ticking_ = false;
}

void UiTimelinePlayer::finishAll(WidgetTree& tree) noexcept {
    CYV_TRACE_SCOPE("CyVitryx.UiTimelinePlayer.finishAll");
    if (ticking_) return;
    ticking_ = true;
    for (UiTimeline& tl : timelines_) {
        if (!tl.playing) continue;
        if (tl.needsSort) {
            tl.sortKeyframesAndEvents();
        }
        if (tl.looping && hasValidDuration(tl)) {
            continue; // endless animation: frozen in place while reduced motion is active
        }
        if (!(tl.playbackSpeed != 0.0f) || !isFinite(tl.playbackSpeed)) {
            continue; // effectively paused
        }
        // A non-looping timeline reaches its end within one round trip (2 x duration).
        const f32 distance = hasValidDuration(tl) ? (2.0f * tl.durationSec + 1.0f) : 0.0f;
        const f32 sampleTime = advance(tl, distance);
        for (const auto& track : tl.tracks) {
            applyTrack(track, sampleTime, tree);
        }
    }
    flushPendingEvents();
    ticking_ = false;
}

} // namespace cyvitryx
