// CyVitryx - src/binding/DataBinding.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/binding/DataBinding.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <system_error>

namespace cyvitryx {

namespace {

// Shortest round-trip digits of `v`; fixed notation for decimal exponents in [-4, 15) (as "%g" with 15 digits
// did), scientific otherwise. 100000 -> "100000" (plain shortest to_chars would print "1e+05").
template <typename T>
void appendShortest(std::string& out, T v) {
    char buf[64];
    auto res = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::scientific);
    if (res.ec != std::errc{}) {
        return;
    }
    int exp10 = 0;
    const char* e = std::find(buf, res.ptr, 'e');
    if (e != res.ptr) {
        const char* digits = e + 1;
        if (digits < res.ptr && *digits == '+') {
            ++digits;
        }
        (void)std::from_chars(digits, res.ptr, exp10);
    }
    if (exp10 >= -4 && exp10 < 15) {
        const auto fixedRes = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed);
        if (fixedRes.ec == std::errc{}) {
            res = fixedRes;
        } else {
            res = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::scientific);
        }
    }
    out.append(buf, res.ptr);
}

// Locale-independent number formatting for UI text: shortest round-trip representation (0.82 -> "0.82",
// 82.0 -> "82", 0.001 -> "0.001", 1e-7 -> "1e-07"). Never "%.2f"-truncated, never "1,5".
// A value exactly representable as f32 (typically a widened f32: slider value, Vec2 component, 0.82f) is printed
// with the shortest f32 digits, so 0.82f shows "0.82" instead of its f64 expansion "0.819999992847443".
void appendNumber(std::string& out, f64 v) {
    if (std::isnan(v)) {
        out += "NaN";
        return;
    }
    if (std::isinf(v)) {
        out += v > 0.0 ? "Infinity" : "-Infinity";
        return;
    }
    const bool fitsF32 = std::fabs(v) <= static_cast<f64>(std::numeric_limits<f32>::max()) &&
                         static_cast<f64>(static_cast<f32>(v)) == v;
    if (fitsF32) {
        appendShortest(out, static_cast<f32>(v));
    } else {
        appendShortest(out, v);
    }
}

void appendFixed2(std::string& out, f32 v) {
    char buf[64];
    const auto res = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed, 2);
    if (res.ec == std::errc{}) {
        out.append(buf, res.ptr);
    } else {
        appendNumber(out, static_cast<f64>(v));
    }
}

} // namespace

std::string bindingValueToString(const BindingValue& val) {
    if (const auto* s = std::get_if<std::string>(&val)) {
        return *s;
    }
    if (const auto* b = std::get_if<bool>(&val)) {
        return *b ? "true" : "false";
    }
    if (const auto* i = std::get_if<i64>(&val)) {
        return std::to_string(*i);
    }
    std::string out;
    if (const auto* d = std::get_if<f64>(&val)) {
        appendNumber(out, *d);
    } else if (const auto* c = std::get_if<Color>(&val)) {
        out += "rgba(";
        appendFixed2(out, c->r);
        out.push_back(',');
        appendFixed2(out, c->g);
        out.push_back(',');
        appendFixed2(out, c->b);
        out.push_back(',');
        appendFixed2(out, c->a);
        out.push_back(')');
    } else if (const auto* v = std::get_if<Vec2>(&val)) {
        out.push_back('(');
        appendNumber(out, static_cast<f64>(v->x));
        out += ", ";
        appendNumber(out, static_cast<f64>(v->y));
        out.push_back(')');
    }
    return out;
}

f32 bindingValueToFloat(const BindingValue& val, f32 fallback) noexcept {
    if (const auto* d = std::get_if<f64>(&val)) return static_cast<f32>(*d);
    if (const auto* i = std::get_if<i64>(&val)) return static_cast<f32>(*i);
    if (const auto* b = std::get_if<bool>(&val)) return *b ? 1.0f : 0.0f;
    return fallback;
}

bool bindingValueToBool(const BindingValue& val, bool fallback) noexcept {
    if (const auto* b = std::get_if<bool>(&val)) return *b;
    if (const auto* i = std::get_if<i64>(&val)) return *i != 0;
    if (const auto* d = std::get_if<f64>(&val)) return *d != 0.0;
    if (const auto* s = std::get_if<std::string>(&val)) return !s->empty() && *s != "false" && *s != "0";
    return fallback;
}

