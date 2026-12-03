// CyVitryx - runtime/UiContext.h
// Unified high-level UI runtime facade: input routing, animations, bindings, layout, accessibility,
// DrawList generation (zero allocations per frame in steady state).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/anim/SpringAnimator.h"
#include "cyvitryx/anim/StateTransition.h"
#include "cyvitryx/anim/Timeline.h"
#include "cyvitryx/binding/DataBinding.h"
#include "cyvitryx/document/EditorApi.h"
#include "cyvitryx/document/Templates.h"
#include "cyvitryx/input/PromptProvider.h"
#include "cyvitryx/input/SoundSink.h"
#include "cyvitryx/input/SpatialFocus.h"
#include "cyvitryx/input/UiInput.h"
#include "cyvitryx/layout/LayoutEngine.h"
#include "cyvitryx/render/DrawListBuilder.h"
#include "cyvitryx/style/Style.h"
#include "cyvitryx/style/UiMaterial.h"
#include "cyvitryx/text/FontAtlas.h"
#include "cyvitryx/text/Localization.h"
#include "cyvitryx/widgets/DragAndDrop.h"
#include "cyvitryx/widgets/Widget.h"

#include <functional>

namespace cyvitryx {

struct AccessibilitySettings {
    UiColorblindMode colorblindMode = UiColorblindMode::None;
    bool highContrast = false;
    bool reducedMotion = false;
    f32 textScale = 1.0f;
};

// A callback may call UiContext::setCallbacks() (or destroy widgets) while it runs: the replacement is deferred
// until the outermost running callback returns, so the std::function being executed is never destroyed.
// A single-line TextInput reports Enter through onClick (submit); a multiline one inserts a new line.
struct UiContextCallbacks {
    std::function<void(WidgetId)> onClick;
    std::function<void(WidgetId, f32)> onValueChanged;
    std::function<void(WidgetId, bool)> onToggleChanged;
    std::function<void(WidgetId, std::string_view)> onTextChanged;
};

class UiContext {
public:
    UiContext();

    void setDisplayMetrics(const DisplayMetrics& metrics) noexcept { metrics_ = metrics; }
    [[nodiscard]] const DisplayMetrics& displayMetrics() const noexcept { return metrics_; }

    // reducedMotion: animations jump to their end state (timelines, springs, state transitions, focus ring) and
    // looping timelines are frozen instead of being advanced.
    void setAccessibility(const AccessibilitySettings& settings) noexcept { accessibility_ = settings; }
    [[nodiscard]] const AccessibilitySettings& accessibility() const noexcept { return accessibility_; }

    void setSoundSink(IUiSoundSink* sink) noexcept {
        soundSink_ = sink;
        timelines_.setSoundSink(sink);
    }
    void setPromptProvider(const IPromptProvider* provider) noexcept { promptProvider_ = provider; }
    void setFontAtlas(const FontAtlas* atlas) noexcept { fontAtlas_ = atlas; }
    void setCallbacks(UiContextCallbacks callbacks);

    // Subsystems access
    [[nodiscard]] WidgetTree& tree() noexcept { return tree_; }
    [[nodiscard]] const WidgetTree& tree() const noexcept { return tree_; }
    [[nodiscard]] Theme& theme() noexcept { return theme_; }
    [[nodiscard]] const Theme& theme() const noexcept { return theme_; }
    [[nodiscard]] UiMaterialLibrary& materials() noexcept { return materials_; }
    [[nodiscard]] const UiMaterialLibrary& materials() const noexcept { return materials_; }
    [[nodiscard]] LayoutEngine& layoutEngine() noexcept { return layout_; }
    [[nodiscard]] DrawListBuilder& drawListBuilder() noexcept { return drawBuilder_; }
    [[nodiscard]] DragDropManager& dragDrop() noexcept { return dragDrop_; }
    [[nodiscard]] DataContext& dataContext() noexcept { return dataContext_; }
    [[nodiscard]] LocalizationTable& localization() noexcept { return localization_; }
    [[nodiscard]] UiTimelinePlayer& timelines() noexcept { return timelines_; }
    [[nodiscard]] SpringAnimator& springs() noexcept { return springs_; }
    [[nodiscard]] StateTransitionController& stateTransitions() noexcept { return stateTransitions_; }
    [[nodiscard]] SpatialFocusManager& focus() noexcept { return focus_; }
    [[nodiscard]] UiTemplateRegistry& templates() noexcept { return templates_; }
    [[nodiscard]] EditorApi& editor() noexcept { return editor_; }

