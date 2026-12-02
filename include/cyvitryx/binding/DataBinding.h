// CyVitryx - binding/DataBinding.h
// Reactive MVVM Observable<T>, BindingValue, and DataContext with automatic WidgetTree propagation.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/widgets/Widget.h"

#include <cysokl/containers/HashMap.h>
#include <functional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace cyvitryx {

using SubscriptionId = u64;

template <typename T>
class Observable {
public:
    using Listener = std::function<void(const T&)>;

    Observable() = default;
    explicit Observable(T initial) : value_(std::move(initial)) {}

    [[nodiscard]] const T& get() const noexcept { return value_; }

    void set(T next) {
        if (value_ == next) {
            return;
        }
        value_ = std::move(next);
        for (const auto& entry : listeners_) {
            if (entry.callback) {
                entry.callback(value_);
            }
        }
    }

    SubscriptionId subscribe(Listener fn, bool invokeImmediately = false) {
        const SubscriptionId id = nextId_++;
        listeners_.push_back({id, std::move(fn)});
        if (invokeImmediately && listeners_.back().callback) {
            listeners_.back().callback(value_);
        }
        return id;
    }

    bool unsubscribe(SubscriptionId id) noexcept {
        for (usize i = 0; i < listeners_.size(); ++i) {
            if (listeners_[i].id == id) {
                listeners_.erase(listeners_.begin() + static_cast<std::ptrdiff_t>(i));
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] usize subscriberCount() const noexcept { return listeners_.size(); }

private:
    struct Entry {
        SubscriptionId id = 0;
        Listener callback;
    };
    T value_{};
    SubscriptionId nextId_ = 1;
    std::vector<Entry> listeners_;
};

using BindingValue = std::variant<std::monostate, bool, i64, f64, std::string, Color, Vec2>;

[[nodiscard]] std::string bindingValueToString(const BindingValue& val);
[[nodiscard]] f32 bindingValueToFloat(const BindingValue& val, f32 fallback = 0.0f) noexcept;
[[nodiscard]] bool bindingValueToBool(const BindingValue& val, bool fallback = false) noexcept;

enum class WidgetBindTarget : u8 {
    Text = 0,          // payload.text (supports format template like "HP: {} / 100")
    NumericValue = 1,  // payload.value (Slider, ProgressBar, RadialGauge)
    Checked = 2,       // payload.checked + Checked state flag
    Visible = 3,       // visibility (true -> Visible, false -> Collapsed)
    Opacity = 4,       // inlineStyle.opacity
    BackgroundColor = 5,
    TextColor = 6,
    MaterialScalar = 7, // material scalar uniform named by `materialParamName`
    MaterialColor = 8,  // material vec4/color uniform named by `materialParamName`
};

struct WidgetBinding {
    WidgetId widget{};
    std::string sourceKey;
    WidgetBindTarget target = WidgetBindTarget::Text;
    std::string formatTemplate;    // e.g. "HP: {}%" (replaces "{}")
    std::string materialParamName; // for MaterialScalar / MaterialColor
};

class DataContext {
public:
    void setValue(std::string_view key, BindingValue value);
    void setBool(std::string_view key, bool v) { setValue(key, BindingValue{v}); }
    void setInt(std::string_view key, i64 v) { setValue(key, BindingValue{v}); }
    void setFloat(std::string_view key, f64 v) { setValue(key, BindingValue{v}); }
    void setString(std::string_view key, std::string v) { setValue(key, BindingValue{std::move(v)}); }
    void setColor(std::string_view key, Color v) { setValue(key, BindingValue{v}); }

    [[nodiscard]] const BindingValue* getValue(std::string_view key) const noexcept;

    // Registers a reactive MVVM binding between a DataContext key and a widget property.
    void bind(WidgetBinding binding);
    void unbindWidget(WidgetId widget);

    // Pushes changed keys (or all bindings on first call) into `tree`.
    u32 applyBindings(WidgetTree& tree, bool forceAll = false);

    [[nodiscard]] usize bindingCount() const noexcept { return bindings_.size(); }

private:
    void applySingle(WidgetTree& tree, const WidgetBinding& b, const BindingValue& val) const;

    cysokl::HashMap<std::string, BindingValue> values_;
    std::vector<std::string> dirtyKeys_;
    std::vector<WidgetBinding> bindings_;
};

} // namespace cyvitryx
