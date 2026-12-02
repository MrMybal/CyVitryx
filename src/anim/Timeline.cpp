// CyVitryx - src/anim/Timeline.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/anim/Timeline.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
#include <cyskalyr/extra/Curves.h>

#include <algorithm>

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

void UiTimeline::sortKeyframesAndEvents() {
    for (auto& track : tracks) {
        std::sort(track.keyframes.begin(), track.keyframes.end(),
                  [](const TimelineKeyframe& a, const TimelineKeyframe& b) { return a.timeSec < b.timeSec; });
    }
    std::sort(events.begin(), events.end(),
              [](const TimelineEvent& a, const TimelineEvent& b) { return a.timeSec < b.timeSec; });
}

TimelineId UiTimelinePlayer::addTimeline(UiTimeline timeline) {
    timeline.sortKeyframesAndEvents();
    return timelines_.emplace(std::move(timeline));
}

bool UiTimelinePlayer::removeTimeline(TimelineId id) noexcept { return timelines_.erase(id); }

UiTimeline* UiTimelinePlayer::get(TimelineId id) noexcept { return timelines_.find(id); }

const UiTimeline* UiTimelinePlayer::get(TimelineId id) const noexcept { return timelines_.find(id); }

void UiTimelinePlayer::play(TimelineId id, bool resetToStart) noexcept {
    if (UiTimeline* tl = timelines_.find(id)) {
        if (resetToStart) {
            tl->currentTime = 0.0f;
            tl->reverseDir = false;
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
        tl->currentTime = 0.0f;
        tl->reverseDir = false;
    }
}

void UiTimelinePlayer::seek(TimelineId id, f32 timeSec, WidgetTree& tree) noexcept {
    if (UiTimeline* tl = timelines_.find(id)) {
        tl->currentTime = cyskalyr::clamp(timeSec, 0.0f, tl->durationSec);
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

void UiTimelinePlayer::dispatchEventsInRange(const UiTimeline& tl, f32 prevTime, f32 nextTime,
                                             bool forward) const noexcept {
    for (const auto& ev : tl.events) {
        const bool crossed =
            forward ? (ev.timeSec > prevTime && ev.timeSec <= nextTime) || (prevTime == 0.0f && ev.timeSec == 0.0f && nextTime > 0.0f)
                    : (ev.timeSec < prevTime && ev.timeSec >= nextTime);
        if (!crossed) continue;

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
}

void UiTimelinePlayer::tick(f32 dt, WidgetTree& tree) noexcept {
    if (!(dt > 0.0f)) return;
    for (UiTimeline& tl : timelines_) {
        if (!tl.playing || !(tl.durationSec > 0.0f)) continue;

        const f32 prev = tl.currentTime;
        const f32 step = dt * tl.playbackSpeed * (tl.reverseDir ? -1.0f : 1.0f);
        f32 next = prev + step;

        if (step >= 0.0f) {
            if (next >= tl.durationSec) {
                dispatchEventsInRange(tl, prev, tl.durationSec, true);
                if (tl.pingPong) {
                    tl.currentTime = tl.durationSec;
                    tl.reverseDir = true;
                } else if (tl.looping) {
                    const f32 wrapped = next - tl.durationSec;
                    tl.currentTime = wrapped < tl.durationSec ? wrapped : 0.0f;
                    if (tl.currentTime > 0.0f) {
                        dispatchEventsInRange(tl, 0.0f, tl.currentTime, true);
                    }
                } else {
                    tl.currentTime = tl.durationSec;
                    tl.playing = false;
                }
            } else {
                tl.currentTime = next;
                dispatchEventsInRange(tl, prev, next, true);
            }
        } else {
            if (next <= 0.0f) {
                dispatchEventsInRange(tl, prev, 0.0f, false);
                if (tl.pingPong && tl.looping) {
                    tl.currentTime = 0.0f;
                    tl.reverseDir = false;
                } else {
                    tl.currentTime = 0.0f;
                    tl.playing = false;
                }
            } else {
                tl.currentTime = next;
                dispatchEventsInRange(tl, prev, next, false);
            }
        }

        for (const auto& track : tl.tracks) {
            applyTrack(track, tl.currentTime, tree);
        }
    }
}

} // namespace cyvitryx
