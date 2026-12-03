// CyVitryx - src/anim/StateTransition.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/anim/StateTransition.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>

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
    if (const u32* idx = index_.find(config.widget)) {
        Entry& e = entries_[*idx];
        e.config = std::move(config);
        e.initialized = false; // channels still owned keep their captured base values
        return;
    }
    Entry e{};
    e.config = std::move(config);
    index_.insert(e.config.widget, static_cast<u32>(entries_.size()));
    entries_.push_back(std::move(e));
}

void StateTransitionController::eraseAt(usize index) noexcept {
    const usize last = entries_.size() - 1;
    (void)index_.erase(entries_[index].config.widget);
    if (index != last) {
        entries_[index] = std::move(entries_[last]);
        if (u32* moved = index_.find(entries_[index].config.widget)) {
            *moved = static_cast<u32>(index);
        }
    }
    entries_.pop_back();
}

void StateTransitionController::unregisterWidget(WidgetId widget, WidgetTree* restoreInto) noexcept {
    const u32* idx = index_.find(widget);
    if (!idx) {
        return;
    }
    const usize index = *idx;
    if (restoreInto) {
        if (WidgetNode* node = restoreInto->get(widget)) {
            Entry& e = entries_[index];
            release(e, e.ownedMask, *node, *restoreInto);
        }
    }
    eraseAt(index);
}

u8 StateTransitionController::poseMask(const StatePose& pose) noexcept {
    if (!pose.enabled) {
        return 0;
    }
    u8 mask = 0;
    if (pose.overridesTranslation()) mask |= kTranslation;
    if (pose.overridesScale()) mask |= kScale;
    if (pose.overridesOpacity()) mask |= kOpacity;
    if (pose.overrideBackground) mask |= kBackground;
    if (pose.overridesMaterial()) mask |= kMaterial;
    return mask;
}

const StatePose& StateTransitionController::pickPose(const Entry& e, UiVisualState state) noexcept {
    const StatePose& p = e.config.poses[static_cast<usize>(state)];
    return p.enabled ? p : e.config.poses[static_cast<usize>(UiVisualState::Normal)];
}

void StateTransitionController::captureBase(Entry& e, const WidgetNode& node, u8 channels) noexcept {
    if (channels & kTranslation) e.baseTranslation = node.transform.translation;
    if (channels & kScale) e.baseScale = node.transform.scale;
    if (channels & kOpacity) {
        e.baseHasInlineOpacity = cysokl::hasAny(node.inlineStyle.mask, StylePropBit::Opacity);
        e.baseInlineOpacity = node.inlineStyle.opacity;
        e.baseResolvedOpacity = node.resolvedStyle.opacity;
    }
    if (channels & kBackground) {
        e.baseHasInlineBackground = cysokl::hasAny(node.inlineStyle.mask, StylePropBit::BackgroundColor);
        e.baseInlineBackground = node.inlineStyle.backgroundColor;
        e.baseResolvedBackground = node.resolvedStyle.backgroundColor;
    }
    if (channels & kMaterial) e.baseMaterial = node.material.getScalar(e.materialParam);
}

StateTransitionController::ChannelValues StateTransitionController::currentValues(const Entry& e,
                                                                                  const WidgetNode& node) noexcept {
    ChannelValues v{};
    v.translation = node.transform.translation;
    v.scale = node.transform.scale;
    v.opacity = node.resolvedStyle.opacity;
    v.background = node.resolvedStyle.backgroundColor;
    v.material = e.materialParam.empty() ? 0.0f : node.material.getScalar(e.materialParam);
    return v;
}

void StateTransitionController::restoreBaseInline(const Entry& e, StyleProps& inlineStyle, u8 channels) noexcept {
    const auto clearBit = [&inlineStyle](StylePropBit bit) {
        inlineStyle.mask = static_cast<StylePropBit>(static_cast<u64>(inlineStyle.mask) & ~static_cast<u64>(bit));
    };
    if (channels & kOpacity) {
        if (e.baseHasInlineOpacity) {
            inlineStyle.setOpacity(e.baseInlineOpacity);
        } else {
            clearBit(StylePropBit::Opacity);
            inlineStyle.opacity = e.baseInlineOpacity;
        }
    }
    if (channels & kBackground) {
        if (e.baseHasInlineBackground) {
            inlineStyle.setBackground(e.baseInlineBackground);
        } else {
            clearBit(StylePropBit::BackgroundColor);
            inlineStyle.backgroundColor = e.baseInlineBackground;
        }
    }
}

