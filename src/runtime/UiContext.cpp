// CyVitryx - src/runtime/UiContext.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/runtime/UiContext.h"
#include "cyvitryx/widgets/Containers.h"
#include "cyvitryx/widgets/Controls.h"

#include <cyskalyr/core/Scalar.h>

namespace cyvitryx {

UiContext::UiContext() : theme_(Theme::createDefaultDark()) {}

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

void UiContext::updateHoveredWidget(WidgetId nextHover) noexcept {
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
            emitSound(Name("ui.hover"), hoveredWidget_);
        }
    }
}

bool UiContext::pushInput(const UiInputEvent& ev) {
    activeDevice_ = ev.device;

    switch (ev.kind) {
    case UiInputEventKind::PointerMove:
    case UiInputEventKind::TouchMove: {
        dragDrop_.updatePointer(tree_, ev.position);
        const WidgetId hit = editor_.hitTest(tree_, ev.position);
        updateHoveredWidget(hit);
        // Active slider drag
        if (pressedWidget_.isValid()) {
            if (WidgetNode* n = tree_.get(pressedWidget_); n && n->kind == WidgetKind::Slider) {
                const f32 t = (n->layoutRect.width > 0.0f)
                                  ? cyskalyr::saturate((ev.position.x - n->layoutRect.x) / n->layoutRect.width)
                                  : 0.0f;
                widgets::setSliderFromNormalized(tree_, pressedWidget_, t);
                if (callbacks_.onValueChanged) callbacks_.onValueChanged(pressedWidget_, n->payload.value);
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
            p.payloadType = !n->payload.dragType.empty() ? Name(n->payload.dragType) : Name("UiWidget");
            p.itemId = n->userTag;
            p.label = n->payload.text.empty() ? n->name : n->payload.text;
            p.sourceWidget = hit;
            dragDrop_.beginPotentialDrag(tree_, hit, ev.position, std::move(p));
        }
        if (n->kind == WidgetKind::Slider && n->layoutRect.width > 0.0f) {
            const f32 t = cyskalyr::saturate((ev.position.x - n->layoutRect.x) / n->layoutRect.width);
            widgets::setSliderFromNormalized(tree_, hit, t);
            if (callbacks_.onValueChanged) callbacks_.onValueChanged(hit, n->payload.value);
        }
        return true;
    }

    case UiInputEventKind::PointerUp:
    case UiInputEventKind::TouchUp: {
        if (dragDrop_.isDragging()) {
            dragDrop_.commitDrop(tree_);
        } else if (dragDrop_.phase() == DragPhase::Pending) {
            dragDrop_.cancel(tree_);
        }
        const WidgetId released = pressedWidget_;
        pressedWidget_ = WidgetId::invalid();
        if (WidgetNode* n = tree_.get(released)) {
            n->state = static_cast<UiStateFlags>(static_cast<u32>(n->state) & ~static_cast<u32>(UiStateFlags::Pressed));
            tree_.markDirty(released, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
            const WidgetId hit = editor_.hitTest(tree_, ev.position);
            if (hit == released && !cysokl::hasAny(n->state, UiStateFlags::Disabled)) {
                emitSound(Name("ui.click"), released);
                if (n->kind == WidgetKind::Toggle) {
                    const bool next = widgets::toggleFlip(tree_, released);
                    if (callbacks_.onToggleChanged) callbacks_.onToggleChanged(released, next);
                } else if (n->kind == WidgetKind::Dropdown) {
                    widgets::dropdownSetOpen(tree_, released, !n->payload.dropdownOpen);
                }
                if (callbacks_.onClick) callbacks_.onClick(released);
            }
            return true;
        }
        return false;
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
        if (WidgetNode* n = tree_.get(foc); n && n->kind == WidgetKind::TextInput) {
            widgets::textInputInsertUtf8(tree_, foc, ev.utf8Text);
            if (callbacks_.onTextChanged) callbacks_.onTextChanged(foc, n->payload.text);
            return true;
        }
        return false;
    }

    case UiInputEventKind::KeyDown: {
        const WidgetId foc = focus_.focusedWidget();
        if (ev.key == UiKey::Tab) {
            focus_.cycleFocus(tree_, ev.shiftHeld);
            emitSound(Name("ui.focus"), focus_.focusedWidget());
            return true;
        }
        if (ev.key == UiKey::Escape && dragDrop_.isDragging()) {
            dragDrop_.cancel(tree_);
            return true;
        }
        if (WidgetNode* n = tree_.get(foc); n && n->kind == WidgetKind::TextInput) {
            if (ev.key == UiKey::Backspace) {
                widgets::textInputBackspace(tree_, foc);
                if (callbacks_.onTextChanged) callbacks_.onTextChanged(foc, n->payload.text);
                return true;
            }
            if (ev.key == UiKey::Delete) {
                widgets::textInputDelete(tree_, foc);
                if (callbacks_.onTextChanged) callbacks_.onTextChanged(foc, n->payload.text);
                return true;
            }
        }
        if (ev.key == UiKey::Up) return focus_.navigate(tree_, UiNavDirection::Up).isValid();
        if (ev.key == UiKey::Down) return focus_.navigate(tree_, UiNavDirection::Down).isValid();
        if (ev.key == UiKey::Left) return focus_.navigate(tree_, UiNavDirection::Left).isValid();
        if (ev.key == UiKey::Right) return focus_.navigate(tree_, UiNavDirection::Right).isValid();
        if ((ev.key == UiKey::Enter || ev.key == UiKey::Space) && foc.isValid()) {
            emitSound(Name("ui.click"), foc);
            if (WidgetNode* n = tree_.get(foc); n && n->kind == WidgetKind::Toggle) {
                const bool next = widgets::toggleFlip(tree_, foc);
                if (callbacks_.onToggleChanged) callbacks_.onToggleChanged(foc, next);
            }
            if (callbacks_.onClick) callbacks_.onClick(foc);
            return true;
        }
        return false;
    }

    case UiInputEventKind::GamepadButtonDown: {
        switch (ev.gamepadButton) {
        case UiGamepadButton::DpadUp:
            focus_.navigate(tree_, UiNavDirection::Up);
            emitSound(Name("ui.focus"), focus_.focusedWidget());
            return true;
        case UiGamepadButton::DpadDown:
            focus_.navigate(tree_, UiNavDirection::Down);
            emitSound(Name("ui.focus"), focus_.focusedWidget());
            return true;
        case UiGamepadButton::DpadLeft:
            focus_.navigate(tree_, UiNavDirection::Left);
            emitSound(Name("ui.focus"), focus_.focusedWidget());
            return true;
        case UiGamepadButton::DpadRight:
            focus_.navigate(tree_, UiNavDirection::Right);
            emitSound(Name("ui.focus"), focus_.focusedWidget());
            return true;
        case UiGamepadButton::Accept: {
            const WidgetId foc = focus_.focusedWidget();
            if (foc.isValid()) {
                emitSound(Name("ui.click"), foc);
                if (callbacks_.onClick) callbacks_.onClick(foc);
                return true;
            }
            return false;
        }
        case UiGamepadButton::Cancel:
            emitSound(Name("ui.cancel"), focus_.focusedWidget());
            return true;
        default:
            return false;
        }
    }

    case UiInputEventKind::GamepadAxis: {
        const WidgetId prev = focus_.focusedWidget();
        const WidgetId next = focus_.handleStick(tree_, ev.delta, lastDt_ > 0.0f ? lastDt_ : (1.0f / 60.0f));
        if (next != prev) {
            emitSound(Name("ui.focus"), next);
            return true;
        }
        return false;
    }

    default:
        return false;
    }
}

void UiContext::tickAnimations(f32 dt) noexcept {
    const f32 effectiveDt = accessibility_.reducedMotion ? (dt * 4.0f) : dt;
    timelines_.tick(effectiveDt, tree_);
    springs_.tick(effectiveDt, tree_);
    stateTransitions_.tick(effectiveDt, tree_);
    focus_.tickFocusRing(effectiveDt, tree_);
}

void UiContext::update(f32 dt) {
    lastDt_ = dt;
    elapsedTime_ += dt;
    ++frameIndex_;

    tickAnimations(dt);
    (void)dataContext_.applyBindings(tree_, false);
    tree_.resolveStyles(theme_.styleSheet(), &materials_);
    layout_.layout(tree_, metrics_);
}

void UiContext::buildDrawList(UiDrawList& outList) {
    DrawBuildContext ctx{};
    ctx.metrics = metrics_;
    ctx.elapsedTime = elapsedTime_;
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
        ring.transform1 = {0.5f, 0.5f, 0.0f, 0.0f};
        ring.meta0 = {gpu::CYV_PRIM_ROUNDED_RECT, gpu::CYV_INVALID_INDEX, gpu::CYV_INVALID_INDEX, 0u};
        ring.flags0 = {gpu::CYV_PRIM_FLAG_HAS_BORDER, static_cast<u32>(UiLayer::Overlay), 0u, 0u};

        const u32 idx = static_cast<u32>(outList.primitives.size());
        outList.primitives.push_back(ring);
        UiDrawBatch batch{};
        batch.firstPrimitive = idx;
        batch.primitiveCount = 1;
        batch.layer = UiLayer::Overlay;
        outList.batches.push_back(batch);
    }
}

} // namespace cyvitryx