    [[nodiscard]] UiInputDevice activeInputDevice() const noexcept { return activeDevice_; }
    [[nodiscard]] bool resolvePrompt(Name action, UiPromptGlyph& outGlyph) const;

    // Input ingestion (pointer, keyboard, IME, gamepad, touch)
    bool pushInput(const UiInputEvent& ev);

    // Advances all animations (timelines, springs, state transitions, focus ring) with 0 heap allocations.
    // `dt` is sanitized: non-finite or negative values count as 0, larger values are clamped to maxDeltaTime().
    void tickAnimations(f32 dt) noexcept;

    // Full per-frame update: tickAnimations + reactive MVVM bindings + style cascade + incremental layout.
    // Zero heap allocations per frame in steady state! `dt` is sanitized like tickAnimations().
    void update(f32 dt);

    // Upper bound applied to every frame delta (default 0.25 s, e.g. after a breakpoint or a hitch).
    void setMaxDeltaTime(f32 maxDt) noexcept;
    [[nodiscard]] f32 maxDeltaTime() const noexcept { return maxDt_; }
    [[nodiscard]] f32 sanitizeDeltaTime(f32 dt) const noexcept;
    // Total time accumulated by update() (f64: no precision loss over long sessions). Shaders receive it
    // wrapped to kShaderTimeWrapSec to keep f32 precision.
    [[nodiscard]] f64 elapsedTime() const noexcept { return elapsedTime_; }
    [[nodiscard]] f32 lastDeltaTime() const noexcept { return lastDt_; }
    static constexpr f64 kShaderTimeWrapSec = 3600.0;

    // Emits the API-agnostic batched UiDrawList (zero heap allocations in steady state).
    void buildDrawList(UiDrawList& outList);

private:
    void updateHoveredWidget(WidgetId nextHover);
    void emitSound(Name cue, WidgetId source) const noexcept;
    // Shared activation path (pointer click, Enter/Space, gamepad Accept): click sound, Toggle flip,
    // Dropdown open/close, onClick. Returns false for an invalid or disabled widget.
    bool activateWidget(WidgetId id);
    bool handleTextInputKey(WidgetId id, const UiInputEvent& ev);
    void notifyTextChanged(WidgetId id);
    template <typename Fn, typename... Args>
    void invokeCallback(Fn UiContextCallbacks::*member, Args&&... args);

    WidgetTree tree_;
    Theme theme_;
    UiMaterialLibrary materials_;
    LayoutEngine layout_;
    DrawListBuilder drawBuilder_;
    DragDropManager dragDrop_;
    DataContext dataContext_;
    LocalizationTable localization_;
    UiTimelinePlayer timelines_;
    SpringAnimator springs_;
    StateTransitionController stateTransitions_;
    SpatialFocusManager focus_;
    UiTemplateRegistry templates_;
    EditorApi editor_;
    DefaultPromptProvider defaultPrompts_;

    DisplayMetrics metrics_{};
    AccessibilitySettings accessibility_{};
    UiContextCallbacks callbacks_{};
    UiContextCallbacks pendingCallbacks_{}; // setCallbacks() issued from inside a callback
    u32 callbackDepth_ = 0;
    bool hasPendingCallbacks_ = false;

    IUiSoundSink* soundSink_ = nullptr;
    const IPromptProvider* promptProvider_ = nullptr;
    const FontAtlas* fontAtlas_ = nullptr;

    UiInputDevice activeDevice_ = UiInputDevice::KeyboardMouse;
    WidgetId hoveredWidget_{};
    WidgetId pressedWidget_{};
    f64 elapsedTime_ = 0.0;
    f32 lastDt_ = 0.0f;
    f32 maxDt_ = 0.25f;
    u32 frameIndex_ = 0;
};

} // namespace cyvitryx
