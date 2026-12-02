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

    void setAccessibility(const AccessibilitySettings& settings) noexcept { accessibility_ = settings; }
    [[nodiscard]] const AccessibilitySettings& accessibility() const noexcept { return accessibility_; }

    void setSoundSink(IUiSoundSink* sink) noexcept {
        soundSink_ = sink;
        timelines_.setSoundSink(sink);
    }
    void setPromptProvider(const IPromptProvider* provider) noexcept { promptProvider_ = provider; }
    void setFontAtlas(const FontAtlas* atlas) noexcept { fontAtlas_ = atlas; }
    void setCallbacks(UiContextCallbacks callbacks) { callbacks_ = std::move(callbacks); }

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
    void tickAnimations(f32 dt) noexcept;

    // Full per-frame update: tickAnimations + reactive MVVM bindings + style cascade + incremental layout.
    // Zero heap allocations per frame in steady state!
    void update(f32 dt);

    // Emits the API-agnostic batched UiDrawList (zero heap allocations in steady state).
    void buildDrawList(UiDrawList& outList);

private:
    void updateHoveredWidget(WidgetId nextHover) noexcept;
    void emitSound(Name cue, WidgetId source) const noexcept;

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

    IUiSoundSink* soundSink_ = nullptr;
    const IPromptProvider* promptProvider_ = nullptr;
    const FontAtlas* fontAtlas_ = nullptr;

    UiInputDevice activeDevice_ = UiInputDevice::KeyboardMouse;
    WidgetId hoveredWidget_{};
    WidgetId pressedWidget_{};
    f32 elapsedTime_ = 0.0f;
    f32 lastDt_ = 0.0f;
    u32 frameIndex_ = 0;
};

} // namespace cyvitryx
