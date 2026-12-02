// CyVitryx - src/anim/StateTransition.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/anim/StateTransition.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>

namespace cyvitryx {

UiVisualState resolvePrimaryVisualState(UiStateFlags flags) noexcept {
    if (cysokl::hasAny(flags, UiStateFlags::Disabled)) return UiVisualState::Disabled;
    if (cysokl::hasAny(flags, UiStateFlags::Pressed)) return UiVisualState::Pressed;
    if (cysokl::hasAny(flags, UiStateFlags::Hovered)) return UiVisualState::Hovered;
    if (cysokl::hasAny(flags, UiStateFlags::Focused)) return UiVisualState::Focused;
    if (cysokl::hasAny(flags, UiStateFlags::Selected)) return UiVisualState::Selected;
    return UiVisualState::Normal;
}

void StateTransitionController::registerWidget(StateTransitionConfig config) {
    for (auto& e : entries_) {
        if (e.config.widget == config.widget) {
            e.config = std::move(config);
            e.initialized = false;
            return;
        }
    }
    Entry e{};
    e.config = std::move(config);
    entries_.push_back(std::move(e));
}

void StateTransitionController::unregisterWidget(WidgetId widget) noexcept {
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [widget](const Entry& e) { return e.config.widget == widget; }),
                   entries_.end());
}

static StatePose lerpPose(const StatePose& a, const StatePose& b, f32 t) noexcept {
    StatePose out = b;
    out.translation = a.translation + (b.translation - a.translation) * t;
    out.scale = a.scale + (b.scale - a.scale) * t;
    out.opacity = a.opacity + (b.opacity - a.opacity) * t;
    if (a.overrideBackground || b.overrideBackground) {
        out.overrideBackground = true;
        out.backgroundColor = cyskalyr::lerp(a.backgroundColor, b.backgroundColor, t);
    }
    if (a.overrideMaterialScalar || b.overrideMaterialScalar) {
        out.overrideMaterialScalar = true;
        out.materialParam = !b.materialParam.empty() ? b.materialParam : a.materialParam;
        out.materialScalarValue = a.materialScalarValue + (b.materialScalarValue - a.materialScalarValue) * t;
    }
    return out;
}

static void applyPose(const StatePose& pose, WidgetNode& node, WidgetTree& tree) noexcept {
    node.transform.translation = pose.translation;
    node.transform.scale = pose.scale;
    node.inlineStyle.setOpacity(cyskalyr::saturate(pose.opacity));
    node.resolvedStyle.opacity = cyskalyr::saturate(pose.opacity);
    if (pose.overrideBackground) {
        node.inlineStyle.setBackground(pose.backgroundColor);
        node.resolvedStyle.backgroundColor = pose.backgroundColor;
    }
    if (pose.overrideMaterialScalar && !pose.materialParam.empty()) {
        node.material.setScalar(pose.materialParam, pose.materialScalarValue);
        node.hasCustomMaterial = true;
    }
    tree.markDirty(node.id, WidgetDirtyFlags::Visual);
}

void StateTransitionController::tick(f32 dt, WidgetTree& tree) noexcept {
    for (auto& e : entries_) {
        WidgetNode* node = tree.get(e.config.widget);
        if (!node) continue;

        const UiVisualState desired = resolvePrimaryVisualState(node->state);
        const auto pickPose = [&](UiVisualState st) -> StatePose {
            const StatePose& p = e.config.poses[static_cast<usize>(st)];
            if (p.enabled) return p;
            return e.config.poses[static_cast<usize>(UiVisualState::Normal)];
        };

        if (!e.initialized) {
            e.currentState = desired;
            e.fromPose = pickPose(desired);
            e.toPose = e.fromPose;
            e.elapsed = e.config.durationSec;
            e.transitioning = false;
            e.initialized = true;
            applyPose(e.toPose, *node, tree);
            continue;
        }

        if (desired != e.currentState) {
            const f32 prevT = (e.config.durationSec > 1e-5f)
                                  ? e.config.curve.evaluate(cyskalyr::saturate(e.elapsed / e.config.durationSec))
                                  : 1.0f;
            e.fromPose = e.transitioning ? lerpPose(e.fromPose, e.toPose, prevT) : e.toPose;
            e.toPose = pickPose(desired);
            e.currentState = desired;
            e.elapsed = 0.0f;
            e.transitioning = true;
        }

        if (e.transitioning) {
            e.elapsed += dt;
            const f32 rawT = (e.config.durationSec > 1e-5f) ? cyskalyr::saturate(e.elapsed / e.config.durationSec) : 1.0f;
            const f32 easedT = e.config.curve.evaluate(rawT);
            applyPose(lerpPose(e.fromPose, e.toPose, easedT), *node, tree);
            if (rawT >= 1.0f) {
                e.transitioning = false;
            }
        }
    }
}

} // namespace cyvitryx
