// CyVitryx - anim/StateTransition.h
// Automatic smooth state transitions (Normal/Hovered/Pressed/Focused/Disabled/Selected)
// on transform, opacity, colors, and Slang material uniforms. Zero allocations per frame in tick().
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/anim/Timeline.h"
#include "cyvitryx/core/Types.h"
#include "cyvitryx/widgets/Widget.h"

#include <array>
#include <vector>

namespace cyvitryx {

enum class UiVisualState : u8 {
    Normal = 0,
    Hovered = 1,
    Pressed = 2,
    Focused = 3,
    Disabled = 4,
    Selected = 5,
    Count = 6,
};

[[nodiscard]] UiVisualState resolvePrimaryVisualState(UiStateFlags flags) noexcept;

struct StatePose {
    bool enabled = false;
    Vec2 translation{0.0f, 0.0f};
    Vec2 scale{1.0f, 1.0f};
    f32 opacity = 1.0f;
    bool overrideBackground = false;
    Color backgroundColor = Color::transparent();
    bool overrideMaterialScalar = false;
    Name materialParam{};
    f32 materialScalarValue = 0.0f;
};

struct StateTransitionConfig {
    WidgetId widget{};
    f32 durationSec = 0.14f;
    CubicBezierCurve curve = CubicBezierCurve::easeOutCubic();
    std::array<StatePose, static_cast<usize>(UiVisualState::Count)> poses{};
};

class StateTransitionController {
public:
    StateTransitionController() { entries_.reserve(128); }

    void registerWidget(StateTransitionConfig config);
    void unregisterWidget(WidgetId widget) noexcept;

    // Monitors widget state flags and smoothly interpolates pose & shader parameters.
    // Zero heap allocations per frame!
    void tick(f32 dt, WidgetTree& tree) noexcept;

    [[nodiscard]] usize trackedCount() const noexcept { return entries_.size(); }

private:
    struct Entry {
        StateTransitionConfig config{};
        UiVisualState currentState = UiVisualState::Normal;
        StatePose fromPose{};
        StatePose toPose{};
        f32 elapsed = 0.0f;
        bool transitioning = false;
        bool initialized = false;
    };
    std::vector<Entry> entries_;
};

} // namespace cyvitryx
