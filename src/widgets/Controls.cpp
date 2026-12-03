// CyVitryx - src/widgets/Controls.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/widgets/Controls.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <algorithm>

namespace cyvitryx::widgets {

WidgetId createText(WidgetTree& tree, WidgetId parent, std::string_view text, f32 fontSize, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Text, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.text = std::string(text);
        n->inlineStyle.setFont(FontId::invalid(), fontSize);
    }
    return id;
}

WidgetId createRichText(WidgetTree& tree, WidgetId parent, std::string_view markup, f32 fontSize,
                        std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::RichText, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.text = std::string(markup);
        n->inlineStyle.setFont(FontId::invalid(), fontSize);
    }
    return id;
}

WidgetId createImage(WidgetTree& tree, WidgetId parent, TextureId tex, Rect2f uv, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Image, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.textureId = tex;
        n->payload.uvRect = uv;
    }
    return id;
}

WidgetId createNineSlice(WidgetTree& tree, WidgetId parent, TextureId tex, Edges borders, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::NineSlice, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.textureId = tex;
        n->payload.nineSliceBorders = borders;
    }
    return id;
}

WidgetId createVectorShape(WidgetTree& tree, WidgetId parent, u32 shapeType, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::VectorShape, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.vectorShapeType = shapeType;
    }
    return id;
}

WidgetId createButton(WidgetTree& tree, WidgetId parent, std::string_view label, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Button, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.text = std::string(label);
        n->styleClasses.push_back(Name("button"));
        n->interactive = true;
        n->focusable = true;
    }
    return id;
}

WidgetId createToggle(WidgetTree& tree, WidgetId parent, bool initialChecked, std::string_view label,
                      std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Toggle, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.checked = initialChecked;
        n->payload.text = std::string(label);
        if (initialChecked) {
            n->state |= UiStateFlags::Checked;
        }
        n->interactive = true;
        n->focusable = true;
    }
    return id;
}

WidgetId createSlider(WidgetTree& tree, WidgetId parent, f32 minVal, f32 maxVal, f32 initialVal, f32 step,
                      std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Slider, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.minValue = minVal;
        n->payload.maxValue = maxVal > minVal ? maxVal : minVal + 1.0f;
        n->payload.step = step;
        n->interactive = true;
        n->focusable = true;
    }
    setSliderValue(tree, id, initialVal);
    return id;
}

WidgetId createProgressBar(WidgetTree& tree, WidgetId parent, f32 initialRatio, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::ProgressBar, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.minValue = 0.0f;
        n->payload.maxValue = 1.0f;
        n->payload.value = cyskalyr::saturate(initialRatio);
    }
    return id;
}

WidgetId createRadialGauge(WidgetTree& tree, WidgetId parent, f32 initialRatio, f32 ringThickness,
                           std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::RadialGauge, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.minValue = 0.0f;
        n->payload.maxValue = 1.0f;
        n->payload.value = cyskalyr::saturate(initialRatio);
        n->payload.ringThickness = ringThickness;
    }
    return id;
}

WidgetId createTextInput(WidgetTree& tree, WidgetId parent, std::string_view placeholder, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::TextInput, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.placeholder = std::string(placeholder);
        n->interactive = true;
        n->focusable = true;
    }
    return id;
}

WidgetId createDropdown(WidgetTree& tree, WidgetId parent, std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::Dropdown, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->interactive = true;
        n->focusable = true;
        n->payload.selectedIndex = -1;
    }
    return id;
}

WidgetId createViewportWidget(WidgetTree& tree, WidgetId parent, u32 viewportId, u32 textureSlot,
                              std::string_view name) {
    WidgetId id = tree.createWidget(WidgetKind::ViewportWidget, name, parent);
    if (WidgetNode* n = tree.get(id)) {
        n->payload.viewportId = viewportId;
        n->payload.viewportTextureSlot = textureSlot;
        n->interactive = true;
    }
    return id;
}