u32 DataContext::slotFor(std::string_view key) {
    if (const u32* idx = keyIndex_.find(key)) {
        return *idx;
    }
    const u32 idx = static_cast<u32>(slots_.size());
    slots_.push_back(KeySlot{std::string(key), BindingValue{}, false, false, {}});
    keyIndex_.insert(std::string(key), idx);
    return idx;
}

void DataContext::setValue(std::string_view key, BindingValue value) {
    KeySlot& slot = slots_[slotFor(key)];
    if (slot.hasValue && slot.value == value) {
        return;
    }
    slot.value = std::move(value);
    slot.hasValue = true;
    if (!slot.dirty) { // dedupe: a key changed N times per frame is applied once
        slot.dirty = true;
        dirtySlots_.push_back(static_cast<u32>(&slot - slots_.data()));
    }
}

const BindingValue* DataContext::getValue(std::string_view key) const noexcept {
    if (const u32* idx = keyIndex_.find(key)) {
        const KeySlot& slot = slots_[*idx];
        return slot.hasValue ? &slot.value : nullptr;
    }
    return nullptr;
}

void DataContext::bind(WidgetBinding binding) {
    const u32 slot = slotFor(binding.sourceKey);
    const u32 index = static_cast<u32>(bindings_.size());
    bindings_.push_back(std::move(binding));
    bindingSlot_.push_back(slot);
    slots_[slot].bindings.push_back(index);
    newBindings_.push_back(index);
}

void DataContext::rebuildBindingIndex() {
    for (KeySlot& slot : slots_) {
        slot.bindings.clear();
    }
    bindingSlot_.resize(bindings_.size());
    for (usize i = 0; i < bindings_.size(); ++i) {
        const u32 slot = slotFor(bindings_[i].sourceKey);
        bindingSlot_[i] = slot;
        slots_[slot].bindings.push_back(static_cast<u32>(i));
    }
    // Indices of not-yet-applied bindings are stale after compaction: callers convert them into dirty keys first.
    newBindings_.clear();
}

void DataContext::compactBindings(const std::function<bool(const WidgetBinding&)>& shouldRemove) {
    // Not-yet-applied bindings that survive keep their first application: their indices become stale after the
    // compaction, so their keys are marked dirty instead (re-applying the other bindings of a key is idempotent).
    for (u32 b : newBindings_) {
        if (b < bindings_.size() && !shouldRemove(bindings_[b])) {
            KeySlot& slot = slots_[bindingSlot_[b]];
            if (!slot.dirty) {
                slot.dirty = true;
                dirtySlots_.push_back(bindingSlot_[b]);
            }
        }
    }
    bindings_.erase(std::remove_if(bindings_.begin(), bindings_.end(), shouldRemove), bindings_.end());
    rebuildBindingIndex();
}

void DataContext::unbindWidget(WidgetId widget) {
    auto matches = [widget](const WidgetBinding& b) { return b.widget == widget; };
    if (std::any_of(bindings_.begin(), bindings_.end(), matches)) {
        compactBindings(matches);
    }
}

void DataContext::purgeBindings(const WidgetTree& tree) {
    compactBindings([&tree](const WidgetBinding& b) { return !tree.isAlive(b.widget); });
}

