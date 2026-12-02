// CyVitryx - src/binding/DataBinding.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/binding/DataBinding.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cstdio>

namespace cyvitryx {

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
    if (const auto* d = std::get_if<f64>(&val)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.2f", *d);
        return std::string(buf);
    }
    if (const auto* c = std::get_if<Color>(&val)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "rgba(%.2f,%.2f,%.2f,%.2f)", c->r, c->g, c->b, c->a);
        return std::string(buf);
    }
    return {};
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

void DataContext::setValue(std::string_view key, BindingValue value) {
    if (BindingValue* existing = values_.find(key)) {
        if (*existing == value) {
            return;
        }
        *existing = std::move(value);
    } else {
        values_.insert(std::string(key), std::move(value));
    }
    dirtyKeys_.emplace_back(key);
}

const BindingValue* DataContext::getValue(std::string_view key) const noexcept { return values_.find(key); }

void DataContext::bind(WidgetBinding binding) {
    dirtyKeys_.push_back(binding.sourceKey);
    bindings_.push_back(std::move(binding));
}

void DataContext::unbindWidget(WidgetId widget) {
    bindings_.erase(std::remove_if(bindings_.begin(), bindings_.end(),
                                   [widget](const WidgetBinding& b) { return b.widget == widget; }),
                    bindings_.end());
}

void DataContext::applySingle(WidgetTree& tree, const WidgetBinding& b, const BindingValue& val) const {
    WidgetNode* n = tree.get(b.widget);
    if (!n) {
        return;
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
}

u32 DataContext::applyBindings(WidgetTree& tree, bool forceAll) {
    u32 count = 0;
    if (forceAll) {
        for (const auto& b : bindings_) {
            if (const BindingValue* v = getValue(b.sourceKey)) {
                applySingle(tree, b, *v);
                ++count;
            }
        }
        dirtyKeys_.clear();
        return count;
    }
    if (dirtyKeys_.empty()) {
        return 0;
    }
    for (const auto& b : bindings_) {
        const bool isDirty = std::find(dirtyKeys_.begin(), dirtyKeys_.end(), b.sourceKey) != dirtyKeys_.end();
        if (!isDirty) continue;
        if (const BindingValue* v = getValue(b.sourceKey)) {
            applySingle(tree, b, *v);
            ++count;
        }
    }
    dirtyKeys_.clear();
    return count;
}

} // namespace cyvitryx
