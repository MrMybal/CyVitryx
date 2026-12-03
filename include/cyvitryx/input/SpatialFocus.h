// CyVitryx - input/SpatialFocus.h
// Gamepad D-Pad / Stick & Keyboard spatial focus navigation on irregular layouts + animated Focus Ring.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/anim/SpringAnimator.h"
#include "cyvitryx/core/Types.h"
#include "cyvitryx/input/UiInput.h"
#include "cyvitryx/widgets/Widget.h"

#include <array>
#include <cysokl/containers/HashMap.h>
#include <vector>

namespace cyvitryx {

class SpatialFocusManager {
public:
    SpatialFocusManager();

    // Sets focus explicitly to `widget` (must be alive, visible, focusable, not disabled).
    bool setFocus(WidgetTree& tree, WidgetId widget) noexcept;
    void clearFocus(WidgetTree& tree) noexcept;

    // Optional focus scope (e.g. a Modal dialog restricting navigation to its subtree).
    void setFocusScope(WidgetId scopeRoot) noexcept { scopeRoot_ = scopeRoot; }
    [[nodiscard]] WidgetId focusScope() const noexcept { return scopeRoot_; }

    // Explicit directional override when designers want a custom jump between two widgets.
    void setExplicitNeighbor(WidgetId from, UiNavDirection dir, WidgetId to);

    // Moves focus in `dir` across focusable widgets using directional cone + alignment scoring.
    // Candidates inside a 70 degree cone (+/-35 deg around `dir`) or overlapping the current widget on the
    // perpendicular axis are preferred; others in the half-plane are only used when the cone is empty.
    WidgetId navigate(WidgetTree& tree, UiNavDirection dir);

    // Cycles focus in tree order (Tab / Shift+Tab).
    WidgetId cycleFocus(WidgetTree& tree, bool reverse = false);

    // Analog stick helper with deadzone and repeat cooldown.
    WidgetId handleStick(WidgetTree& tree, Vec2 stick, f32 dt);

    // Smoothly animates the visual focus ring rect toward the currently focused widget (0 alloc).
    // When the focused widget died or is no longer focusable (hidden, inside a Collapsed subtree, disabled),
    // focus is dropped and the ring disappears. The non-const overload also clears the stale Focused flag.
    void tickFocusRing(f32 dt, WidgetTree& tree) noexcept;
    void tickFocusRing(f32 dt, const WidgetTree& tree) noexcept;

    // Drops focus if the focused widget is dead or no longer focusable. Returns true when focus was dropped.
    bool validateFocus(WidgetTree& tree) noexcept;

    // Focusable in context: alive, focusable, Visible, enabled, non-empty, and no Collapsed ancestor.
    [[nodiscard]] bool isFocusableInTree(const WidgetTree& tree, WidgetId widget) const noexcept;

    [[nodiscard]] WidgetId focusedWidget() const noexcept { return focused_; }
    [[nodiscard]] Rect2f focusRingRect() const noexcept { return ringRect_; }
    [[nodiscard]] bool focusRingVisible() const noexcept { return focused_.isValid() && ringInitialized_; }

private:
    void collectFocusable(const WidgetTree& tree, WidgetId root, std::vector<WidgetId>& out) const;
    void collectFocusableRecursive(const WidgetTree& tree, WidgetId id, std::vector<WidgetId>& out) const;
    [[nodiscard]] bool isWidgetFocusable(const WidgetNode& n) const noexcept;
    [[nodiscard]] bool focusedIsStale(const WidgetTree& tree) const noexcept;
    void stepRing(f32 dt, const Rect2f& target) noexcept;

    WidgetId focused_{};
    WidgetId scopeRoot_{};
    cysokl::HashMap<WidgetId, std::array<WidgetId, 4>> explicitNeighbors_;

    // Focus ring spring state (smoothly glides across irregular menus)
    Rect2f ringRect_{};
    Vec2 ringPosVel_{0.0f, 0.0f};
    Vec2 ringSizeVel_{0.0f, 0.0f};
    CriticallyDampedSpring ringSpring_{26.0f, 0.05f};
    bool ringInitialized_ = false;

    // Stick repeat timer
    f32 stickCooldown_ = 0.0f;
    f32 stickDeadzone_ = 0.55f;

    // Reusable scratch for focus collection
    mutable std::vector<WidgetId> focusCandidates_;
};

} // namespace cyvitryx