namespace {

[[nodiscard]] bool isUtf8Continuation(char c) noexcept { return (static_cast<u8>(c) & 0xC0u) == 0x80u; }

// Clamps a byte offset into [0, size] and moves it back onto a UTF-8 codepoint boundary.
[[nodiscard]] u32 clampToBoundary(const std::string& text, u32 offset) noexcept {
    u32 o = std::min(offset, static_cast<u32>(text.size()));
    while (o > 0 && o < text.size() && isUtf8Continuation(text[o])) {
        --o;
    }
    return o;
}

// Keeps cursor / selection valid after any external text change (setText, bindings, documents...).
void clampTextState(WidgetPayload& p) noexcept {
    p.cursorPos = clampToBoundary(p.text, p.cursorPos);
    p.selectionStart = clampToBoundary(p.text, p.selectionStart);
    p.selectionEnd = clampToBoundary(p.text, p.selectionEnd);
}

[[nodiscard]] usize countCodepoints(std::string_view s) noexcept {
    usize n = 0;
    for (const char c : s) {
        if (!isUtf8Continuation(c)) {
            ++n;
        }
    }
    return n;
}

// Byte length of the first `maxCodepoints` codepoints of `s` (never splits a multi-byte sequence).
[[nodiscard]] usize prefixBytesForCodepoints(std::string_view s, usize maxCodepoints) noexcept {
    usize seen = 0;
    for (usize i = 0; i < s.size(); ++i) {
        if (!isUtf8Continuation(s[i])) {
            if (seen == maxCodepoints) {
                return i;
            }
            ++seen;
        }
    }
    return s.size();
}

} // namespace

void setText(WidgetTree& tree, WidgetId id, std::string_view text) {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    if (n->payload.text != text) {
        n->payload.text.assign(text.data(), text.size());
        clampTextState(n->payload);
        tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    }
}

void setToggleChecked(WidgetTree& tree, WidgetId id, bool checked) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    n->payload.checked = checked;
    if (checked) {
        n->state |= UiStateFlags::Checked;
    } else {
        n->state = static_cast<UiStateFlags>(static_cast<u32>(n->state) & ~static_cast<u32>(UiStateFlags::Checked));
    }
    tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
}

bool toggleFlip(WidgetTree& tree, WidgetId id) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return false;
    const bool next = !n->payload.checked;
    setToggleChecked(tree, id, next);
    return next;
}

void setSliderValue(WidgetTree& tree, WidgetId id, f32 value) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    f32 v = cyskalyr::clamp(value, n->payload.minValue, n->payload.maxValue);
    if (n->payload.step > 0.0f) {
        const f32 steps = cyskalyr::round((v - n->payload.minValue) / n->payload.step);
        v = cyskalyr::clamp(n->payload.minValue + steps * n->payload.step, n->payload.minValue, n->payload.maxValue);
    }
    n->payload.value = v;
    tree.markDirty(id, WidgetDirtyFlags::Visual);
}

void setSliderFromNormalized(WidgetTree& tree, WidgetId id, f32 t01) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    const f32 t = cyskalyr::saturate(t01);
    setSliderValue(tree, id, n->payload.minValue + (n->payload.maxValue - n->payload.minValue) * t);
}

f32 sliderNormalizedValue(const WidgetTree& tree, WidgetId id) noexcept {
    const WidgetNode* n = tree.get(id);
    if (!n) return 0.0f;
    const f32 span = n->payload.maxValue - n->payload.minValue;
    if (!(span > 0.0f)) return 0.0f;
    return cyskalyr::saturate((n->payload.value - n->payload.minValue) / span);
}

void setProgress(WidgetTree& tree, WidgetId id, f32 ratio01) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    n->payload.value = cyskalyr::saturate(ratio01);
    tree.markDirty(id, WidgetDirtyFlags::Visual);
}

static void eraseSelectionIfAny(WidgetPayload& p) {
    clampTextState(p);
    const u32 lo = std::min(p.selectionStart, p.selectionEnd);
    const u32 hi = std::max(p.selectionStart, p.selectionEnd);
    if (hi > lo) {
        p.text.erase(lo, hi - lo);
        p.cursorPos = lo;
    }
    p.selectionStart = p.cursorPos;
    p.selectionEnd = p.cursorPos;
}

