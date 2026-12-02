// CyVitryx - anim/SpringAnimator.h
// Analytical CriticallyDampedSpring built on CySkalyr deterministic math + zero-alloc SpringAnimator.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/widgets/Widget.h"

#include <cyskalyr/core/Math.h>
#include <vector>

namespace cyvitryx {

// Exact closed-form critically damped spring (built on CySkalyr's deterministic exp).
// Never explodes on large dt and settles smoothly without overshoot.
struct CriticallyDampedSpring {
    f32 angularFrequency = 18.0f; // omega = 2*pi*freq (higher = snappier)
    f32 settleEpsilon = 1e-4f;

    static void step(f32& value, f32& velocity, f32 target, f32 omega, f32 dt) noexcept {
        if (!(dt > 0.0f) || !(omega > 0.0f)) {
            return;
        }
        const f32 x0 = value - target;
        const f32 v0 = velocity;
        const f32 decay = cyskalyr::exp(-omega * dt);
        const f32 c1 = x0;
        const f32 c2 = v0 + omega * x0;
        value = target + (c1 + c2 * dt) * decay;
        velocity = (v0 - omega * c2 * dt) * decay;
    }

    [[nodiscard]] bool stepScalar(f32& value, f32& velocity, f32 target, f32 dt) const noexcept {
        step(value, velocity, target, angularFrequency, dt);
        if (cyskalyr::abs(value - target) <= settleEpsilon && cyskalyr::abs(velocity) <= settleEpsilon) {
            value = target;
            velocity = 0.0f;
            return true; // converged
        }
        return false;
    }

    [[nodiscard]] bool stepVec2(Vec2& value, Vec2& velocity, Vec2 target, f32 dt) const noexcept {
        const bool cx = stepScalar(value.x, velocity.x, target.x, dt);
        const bool cy = stepScalar(value.y, velocity.y, target.y, dt);
        return cx && cy;
    }

    [[nodiscard]] bool stepColor(Color& value, Color& velocity, Color target, f32 dt) const noexcept {
        const bool cr = stepScalar(value.r, velocity.r, target.r, dt);
        const bool cg = stepScalar(value.g, velocity.g, target.g, dt);
        const bool cb = stepScalar(value.b, velocity.b, target.b, dt);
        const bool ca = stepScalar(value.a, velocity.a, target.a, dt);
        return cr && cg && cb && ca;
    }
};

enum class SpringProperty : u8 {
    TranslateX = 0,
    TranslateY = 1,
    ScaleX = 2,
    ScaleY = 3,
    RotationRad = 4,
    Opacity = 5,
    MaterialScalar = 6,
};

struct SpringBinding {
    WidgetId widget{};
    SpringProperty property = SpringProperty::ScaleX;
    Name materialParam{};
    f32 current = 0.0f;
    f32 velocity = 0.0f;
    f32 target = 0.0f;
    f32 omega = 18.0f;
    bool active = true;
};

class SpringAnimator {
public:
    SpringAnimator() { springs_.reserve(128); }

    // Creates or retargets a spring for (widget, property, materialParam).
    void setTarget(WidgetId widget, SpringProperty property, f32 currentValue, f32 targetValue, f32 omega = 18.0f,
                   Name materialParam = {});

    // Adds an instantaneous impulse to a spring's velocity (e.g. button punch / bounce feedback).
    void addImpulse(WidgetId widget, SpringProperty property, f32 velocityImpulse, Name materialParam = {}) noexcept;

    // Steps all active springs and writes updated values directly into `tree`.
    // Zero heap allocations per frame!
    void tick(f32 dt, WidgetTree& tree) noexcept;

    void clear() noexcept { springs_.clear(); }
    [[nodiscard]] usize activeCount() const noexcept;

private:
    std::vector<SpringBinding> springs_;
};

} // namespace cyvitryx
