// CyVitryx - src/runtime/UiContext.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/runtime/UiContext.h"
#include "debug/Trace.h"
#include "cyvitryx/widgets/Containers.h"
#include "cyvitryx/widgets/Controls.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>

namespace cyvitryx {

namespace {
CYV_TRACE_COUNTER_DEFINE(kInputEvents, "CyVitryx.InputEvents", "events");
CYV_TRACE_COUNTER_DEFINE(kWidgets, "CyVitryx.Widgets", "widgets");
CYV_TRACE_COUNTER_DEFINE(kPrimitives, "CyVitryx.Draw.Primitives", "primitives");
CYV_TRACE_COUNTER_DEFINE(kBatches, "CyVitryx.Draw.Batches", "batches");
CYV_TRACE_COUNTER_DEFINE(kClips, "CyVitryx.Draw.ClipRects", "rects");
CYV_TRACE_COUNTER_DEFINE(kMaterials, "CyVitryx.Draw.Materials", "materials");
CYV_TRACE_COUNTER_DEFINE(kBackdrops, "CyVitryx.Draw.BackdropPasses", "passes");

// Interned once: sound cue / payload names are not re-hashed on every input event.
struct UiContextNames {
    Name hover{"ui.hover"};
    Name click{"ui.click"};
    Name focus{"ui.focus"};
    Name cancel{"ui.cancel"};
    Name widgetDragType{"UiWidget"};
};

const UiContextNames& names() {
    static const UiContextNames kNames;
    return kNames;
}

[[nodiscard]] u32 utf8PrevBoundary(std::string_view text, u32 pos) noexcept {
    usize i = std::min<usize>(pos, text.size());
    if (i == 0) return 0;
    --i;
    while (i > 0 && (static_cast<u8>(text[i]) & 0xC0u) == 0x80u) --i;
    return static_cast<u32>(i);
}

[[nodiscard]] u32 utf8NextBoundary(std::string_view text, u32 pos) noexcept {
    usize i = std::min<usize>(pos, text.size());
    if (i >= text.size()) return static_cast<u32>(text.size());
    ++i;
    while (i < text.size() && (static_cast<u8>(text[i]) & 0xC0u) == 0x80u) ++i;
    return static_cast<u32>(i);
}

} // namespace

UiContext::UiContext() : theme_(Theme::createDefaultDark()) {}

void UiContext::setCallbacks(UiContextCallbacks callbacks) {
    if (callbackDepth_ > 0) {
        // A callback is running: replacing callbacks_ now would destroy the std::function being executed.
        pendingCallbacks_ = std::move(callbacks);
        hasPendingCallbacks_ = true;
        return;
    }
    callbacks_ = std::move(callbacks);
}

// Invokes the callback in place (no std::function copy, so no allocation per event, e.g. while dragging a
// slider). setCallbacks() calls made while it runs are deferred until the outermost callback returns.
template <typename Fn, typename... Args>
void UiContext::invokeCallback(Fn UiContextCallbacks::*member, Args&&... args) {
    if (!(callbacks_.*member)) return;
    struct DepthGuard {
        UiContext& self;
        explicit DepthGuard(UiContext& s) noexcept : self(s) { ++self.callbackDepth_; }
        ~DepthGuard() {
            if (--self.callbackDepth_ == 0 && self.hasPendingCallbacks_) {
                self.hasPendingCallbacks_ = false;
                self.callbacks_ = std::move(self.pendingCallbacks_);
                self.pendingCallbacks_ = {};
            }
        }
        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;
    } guard(*this);
    (callbacks_.*member)(std::forward<Args>(args)...);
}

bool UiContext::resolvePrompt(Name action, UiPromptGlyph& outGlyph) const {
    if (promptProvider_ && promptProvider_->resolvePrompt(action, activeDevice_, outGlyph)) {
        return true;
    }
    return defaultPrompts_.resolvePrompt(action, activeDevice_, outGlyph);
}

void UiContext::emitSound(Name cue, WidgetId source) const noexcept {
    if (!soundSink_ || cue.empty()) return;
    UiSoundEvent ev{};
    ev.soundCue = cue;
    ev.sourceWidget = source;
    if (const WidgetNode* n = tree_.get(source)) {
        ev.screenPosition = n->layoutRect.center();
    }
    soundSink_->playUiSound(ev);
}

void UiContext::updateHoveredWidget(WidgetId nextHover) {
    if (nextHover == hoveredWidget_) return;
    if (WidgetNode* prev = tree_.get(hoveredWidget_)) {
        prev->state = static_cast<UiStateFlags>(static_cast<u32>(prev->state) & ~static_cast<u32>(UiStateFlags::Hovered));
        tree_.markDirty(hoveredWidget_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    }
    hoveredWidget_ = nextHover;
    if (WidgetNode* cur = tree_.get(hoveredWidget_)) {
        if (!cysokl::hasAny(cur->state, UiStateFlags::Disabled)) {
            cur->state |= UiStateFlags::Hovered;
            tree_.markDirty(hoveredWidget_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
            emitSound(names().hover, hoveredWidget_);
        }
    }
}

bool UiContext::activateWidget(WidgetId id) {
    WidgetNode* n = tree_.get(id);
    if (!n || cysokl::hasAny(n->state, UiStateFlags::Disabled)) {
        return false;
    }
    emitSound(names().click, id);
    if (n->kind == WidgetKind::Toggle) {
        const bool next = widgets::toggleFlip(tree_, id);
        invokeCallback(&UiContextCallbacks::onToggleChanged, id, next);
    } else if (n->kind == WidgetKind::Dropdown) {
        widgets::dropdownSetOpen(tree_, id, !n->payload.dropdownOpen);
    }
    // `n` may be stale here (callbacks can mutate the tree): only the handle is used from now on.
    if (tree_.isAlive(id)) {
        invokeCallback(&UiContextCallbacks::onClick, id);
    }
    return true;
}

void UiContext::notifyTextChanged(WidgetId id) {
    if (!callbacks_.onTextChanged) return;
    const WidgetNode* n = tree_.get(id);
    if (!n) return;
    const std::string text = n->payload.text; // the callback may edit the widget text
    invokeCallback(&UiContextCallbacks::onTextChanged, id, std::string_view(text));
}

bool UiContext::handleTextInputKey(WidgetId id, const UiInputEvent& ev) {
    WidgetNode* n = tree_.get(id);
    if (!n) return false;
    const std::string_view text = n->payload.text;
    const u32 cursor = std::min<u32>(n->payload.cursorPos, static_cast<u32>(text.size()));
    switch (ev.key) {
    case UiKey::Backspace:
        widgets::textInputBackspace(tree_, id);
        notifyTextChanged(id);
        return true;
    case UiKey::Delete:
        widgets::textInputDelete(tree_, id);
        notifyTextChanged(id);
        return true;
    case UiKey::Left: widgets::textInputSetCursor(tree_, id, utf8PrevBoundary(text, cursor)); return true;
    case UiKey::Right: widgets::textInputSetCursor(tree_, id, utf8NextBoundary(text, cursor)); return true;
    case UiKey::Home: widgets::textInputSetCursor(tree_, id, 0); return true;
    case UiKey::End: widgets::textInputSetCursor(tree_, id, static_cast<u32>(text.size())); return true;
    case UiKey::Space:
        return true; // the character itself arrives through TextCommit; never a click while typing
    case UiKey::Enter:
        if (n->payload.multiline) {
            widgets::textInputInsertUtf8(tree_, id, "\n");
            notifyTextChanged(id);
            return true;
        }
        return activateWidget(id); // single-line: Enter submits (onClick), like any focused widget
    default:
        return false;
    }
}

bool UiContext::pushInput(const UiInputEvent& ev) {
    CYV_TRACE_SCOPE("CyVitryx.UiContext.pushInput");
    CYV_TRACE_COUNTER_ADD(kInputEvents, 1);
    activeDevice_ = ev.device;

    switch (ev.kind) {
    case UiInputEventKind::PointerMove:
    case UiInputEventKind::TouchMove: {
        dragDrop_.updatePointer(tree_, ev.position);
        const WidgetId hit = editor_.hitTest(tree_, ev.position);
        updateHoveredWidget(hit);
        // Active slider drag
        if (pressedWidget_.isValid()) {
            const WidgetId slider = pressedWidget_;
            if (const WidgetNode* n = tree_.get(slider); n && n->kind == WidgetKind::Slider) {
                const f32 t = (n->layoutRect.width > 0.0f)
                                  ? cyskalyr::saturate((ev.position.x - n->layoutRect.x) / n->layoutRect.width)
                                  : 0.0f;
                widgets::setSliderFromNormalized(tree_, slider, t);
                if (const WidgetNode* updated = tree_.get(slider)) {
                    invokeCallback(&UiContextCallbacks::onValueChanged, slider, updated->payload.value);
                }
                return true;
            }
        }
        return hit.isValid();
    }

    case UiInputEventKind::PointerDown:
    case UiInputEventKind::TouchDown: {
        const WidgetId hit = editor_.hitTest(tree_, ev.position);
        updateHoveredWidget(hit);
        if (!hit.isValid()) {
            focus_.clearFocus(tree_);
            return false;
        }
        WidgetNode* n = tree_.get(hit);
        if (!n || cysokl::hasAny(n->state, UiStateFlags::Disabled)) {
            return false;
        }
        pressedWidget_ = hit;
        n->state |= UiStateFlags::Pressed;
        tree_.markDirty(hit, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        if (n->focusable) {
            focus_.setFocus(tree_, hit);
        }
        if (n->draggable) {
            DragPayload p{};
            p.payloadType = !n->payload.dragType.empty() ? Name(n->payload.dragType) : names().widgetDragType;
            p.itemId = n->userTag;
            p.label = n->payload.text.empty() ? n->name : n->payload.text;
            p.sourceWidget = hit;
            dragDrop_.beginPotentialDrag(tree_, hit, ev.position, std::move(p));
            // beginPotentialDrag may mutate the tree (ghost widget): never reuse a WidgetNode* across it.
            n = tree_.get(hit);
            if (!n) return true;
        }
        if (n->kind == WidgetKind::Slider && n->layoutRect.width > 0.0f) {
            const f32 t = cyskalyr::saturate((ev.position.x - n->layoutRect.x) / n->layoutRect.width);
            widgets::setSliderFromNormalized(tree_, hit, t);
            if (const WidgetNode* updated = tree_.get(hit)) {
                invokeCallback(&UiContextCallbacks::onValueChanged, hit, updated->payload.value);
            }
        }
        return true;
    }

    case UiInputEventKind::PointerUp:
    case UiInputEventKind::TouchUp: {
        const bool dropCommitted = dragDrop_.isDragging();
        if (dropCommitted) {
            dragDrop_.commitDrop(tree_);
        } else if (dragDrop_.phase() == DragPhase::Pending) {
            dragDrop_.cancel(tree_);
        }
        const WidgetId released = pressedWidget_;
        pressedWidget_ = WidgetId::invalid();
        WidgetNode* n = tree_.get(released);
        if (!n) {
            return false;
        }
        n->state = static_cast<UiStateFlags>(static_cast<u32>(n->state) & ~static_cast<u32>(UiStateFlags::Pressed));
        tree_.markDirty(released, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        // A drag-and-drop gesture is not a click, even when released over its source widget.
        if (!dropCommitted && editor_.hitTest(tree_, ev.position) == released) {
            (void)activateWidget(released);
        }
        return true;
    }

    case UiInputEventKind::Scroll: {
        WidgetId hit = editor_.hitTest(tree_, ev.position);
        while (hit.isValid()) {
            const WidgetNode* n = tree_.get(hit);
            if (!n) break;
            if (n->kind == WidgetKind::ScrollView || n->kind == WidgetKind::VirtualList ||
                n->kind == WidgetKind::VirtualGrid) {
                widgets::scrollBy(tree_, hit, ev.delta);
                return true;
            }
            hit = n->parent;
        }
        return false;
    }

    case UiInputEventKind::TextCommit: {
        const WidgetId foc = focus_.focusedWidget();
        if (const WidgetNode* n = tree_.get(foc); n && n->kind == WidgetKind::TextInput) {
            widgets::textInputInsertUtf8(tree_, foc, ev.utf8Text);
            notifyTextChanged(foc);
            return true;
        }
        return false;
    }

    case UiInputEventKind::KeyDown: {
        const WidgetId foc = focus_.focusedWidget();
        if (ev.key == UiKey::Tab) {
            focus_.cycleFocus(tree_, ev.shiftHeld);
            emitSound(names().focus, focus_.focusedWidget());
            return true;
        }
        if (ev.key == UiKey::Escape && dragDrop_.isDragging()) {
            dragDrop_.cancel(tree_);
            return true;
        }
        if (const WidgetNode* n = tree_.get(foc); n && n->kind == WidgetKind::TextInput) {
            if (handleTextInputKey(foc, ev)) {
                return true;
            }
        }
        if (ev.key == UiKey::Up) return focus_.navigate(tree_, UiNavDirection::Up).isValid();
        if (ev.key == UiKey::Down) return focus_.navigate(tree_, UiNavDirection::Down).isValid();
        if (ev.key == UiKey::Left) return focus_.navigate(tree_, UiNavDirection::Left).isValid();
        if (ev.key == UiKey::Right) return focus_.navigate(tree_, UiNavDirection::Right).isValid();
        if (ev.key == UiKey::Enter || ev.key == UiKey::Space) {
            return activateWidget(foc);
        }
        return false;
    }

    case UiInputEventKind::GamepadButtonDown: {
        switch (ev.gamepadButton) {
        case UiGamepadButton::DpadUp:
            focus_.navigate(tree_, UiNavDirection::Up);
            emitSound(names().focus, focus_.focusedWidget());
            return true;
        case UiGamepadButton::DpadDown:
            focus_.navigate(tree_, UiNavDirection::Down);
            emitSound(names().focus, focus_.focusedWidget());
            return true;
        case UiGamepadButton::DpadLeft:
            focus_.navigate(tree_, UiNavDirection::Left);
            emitSound(names().focus, focus_.focusedWidget());
            return true;
        case UiGamepadButton::DpadRight:
            focus_.navigate(tree_, UiNavDirection::Right);
            emitSound(names().focus, focus_.focusedWidget());
            return true;
        case UiGamepadButton::Accept:
            return activateWidget(focus_.focusedWidget());
        case UiGamepadButton::Cancel:
            emitSound(names().cancel, focus_.focusedWidget());
            return true;
        default:
            return false;
        }
    }

    case UiInputEventKind::GamepadAxis: {
        const WidgetId prev = focus_.focusedWidget();
        const WidgetId next = focus_.handleStick(tree_, ev.delta, lastDt_ > 0.0f ? lastDt_ : (1.0f / 60.0f));
        if (next != prev) {
            emitSound(names().focus, next);
            return true;
        }
        return false;
    }

    default:
        return false;
    }
}

void UiContext::setMaxDeltaTime(f32 maxDt) noexcept {
    if (maxDt > 0.0f && std::isfinite(maxDt)) {
        maxDt_ = maxDt;
    }
}

f32 UiContext::sanitizeDeltaTime(f32 dt) const noexcept {
    if (!(dt > 0.0f) || !std::isfinite(dt)) {
        return 0.0f; // NaN / inf / negative: time does not move
    }
    return dt < maxDt_ ? dt : maxDt_;
}

void UiContext::tickAnimations(f32 dt) noexcept {
    CYV_TRACE_SCOPE("CyVitryx.UiContext.tickAnimations");
    const f32 safeDt = sanitizeDeltaTime(dt);
    const StyleSheet* sheet = &theme_.styleSheet();
    if (accessibility_.reducedMotion) {
        // Accessibility: no motion. Finite animations jump to their end state, endless loops are frozen.
        timelines_.finishAll(tree_);
        springs_.settleAll(tree_);
        stateTransitions_.settleAll(tree_, sheet);
        focus_.tickFocusRing(1.0f, tree_); // critically damped: one long step converges immediately
        return;
    }
    timelines_.tick(safeDt, tree_);
    springs_.tick(safeDt, tree_);
    stateTransitions_.tick(safeDt, tree_, sheet);
    focus_.tickFocusRing(safeDt, tree_);
}

void UiContext::update(f32 dt) {
    CYV_TRACE_SCOPE("CyVitryx.UiContext.update");
    CYV_TRACE_COUNTER_SET(kWidgets, static_cast<i64>(tree_.widgetCount()));
    const f32 safeDt = sanitizeDeltaTime(dt);
    lastDt_ = safeDt;
    elapsedTime_ += static_cast<f64>(safeDt);
    ++frameIndex_;

    // Destroy an interrupted drag's ghost and fire its deferred onCancel even without a new pointer event.
    dragDrop_.flushDeferred(tree_);
    tickAnimations(safeDt);
    (void)dataContext_.applyBindings(tree_, false);
    tree_.resolveStyles(theme_.styleSheet(), &materials_);
    layout_.layout(tree_, metrics_);
}

void UiContext::buildDrawList(UiDrawList& outList) {
    CYV_TRACE_SCOPE("CyVitryx.UiContext.buildDrawList");
    DrawBuildContext ctx{};
    ctx.metrics = metrics_;
    ctx.elapsedTime = static_cast<f32>(std::fmod(elapsedTime_, kShaderTimeWrapSec));
    ctx.deltaTime = lastDt_;
    ctx.frameIndex = frameIndex_;
    ctx.colorblindMode = accessibility_.colorblindMode;
    ctx.highContrast = accessibility_.highContrast;
    ctx.reducedMotion = accessibility_.reducedMotion;
    ctx.fontAtlas = fontAtlas_;

    drawBuilder_.build(tree_, ctx, outList);

    // Emit animated gamepad/keyboard focus ring overlay when active (zero allocations when capacity reserved)
    if (focus_.focusRingVisible() && activeDevice_ != UiInputDevice::Touch) {
        const Rect2f rr = focus_.focusRingRect().expand(3.0f);
        gpu::GpuUiPrimitive ring{};
        ring.rect = {rr.x, rr.y, rr.width, rr.height};
        ring.uvRect = {0.0f, 0.0f, 1.0f, 1.0f};
        ring.cornerRadii = {8.0f, 8.0f, 8.0f, 8.0f};
        ring.fillColor = {0.0f, 0.0f, 0.0f, 0.0f};
        ring.borderColor = accessibility_.highContrast ? gpu::float4{1.0f, 1.0f, 0.0f, 1.0f}
                                                       : gpu::float4{0.25f, 0.85f, 1.0f, 0.95f};
        ring.params0 = {2.5f, 0.0f, 0.0f, 0.0f};
        ring.params1 = {1.0f, 2.0f, 0.0f, 0.0f};
        ring.transform0 = {1.0f, 0.0f, 0.0f, 1.0f};
        ring.transform1 = {0.0f, 0.0f, 0.0f, 0.0f}; // world transform: identity, zw = translation
        ring.meta0 = {gpu::CYV_PRIM_ROUNDED_RECT, gpu::CYV_INVALID_INDEX, gpu::CYV_INVALID_INDEX, 0u};
        ring.flags0 = {gpu::CYV_PRIM_FLAG_HAS_BORDER, static_cast<u32>(UiLayer::Overlay), 0u, 0u};

        ring.bounds = computePrimitiveBounds(ring);

        const u32 idx = static_cast<u32>(outList.primitives.size());
        outList.primitives.push_back(ring);
        UiDrawBatch batch{};
        batch.firstPrimitive = idx;
        batch.primitiveCount = 1;
        batch.layer = UiLayer::Overlay;
        outList.batches.push_back(batch);
    }
    CYV_TRACE_COUNTER_SET(kPrimitives, static_cast<i64>(outList.primitives.size()));
    CYV_TRACE_COUNTER_SET(kBatches, static_cast<i64>(outList.batches.size()));
    CYV_TRACE_COUNTER_SET(kClips, static_cast<i64>(outList.clipRects.size()));
    CYV_TRACE_COUNTER_SET(kMaterials, static_cast<i64>(outList.materials.size()));
    CYV_TRACE_COUNTER_SET(kBackdrops, static_cast<i64>(outList.backdropPasses.size()));
}

} // namespace cyvitryx