StateTransitionController::ChannelValues StateTransitionController::targetValues(const Entry& e, const StatePose& pose,
                                                                                 const WidgetNode& node,
                                                                                 const StyleSheet* sheet) noexcept {
    // Rest values: what the widget shows without this controller.
    ChannelValues v{};
    v.translation = e.baseTranslation;
    v.scale = e.baseScale;
    v.material = e.baseMaterial;
    if (sheet) {
        StyleProps inlineStyle = node.inlineStyle;
        restoreBaseInline(e, inlineStyle, e.usedMask);
        ResolvedStyle rest{};
        sheet->resolve(cysokl::Span<const Name>(node.styleClasses.data(), node.styleClasses.size()), inlineStyle,
                       node.state, rest);
        v.opacity = rest.opacity;
        v.background = rest.backgroundColor;
    } else {
        v.opacity = e.baseHasInlineOpacity ? e.baseInlineOpacity : e.baseResolvedOpacity;
        v.background = e.baseHasInlineBackground ? e.baseInlineBackground : e.baseResolvedBackground;
    }

    const u8 mask = poseMask(pose);
    if (mask & kTranslation) v.translation = pose.translation;
    if (mask & kScale) v.scale = pose.scale;
    if (mask & kOpacity) v.opacity = pose.opacity;
    if (mask & kBackground) v.background = pose.backgroundColor;
    if ((mask & kMaterial) && pose.materialParam == e.materialParam) v.material = pose.materialScalarValue;
    return v;
}

void StateTransitionController::writeValues(const Entry& e, const ChannelValues& v, u8 channels, WidgetNode& node,
                                            WidgetTree& tree) noexcept {
    WidgetDirtyFlags flags = WidgetDirtyFlags::None;
    if (channels & kTranslation) {
        node.transform.translation = v.translation;
        flags |= WidgetDirtyFlags::Visual;
    }
    if (channels & kScale) {
        node.transform.scale = v.scale;
        flags |= WidgetDirtyFlags::Visual;
    }
    if (channels & kOpacity) {
        const f32 a = cyskalyr::saturate(v.opacity);
        node.inlineStyle.setOpacity(a);
        node.resolvedStyle.opacity = a;
        // Style: computedOpacity (inherited by the subtree) is recomputed by resolveStyles().
        flags |= WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual;
    }
    if (channels & kBackground) {
        node.inlineStyle.setBackground(v.background);
        node.resolvedStyle.backgroundColor = v.background;
        flags |= WidgetDirtyFlags::Visual;
    }
    if ((channels & kMaterial) && !e.materialParam.empty()) {
        node.material.setScalar(e.materialParam, v.material);
        node.hasCustomMaterial = true;
        flags |= WidgetDirtyFlags::Visual;
    }
    if (flags != WidgetDirtyFlags::None) {
        tree.markDirty(node.id, flags);
    }
}

void StateTransitionController::release(Entry& e, u8 channels, WidgetNode& node, WidgetTree& tree) noexcept {
    channels &= e.ownedMask;
    if (channels == 0) {
        return;
    }
    WidgetDirtyFlags flags = WidgetDirtyFlags::Visual;
    if (channels & kTranslation) node.transform.translation = e.baseTranslation;
    if (channels & kScale) node.transform.scale = e.baseScale;
    if (channels & (kOpacity | kBackground)) {
        // Give the property back to the style cascade instead of writing a default value.
        restoreBaseInline(e, node.inlineStyle, channels);
        if (channels & kOpacity) {
            node.resolvedStyle.opacity = e.baseHasInlineOpacity ? e.baseInlineOpacity : e.baseResolvedOpacity;
        }
        if (channels & kBackground) {
            node.resolvedStyle.backgroundColor =
                e.baseHasInlineBackground ? e.baseInlineBackground : e.baseResolvedBackground;
        }
        flags |= WidgetDirtyFlags::Style;
    }
    if ((channels & kMaterial) && !e.materialParam.empty()) {
        node.material.setScalar(e.materialParam, e.baseMaterial);
    }
    e.ownedMask = static_cast<u8>(e.ownedMask & ~channels);
    tree.markDirty(node.id, flags);
}

