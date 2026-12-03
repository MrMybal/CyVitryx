// CyVitryx - anim/StateTransition.h
// Automatic smooth state transitions (Normal/Hovered/Pressed/Focused/Disabled/Selected)
// on transform, opacity, colors, and Slang material uniforms. Zero allocations per frame in tick().
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/anim/Timeline.h"
#include "cyvitryx/core/Types.h"
#include "cyvitryx/style/Style.h"
#include "cyvitryx/widgets/Widget.h"

#include <cysokl/containers/HashMap.h>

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

// A pose only drives the channels it overrides. A channel is overridden when its explicit flag is set or, for
// translation / scale / opacity, when its value differs from the neutral default (0, 1, 1). Channels a target
// pose does not override animate back to the widget's own value (its value before the controller touched it,
// or the style sheet value for the new state when a StyleSheet is passed to tick()) and the controller then
// releases them: inline style overrides are removed and springs / timelines may drive them again.
// Only one material parameter is animated per widget: the first enabled pose overriding a material scalar
// defines it.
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
    // Force an override of a channel holding its neutral value (e.g. opacity 1 over an inline opacity 0.5).
    bool overrideTranslation = false;
    bool overrideScale = false;
    bool overrideOpacity = false;

    [[nodiscard]] bool overridesTranslation() const noexcept {
        return overrideTranslation || translation.x != 0.0f || translation.y != 0.0f;
    }
    [[nodiscard]] bool overridesScale() const noexcept { return overrideScale || scale.x != 1.0f || scale.y != 1.0f; }
    [[nodiscard]] bool overridesOpacity() const noexcept { return overrideOpacity || opacity != 1.0f; }
    [[nodiscard]] bool overridesMaterial() const noexcept { return overrideMaterialScalar && !materialParam.empty(); }
};

struct StateTransitionConfig {
    WidgetId widget{};
    f32 durationSec = 0.14f;
    CubicBezierCurve curve = CubicBezierCurve::easeOutCubic();
    std::array<StatePose, static_cast<usize>(UiVisualState::Count)> poses{};
};

class StateTransitionController {
public:
    StateTransitionController() {
        entries_.reserve(128);
        index_.reserve(128);
    }

    void registerWidget(StateTransitionConfig config);
    // Stops tracking `widget`. When `restoreInto` is given, the channels the controller currently drives are
    // given back to the widget (transform restored, inline style overrides removed).
    void unregisterWidget(WidgetId widget, WidgetTree* restoreInto = nullptr) noexcept;

    // Monitors widget state flags and smoothly interpolates pose & shader parameters. Entries of destroyed
    // widgets are removed. `sheet` (optional) provides the style sheet values channels return to.
    // Zero heap allocations per frame!
    void tick(f32 dt, WidgetTree& tree, const StyleSheet* sheet = nullptr) noexcept;

    // Same as tick() but completes every transition immediately (reduced-motion accessibility mode).
    void settleAll(WidgetTree& tree, const StyleSheet* sheet = nullptr) noexcept;

    [[nodiscard]] usize trackedCount() const noexcept { return entries_.size(); }

private:
    enum Channel : u8 {
        kTranslation = 1u << 0,
        kScale = 1u << 1,
        kOpacity = 1u << 2,
        kBackground = 1u << 3,
        kMaterial = 1u << 4,
    };

    struct ChannelValues {
        Vec2 translation{0.0f, 0.0f};
        Vec2 scale{1.0f, 1.0f};
        f32 opacity = 1.0f;
        Color background = Color::transparent();
        f32 material = 0.0f;
    };

    struct Entry {
        StateTransitionConfig config{};
        UiVisualState currentState = UiVisualState::Normal;
        ChannelValues from{};
        ChannelValues to{};
        Name materialParam{};
        u8 usedMask = 0;     // channels overridden by at least one enabled pose
        u8 targetMask = 0;   // channels overridden by the current target pose
        u8 ownedMask = 0;    // channels the controller currently writes into the widget
        // Widget's own values, captured before the controller took a channel over.
        Vec2 baseTranslation{0.0f, 0.0f};
        Vec2 baseScale{1.0f, 1.0f};
        f32 baseInlineOpacity = 1.0f;
        f32 baseResolvedOpacity = 1.0f;
        Color baseInlineBackground = Color::transparent();
        Color baseResolvedBackground = Color::transparent();
        f32 baseMaterial = 0.0f;
        bool baseHasInlineOpacity = false;
        bool baseHasInlineBackground = false;
        f32 elapsed = 0.0f;
        bool transitioning = false;
        bool initialized = false;
    };

    void tickImpl(f32 dt, WidgetTree& tree, const StyleSheet* sheet, bool snap) noexcept;
    void eraseAt(usize index) noexcept;

    [[nodiscard]] static u8 poseMask(const StatePose& pose) noexcept;
    [[nodiscard]] static const StatePose& pickPose(const Entry& e, UiVisualState state) noexcept;
    static void captureBase(Entry& e, const WidgetNode& node, u8 channels) noexcept;
    [[nodiscard]] static ChannelValues currentValues(const Entry& e, const WidgetNode& node) noexcept;
    [[nodiscard]] static ChannelValues targetValues(const Entry& e, const StatePose& pose, const WidgetNode& node,
                                                    const StyleSheet* sheet) noexcept;
    static void restoreBaseInline(const Entry& e, StyleProps& inlineStyle, u8 channels) noexcept;
    static void writeValues(const Entry& e, const ChannelValues& v, u8 channels, WidgetNode& node,
                            WidgetTree& tree) noexcept;
    static void release(Entry& e, u8 channels, WidgetNode& node, WidgetTree& tree) noexcept;

    std::vector<Entry> entries_;
    cysokl::HashMap<WidgetId, u32> index_; // widget -> index in entries_
};

} // namespace cyvitryx