bool DataContext::applySingle(WidgetTree& tree, const WidgetBinding& b, const BindingValue& val) const {
    WidgetNode* n = tree.get(b.widget);
    if (!n) {
        return false;
    }
    switch (b.target) {
    case WidgetBindTarget::Text: {
        std::string str = bindingValueToString(val);
        if (!b.formatTemplate.empty()) {
            const usize pos = b.formatTemplate.find("{}");
            if (pos != std::string::npos) {
                str = b.formatTemplate.substr(0, pos) + str + b.formatTemplate.substr(pos + 2);
            }
        }
        if (n->payload.text != str) {
            n->payload.text = std::move(str);
            tree.markDirty(b.widget, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
        }
        break;
    }
    case WidgetBindTarget::NumericValue: {
        const f32 v = bindingValueToFloat(val, n->payload.value);
        if (n->payload.value != v) {
            n->payload.value = v;
            tree.markDirty(b.widget, WidgetDirtyFlags::Visual);
        }
        break;
    }
    case WidgetBindTarget::Checked: {
        const bool ck = bindingValueToBool(val, n->payload.checked);
        n->payload.checked = ck;
        if (ck) {
            n->state |= UiStateFlags::Checked;
        } else {
            n->state = static_cast<UiStateFlags>(static_cast<u32>(n->state) & ~static_cast<u32>(UiStateFlags::Checked));
        }
        tree.markDirty(b.widget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        break;
    }
    case WidgetBindTarget::Visible: {
        const Visibility vis = bindingValueToBool(val, true) ? Visibility::Visible : Visibility::Collapsed;
        if (n->inlineStyle.visibility != vis || !cysokl::hasAny(n->inlineStyle.mask, StylePropBit::Visibility)) {
            n->inlineStyle.setVisibility(vis);
            tree.markDirty(b.widget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout);
        }
        break;
    }
    case WidgetBindTarget::Opacity: {
        n->inlineStyle.setOpacity(cyskalyr::saturate(bindingValueToFloat(val, 1.0f)));
        tree.markDirty(b.widget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        break;
    }
    case WidgetBindTarget::BackgroundColor: {
        if (const auto* c = std::get_if<Color>(&val)) {
            n->inlineStyle.setBackground(*c);
            tree.markDirty(b.widget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        }
        break;
    }
    case WidgetBindTarget::TextColor: {
        if (const auto* c = std::get_if<Color>(&val)) {
            n->inlineStyle.setTextColor(*c);
            tree.markDirty(b.widget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        }
        break;
    }
    case WidgetBindTarget::MaterialScalar: {
        if (!b.materialParamName.empty()) {
            n->material.setScalar(Name(b.materialParamName), bindingValueToFloat(val, 0.0f));
            tree.markDirty(b.widget, WidgetDirtyFlags::Visual);
        }
        break;
    }
    case WidgetBindTarget::MaterialColor: {
        if (!b.materialParamName.empty()) {
            if (const auto* c = std::get_if<Color>(&val)) {
                n->material.setColor(Name(b.materialParamName), *c);
                tree.markDirty(b.widget, WidgetDirtyFlags::Visual);
            }
        }
        break;
    }
    }
    return true;
}

u32 DataContext::applyBindings(WidgetTree& tree, bool forceAll) {
    CYV_TRACE_SCOPE("CyVitryx.DataContext.applyBindings");
    // Collect affected binding indices: O(dirty keys + their bindings), no string comparisons.
    scratch_.clear();
    if (forceAll) {
        scratch_.resize(bindings_.size());
        for (usize i = 0; i < bindings_.size(); ++i) {
            scratch_[i] = static_cast<u32>(i);
        }
    } else {
        for (u32 slotIdx : dirtySlots_) {
            const KeySlot& slot = slots_[slotIdx];
            scratch_.insert(scratch_.end(), slot.bindings.begin(), slot.bindings.end());
        }
        scratch_.insert(scratch_.end(), newBindings_.begin(), newBindings_.end());
        // Deterministic registration order, each binding at most once.
        std::sort(scratch_.begin(), scratch_.end());
        scratch_.erase(std::unique(scratch_.begin(), scratch_.end()), scratch_.end());
    }
    for (u32 slotIdx : dirtySlots_) {
        slots_[slotIdx].dirty = false;
    }
    dirtySlots_.clear();
    newBindings_.clear();

    u32 count = 0;
    bool sawDeadWidget = false;
    for (u32 bi : scratch_) {
        const KeySlot& slot = slots_[bindingSlot_[bi]];
        if (!slot.hasValue) {
            continue;
        }
        if (applySingle(tree, bindings_[bi], slot.value)) {
            ++count;
        } else {
            sawDeadWidget = true;
        }
    }
    // Bindings to destroyed widgets would otherwise accumulate forever.
    if (sawDeadWidget) {
        purgeBindings(tree);
    }
    return count;
}

} // namespace cyvitryx