void StateTransitionController::tick(f32 dt, WidgetTree& tree, const StyleSheet* sheet) noexcept {
    CYV_TRACE_SCOPE("CyVitryx.StateTransitionController.tick");
    tickImpl(dt, tree, sheet, false);
}

void StateTransitionController::settleAll(WidgetTree& tree, const StyleSheet* sheet) noexcept {
    CYV_TRACE_SCOPE("CyVitryx.StateTransitionController.settleAll");
    tickImpl(0.0f, tree, sheet, true);
}

void StateTransitionController::tickImpl(f32 dt, WidgetTree& tree, const StyleSheet* sheet, bool snap) noexcept {
    if (!(dt >= 0.0f) || !std::isfinite(dt)) {
        dt = 0.0f;
    }
    for (usize i = 0; i < entries_.size();) {
        WidgetNode* node = tree.get(entries_[i].config.widget);
        if (!node) {
            eraseAt(i); // widget destroyed: compact
            continue;
        }
        Entry& e = entries_[i];
        ++i;

        const UiVisualState desired = resolvePrimaryVisualState(node->state);
        if (!e.initialized) {
            e.usedMask = 0;
            e.materialParam = {};
            for (const StatePose& p : e.config.poses) {
                e.usedMask = static_cast<u8>(e.usedMask | poseMask(p));
                if (p.enabled && p.overridesMaterial() && e.materialParam.empty()) {
                    e.materialParam = p.materialParam;
                }
            }
            const StatePose& pose = pickPose(e, desired);
            e.targetMask = static_cast<u8>(poseMask(pose) & e.usedMask);
            captureBase(e, *node, static_cast<u8>(e.targetMask & ~e.ownedMask));
            release(e, static_cast<u8>(e.ownedMask & ~e.targetMask), *node, tree);
            e.to = targetValues(e, pose, *node, sheet);
            e.from = e.to;
            writeValues(e, e.to, e.targetMask, *node, tree);
            e.ownedMask = e.targetMask;
            e.currentState = desired;
            e.elapsed = e.config.durationSec;
            e.transitioning = false;
            e.initialized = true;
            continue;
        }

        if (desired != e.currentState) {
            const StatePose& pose = pickPose(e, desired);
            e.targetMask = static_cast<u8>(poseMask(pose) & e.usedMask);
            // Take over the channels the new pose drives, starting from the values the widget shows right now
            // (springs, timelines, previous transition, style sheet...).
            captureBase(e, *node, static_cast<u8>(e.targetMask & ~e.ownedMask));
            e.from = currentValues(e, *node);
            e.to = targetValues(e, pose, *node, sheet);
            e.ownedMask = static_cast<u8>(e.ownedMask | e.targetMask);
            e.currentState = desired;
            e.elapsed = 0.0f;
            e.transitioning = e.ownedMask != 0;
        }

        if (e.transitioning) {
            e.elapsed += dt;
            const f32 duration = e.config.durationSec;
            const f32 rawT = (snap || !(duration > 1e-5f)) ? 1.0f : cyskalyr::saturate(e.elapsed / duration);
            const f32 easedT = (rawT >= 1.0f) ? 1.0f : e.config.curve.evaluate(rawT);
            ChannelValues v{};
            v.translation = e.from.translation + (e.to.translation - e.from.translation) * easedT;
            v.scale = e.from.scale + (e.to.scale - e.from.scale) * easedT;
            v.opacity = e.from.opacity + (e.to.opacity - e.from.opacity) * easedT;
            v.background = cyskalyr::lerp(e.from.background, e.to.background, easedT);
            v.material = e.from.material + (e.to.material - e.from.material) * easedT;
            writeValues(e, v, e.ownedMask, *node, tree);
            if (rawT >= 1.0f) {
                e.transitioning = false;
                // Channels the target pose does not drive go back to the widget / style sheet.
                release(e, static_cast<u8>(e.ownedMask & ~e.targetMask), *node, tree);
            }
        }
    }
}

} // namespace cyvitryx
