// CyVitryx - anim/SpringAnimator.h
// Analytical CriticallyDampedSpring built on CySkalyr deterministic math + zero-alloc SpringAnimator.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/widgets/Widget.h"

#include <cyskalyr/core/Math.h>
#include <cysokl/containers/HashMap.h>

#include <cmath>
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

    [[nodiscard]] static bool isValidOmega(f32 omega) noexcept { return omega > 0.0f && std::isfinite(omega); }

    // Returns true once converged. A non-positive / non-finite angular frequency (or a non-finite state)
    // cannot converge: the value snaps to the target instead of staying active forever.
    [[nodiscard]] bool stepScalar(f32& value, f32& velocity, f32 target, f32 dt) const noexcept {
        if (!isValidOmega(angularFrequency) || !std::isfinite(value) || !std::isfinite(velocity)) {
            value = target;
            velocity = 0.0f;
            return true;
        }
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
    SpringAnimator() {
        springs_.reserve(128);
        index_.reserve(128);
    }

    // Creates or retargets a spring for (widget, property, materialParam). A settled (inactive) spring restarts
    // from `currentValue` with zero velocity; an active one keeps its in-flight value and velocity.
    // Returns false (and changes nothing) for non-finite values or omega <= 0 / NaN.
    bool setTarget(WidgetId widget, SpringProperty property, f32 currentValue, f32 targetValue, f32 omega = 18.0f,
                   Name materialParam = {});

    // Adds an instantaneous impulse to a spring's velocity (e.g. button punch / bounce feedback).
    void addImpulse(WidgetId widget, SpringProperty property, f32 velocityImpulse, Name materialParam = {}) noexcept;

    // Steps all active springs and writes updated values directly into `tree`. Springs whose widget was
    // destroyed are removed (settled ones lazily: on the next tick after the tree lost widgets, or by a
    // round-robin probe). Settled springs cost no widget lookup. Zero heap allocations per frame!
    void tick(f32 dt, WidgetTree& tree) noexcept;

    // Snaps every active spring to its target (reduced-motion accessibility mode).
    void settleAll(WidgetTree& tree) noexcept;

    // Drops every spring bound to `widget`.
    void removeWidget(WidgetId widget) noexcept;

    void clear() noexcept {
        springs_.clear();
        index_.clear();
    }
    [[nodiscard]] usize activeCount() const noexcept;
    [[nodiscard]] usize trackedCount() const noexcept { return springs_.size(); }

private:
    struct Key {
        WidgetId widget{};
        SpringProperty property = SpringProperty::ScaleX;
        Name materialParam{};

        [[nodiscard]] u64 hash() const noexcept {
            return widget.hash() ^ (materialParam.hash() * 0x9E3779B97F4A7C15ull) ^
                   (static_cast<u64>(property) << 56);
        }
        friend bool operator==(const Key&, const Key&) noexcept = default;
    };

    void eraseAt(usize index) noexcept;
    void applyValue(const SpringBinding& s, WidgetNode& node, WidgetTree& tree) noexcept;

    std::vector<SpringBinding> springs_;
    cysokl::HashMap<Key, u32> index_; // Key -> index in springs_
    usize lastWidgetCount_ = 0;       // tree.widgetCount() at the previous tick (a drop triggers a full purge)
    usize probeCursor_ = 0;           // round-robin liveness probe of settled springs
};

} // namespace cyvitryx
