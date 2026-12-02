// CyVitryx - src/anim/SpringAnimator.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/anim/SpringAnimator.h"

#include <cyskalyr/core/Scalar.h>

namespace cyvitryx {

void SpringAnimator::setTarget(WidgetId widget, SpringProperty property, f32 currentValue, f32 targetValue, f32 omega,
                               Name materialParam) {
    for (auto& s : springs_) {
        if (s.widget == widget && s.property == property && s.materialParam == materialParam) {
            s.target = targetValue;
            s.omega = omega;
            s.active = true;
            return;
        }
    }
    springs_.push_back({widget, property, materialParam, currentValue, 0.0f, targetValue, omega, true});
}

void SpringAnimator::addImpulse(WidgetId widget, SpringProperty property, f32 velocityImpulse,
                                Name materialParam) noexcept {
    for (auto& s : springs_) {
        if (s.widget == widget && s.property == property && s.materialParam == materialParam) {
            s.velocity += velocityImpulse;
            s.active = true;
            return;
        }
    }
}

usize SpringAnimator::activeCount() const noexcept {
    usize n = 0;
    for (const auto& s : springs_) {
        if (s.active) ++n;
    }
    return n;
}

void SpringAnimator::tick(f32 dt, WidgetTree& tree) noexcept {
    if (!(dt > 0.0f)) return;
    for (auto& s : springs_) {
        if (!s.active) continue;
        WidgetNode* node = tree.get(s.widget);
        if (!node) {
            s.active = false;
            continue;
        }

        CriticallyDampedSpring spring{s.omega, 1e-4f};
        const bool converged = spring.stepScalar(s.current, s.velocity, s.target, dt);
        if (converged) {
            s.active = false;
        }

        switch (s.property) {
        case SpringProperty::TranslateX: node->transform.translation.x = s.current; break;
        case SpringProperty::TranslateY: node->transform.translation.y = s.current; break;
        case SpringProperty::ScaleX: node->transform.scale.x = s.current; break;
        case SpringProperty::ScaleY: node->transform.scale.y = s.current; break;
        case SpringProperty::RotationRad: node->transform.rotationRad = s.current; break;
        case SpringProperty::Opacity:
            node->inlineStyle.setOpacity(cyskalyr::saturate(s.current));
            node->resolvedStyle.opacity = cyskalyr::saturate(s.current);
            break;
        case SpringProperty::MaterialScalar:
            node->material.setScalar(s.materialParam, s.current);
            node->hasCustomMaterial = true;
            break;
        }
        tree.markDirty(s.widget, WidgetDirtyFlags::Visual);
    }
}

} // namespace cyvitryx
