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

// Reentrancy contract: a listener may call set(), subscribe() or unsubscribe() (including on itself) on the same
// Observable. Listeners added during a dispatch are not invoked by that dispatch; listeners removed during a
// dispatch are skipped from then on and physically erased once the outermost dispatch returns.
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
        DispatchScope scope(*this);
        // Index loop over a frozen size: listeners_ never grows or shrinks while dispatching (adds are staged in
        // pending_, removals are deferred), so the std::function being invoked is never moved or destroyed.
        const usize count = listeners_.size();
        for (usize i = 0; i < count; ++i) {
            if (listeners_[i].id != 0 && listeners_[i].callback) {
                listeners_[i].callback(value_);
            }
        }
    }

    SubscriptionId subscribe(Listener fn, bool invokeImmediately = false) {
        const SubscriptionId id = nextId_++;
        if (dispatchDepth_ > 0) {
            if (invokeImmediately && fn) {
                Listener first = fn; // invoked from a copy: pending_ may grow during the call
                pending_.push_back({id, std::move(fn)});
                first(value_);
            } else {
                pending_.push_back({id, std::move(fn)});
            }
            return id;
        }
        listeners_.push_back({id, std::move(fn)});
        if (invokeImmediately) {
            const usize index = listeners_.size() - 1;
            DispatchScope scope(*this);
            if (listeners_[index].callback) {
                listeners_[index].callback(value_);
            }
        }
        return id;
    }

    bool unsubscribe(SubscriptionId id) noexcept {
        if (id == 0) {
            return false;
        }
        for (usize i = 0; i < pending_.size(); ++i) {
            if (pending_[i].id == id) {
                pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
                return true;
            }
        }
        for (usize i = 0; i < listeners_.size(); ++i) {
            if (listeners_[i].id == id) {
                if (dispatchDepth_ > 0) {
                    listeners_[i].id = 0; // tombstone: the callback may be executing right now
                    hasTombstones_ = true;
                } else {
                    listeners_.erase(listeners_.begin() + static_cast<std::ptrdiff_t>(i));
                }
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] usize subscriberCount() const noexcept {
        usize live = pending_.size();
        for (const auto& e : listeners_) {
            if (e.id != 0) ++live;
        }
        return live;
    }

private:
    struct Entry {
        SubscriptionId id = 0; // 0 = removed during a dispatch (tombstone)
        Listener callback;
    };

    struct DispatchScope {
        Observable& self;
        explicit DispatchScope(Observable& o) noexcept : self(o) { ++self.dispatchDepth_; }
        ~DispatchScope() {
            if (--self.dispatchDepth_ == 0) {
                self.flushDeferred();
            }
        }
        DispatchScope(const DispatchScope&) = delete;
        DispatchScope& operator=(const DispatchScope&) = delete;
    };

    void flushDeferred() {
        if (hasTombstones_) {
            std::erase_if(listeners_, [](const Entry& e) { return e.id == 0; });
            hasTombstones_ = false;
        }
        if (!pending_.empty()) {
            for (auto& e : pending_) {
                listeners_.push_back(std::move(e));
            }
            pending_.clear();
        }
    }

    T value_{};
    SubscriptionId nextId_ = 1;
    u32 dispatchDepth_ = 0;
    bool hasTombstones_ = false;
    std::vector<Entry> listeners_;
    std::vector<Entry> pending_;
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

    // Pushes the values of changed keys (and newly registered bindings) into `tree`; `forceAll` re-applies every
    // binding. Bindings whose widget no longer exists in `tree` are purged. Returns the number of bindings applied.
    // Cost is O(affected bindings), independent of the total binding count.
    u32 applyBindings(WidgetTree& tree, bool forceAll = false);

    [[nodiscard]] usize bindingCount() const noexcept { return bindings_.size(); }

private:
    struct KeySlot {
        std::string key;
        BindingValue value{};
        bool hasValue = false;
        bool dirty = false;
        std::vector<u32> bindings; // indices into bindings_
    };

    u32 slotFor(std::string_view key);
    void rebuildBindingIndex();
    void compactBindings(const std::function<bool(const WidgetBinding&)>& shouldRemove);
    void purgeBindings(const WidgetTree& tree);
    bool applySingle(WidgetTree& tree, const WidgetBinding& b, const BindingValue& val) const;

    cysokl::HashMap<std::string, u32> keyIndex_; // key -> index into slots_
    std::vector<KeySlot> slots_;
    std::vector<u32> dirtySlots_;   // each slot appears at most once (guarded by KeySlot::dirty)
    std::vector<WidgetBinding> bindings_;
    std::vector<u32> bindingSlot_;  // parallel to bindings_: slot index of each binding's sourceKey
    std::vector<u32> newBindings_;  // bindings registered since the last applyBindings
    std::vector<u32> scratch_;      // reused per applyBindings (no steady-state allocation)
};

} // namespace cyvitryx
