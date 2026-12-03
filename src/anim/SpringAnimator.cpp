// CyVitryx - src/anim/SpringAnimator.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/anim/SpringAnimator.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Scalar.h>

#include <cmath>

namespace cyvitryx {

bool SpringAnimator::setTarget(WidgetId widget, SpringProperty property, f32 currentValue, f32 targetValue, f32 omega,
                               Name materialParam) {
    if (!std::isfinite(currentValue) || !std::isfinite(targetValue) || !CriticallyDampedSpring::isValidOmega(omega)) {
        return false;
    }
    const Key key{widget, property, materialParam};
    if (const u32* idx = index_.find(key)) {
        SpringBinding& s = springs_[*idx];
        if (!s.active) {
            // Settled spring: the caller's value is authoritative (the property may have been changed since).
            s.current = currentValue;
            s.velocity = 0.0f;
        }
        s.target = targetValue;
        s.omega = omega;
        s.active = true;
        return true;
    }
    index_.insert(key, static_cast<u32>(springs_.size()));
    springs_.push_back({widget, property, materialParam, currentValue, 0.0f, targetValue, omega, true});
    return true;
}

void SpringAnimator::addImpulse(WidgetId widget, SpringProperty property, f32 velocityImpulse,
                                Name materialParam) noexcept {
    if (!std::isfinite(velocityImpulse)) {
        return;
    }
    if (const u32* idx = index_.find(Key{widget, property, materialParam})) {
        SpringBinding& s = springs_[*idx];
        s.velocity += velocityImpulse;
        s.active = true;
    }
}

usize SpringAnimator::activeCount() const noexcept {
    usize n = 0;
    for (const auto& s : springs_) {
        if (s.active) ++n;
    }
    return n;
}

void SpringAnimator::eraseAt(usize index) noexcept {
    const usize last = springs_.size() - 1;
    (void)index_.erase(Key{springs_[index].widget, springs_[index].property, springs_[index].materialParam});
    if (index != last) {
        springs_[index] = springs_[last];
        if (u32* moved = index_.find(Key{springs_[index].widget, springs_[index].property, springs_[index].materialParam})) {
            *moved = static_cast<u32>(index);
        }
    }
    springs_.pop_back();
}

void SpringAnimator::removeWidget(WidgetId widget) noexcept {
    for (usize i = 0; i < springs_.size();) {
        if (springs_[i].widget == widget) {
            eraseAt(i);
        } else {
            ++i;
        }
    }
}

void SpringAnimator::applyValue(const SpringBinding& s, WidgetNode& node, WidgetTree& tree) noexcept {
    switch (s.property) {
    case SpringProperty::TranslateX: node.transform.translation.x = s.current; break;
    case SpringProperty::TranslateY: node.transform.translation.y = s.current; break;
    case SpringProperty::ScaleX: node.transform.scale.x = s.current; break;
    case SpringProperty::ScaleY: node.transform.scale.y = s.current; break;
    case SpringProperty::RotationRad: node.transform.rotationRad = s.current; break;
    case SpringProperty::Opacity:
        node.inlineStyle.setOpacity(cyskalyr::saturate(s.current));
        node.resolvedStyle.opacity = cyskalyr::saturate(s.current);
        // Style: computedOpacity (and the inherited opacity of the subtree) is recomputed by resolveStyles().
        tree.markDirty(s.widget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        return;
    case SpringProperty::MaterialScalar:
        node.material.setScalar(s.materialParam, s.current);
        node.hasCustomMaterial = true;
        break;
    }
    tree.markDirty(s.widget, WidgetDirtyFlags::Visual);
}

void SpringAnimator::tick(f32 dt, WidgetTree& tree) noexcept {
    CYV_TRACE_SCOPE("CyVitryx.SpringAnimator.tick");
    const bool validDt = dt > 0.0f && std::isfinite(dt);
    // Settled springs are not looked up every frame. Their dead entries are purged lazily: all of them when
    // the tree lost widgets since the last tick, plus one round-robin probe per tick (catches a destroy
    // balanced by a create between two ticks).
    const usize widgetCount = tree.widgetCount();
    const bool widgetsDestroyed = widgetCount < lastWidgetCount_;
    lastWidgetCount_ = widgetCount;
    const usize probe = springs_.empty() ? 0 : (probeCursor_++ % springs_.size());
    for (usize i = 0; i < springs_.size();) {
        SpringBinding& s = springs_[i];
        if (!s.active && !widgetsDestroyed && i != probe) {
            ++i;
            continue;
        }
        WidgetNode* node = tree.get(s.widget);
        if (!node) {
            eraseAt(i); // widget destroyed: compact
            continue;
        }
        if (s.active && validDt) {
            const CriticallyDampedSpring spring{s.omega, 1e-4f};
            if (spring.stepScalar(s.current, s.velocity, s.target, dt)) {
                s.active = false;
            }
            applyValue(s, *node, tree);
        }
        ++i;
    }
}

void SpringAnimator::settleAll(WidgetTree& tree) noexcept {
    CYV_TRACE_SCOPE("CyVitryx.SpringAnimator.settleAll");
    for (usize i = 0; i < springs_.size();) {
        SpringBinding& s = springs_[i];
        WidgetNode* node = tree.get(s.widget);
        if (!node) {
            eraseAt(i);
            continue;
        }
        if (s.active) {
            s.current = s.target;
            s.velocity = 0.0f;
            s.active = false;
            applyValue(s, *node, tree);
        }
        ++i;
    }
}

} // namespace cyvitryx