void textInputInsertUtf8(WidgetTree& tree, WidgetId id, std::string_view utf8) {
    WidgetNode* n = tree.get(id);
    if (!n || utf8.empty()) return;
    auto& p = n->payload;
    const usize sizeBefore = p.text.size();
    eraseSelectionIfAny(p);
    if (p.maxLength > 0) {
        // maxLength counts codepoints; truncation never cuts inside a UTF-8 sequence.
        const usize current = countCodepoints(p.text);
        const usize allowed = (p.maxLength > current) ? (p.maxLength - current) : 0;
        utf8 = utf8.substr(0, prefixBytesForCodepoints(utf8, allowed));
        if (utf8.empty()) {
            // Nothing fits, but a replaced selection was still erased: the text changed.
            if (p.text.size() != sizeBefore) {
                tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
            }
            return;
        }
    }
    p.text.insert(p.cursorPos, utf8.data(), utf8.size());
    p.cursorPos += static_cast<u32>(utf8.size());
    p.selectionStart = p.cursorPos;
    p.selectionEnd = p.cursorPos;
    tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
}

void textInputBackspace(WidgetTree& tree, WidgetId id) {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    auto& p = n->payload;
    clampTextState(p);
    if (p.selectionStart != p.selectionEnd) {
        eraseSelectionIfAny(p);
        tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
        return;
    }
    if (p.cursorPos == 0 || p.text.empty()) return;
    // Step back over UTF-8 continuation bytes (10xxxxxx)
    u32 prev = p.cursorPos - 1;
    while (prev > 0 && isUtf8Continuation(p.text[prev])) {
        --prev;
    }
    p.text.erase(prev, p.cursorPos - prev);
    p.cursorPos = prev;
    p.selectionStart = prev;
    p.selectionEnd = prev;
    tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
}

void textInputDelete(WidgetTree& tree, WidgetId id) {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    auto& p = n->payload;
    clampTextState(p);
    if (p.selectionStart != p.selectionEnd) {
        eraseSelectionIfAny(p);
        tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
        return;
    }
    if (p.cursorPos >= p.text.size()) return;
    u32 next = p.cursorPos + 1;
    while (next < p.text.size() && isUtf8Continuation(p.text[next])) {
        ++next;
    }
    p.text.erase(p.cursorPos, next - p.cursorPos);
    p.selectionStart = p.cursorPos;
    p.selectionEnd = p.cursorPos;
    tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
}

void textInputSetCursor(WidgetTree& tree, WidgetId id, u32 byteOffset) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    const u32 clamped = clampToBoundary(n->payload.text, byteOffset);
    n->payload.cursorPos = clamped;
    n->payload.selectionStart = clamped;
    n->payload.selectionEnd = clamped;
    tree.markDirty(id, WidgetDirtyFlags::Visual);
}

void textInputSelectAll(WidgetTree& tree, WidgetId id) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    n->payload.selectionStart = 0;
    n->payload.selectionEnd = static_cast<u32>(n->payload.text.size());
    n->payload.cursorPos = n->payload.selectionEnd;
    tree.markDirty(id, WidgetDirtyFlags::Visual);
}

void dropdownAddOption(WidgetTree& tree, WidgetId id, std::string_view label) {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    n->payload.options.emplace_back(label);
    if (n->payload.selectedIndex < 0) {
        n->payload.selectedIndex = 0;
        n->payload.text = n->payload.options[0];
        // The displayed label feeds the cached natural size (auto-width Dropdown): Layout, not just Visual.
        tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
        return;
    }
    tree.markDirty(id, WidgetDirtyFlags::Visual);
}

void dropdownSetSelected(WidgetTree& tree, WidgetId id, i32 index) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n || n->payload.options.empty()) return;
    const i32 clamped = cyskalyr::clamp(index, 0, static_cast<i32>(n->payload.options.size()) - 1);
    n->payload.selectedIndex = clamped;
    const bool labelChanged = n->payload.text != n->payload.options[static_cast<usize>(clamped)];
    n->payload.text = n->payload.options[static_cast<usize>(clamped)];
    n->payload.dropdownOpen = false;
    // A new label changes the natural size (auto-width Dropdown): Layout as well as Visual.
    tree.markDirty(id, labelChanged ? (WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual) : WidgetDirtyFlags::Visual);
}

void dropdownSetOpen(WidgetTree& tree, WidgetId id, bool open) noexcept {
    WidgetNode* n = tree.get(id);
    if (!n) return;
    n->payload.dropdownOpen = open;
    tree.markDirty(id, WidgetDirtyFlags::Visual);
}

} // namespace cyvitryx::widgets
