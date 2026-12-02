// CyVitryx - input/PromptProvider.h
// Device-aware button prompt resolution interface (ready for CyPylor::PromptResolver).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"

#include <cysokl/containers/HashMap.h>
#include <string>

namespace cyvitryx {

enum class UiInputDevice : u8 {
    KeyboardMouse = 0,
    GamepadXbox = 1,
    GamepadPlayStation = 2,
    GamepadSwitch = 3,
    Touch = 4,
};

struct UiPromptGlyph {
    Name action{};
    UiInputDevice device = UiInputDevice::KeyboardMouse;
    std::string label; // e.g. "[E]", "(A)", "(Cross)", "(B)"
    TextureId iconTexture{};
    Rect2f iconUv{0.0f, 0.0f, 1.0f, 1.0f};
};

class IPromptProvider {
public:
    virtual ~IPromptProvider() = default;
    [[nodiscard]] virtual bool resolvePrompt(Name action, UiInputDevice device, UiPromptGlyph& outGlyph) const = 0;
};

// Built-in default prompt table covering standard UI navigation actions across KB/M, Xbox, PS, Switch.
class DefaultPromptProvider final : public IPromptProvider {
public:
    DefaultPromptProvider();
    void registerPrompt(Name action, UiInputDevice device, UiPromptGlyph glyph);
    [[nodiscard]] bool resolvePrompt(Name action, UiInputDevice device, UiPromptGlyph& outGlyph) const override;

private:
    struct Key {
        Name action{};
        UiInputDevice device = UiInputDevice::KeyboardMouse;
        [[nodiscard]] u64 hash() const noexcept {
            return cysokl::hashCombine(action.hash(), static_cast<u64>(device));
        }
        friend bool operator==(const Key&, const Key&) noexcept = default;
    };
    cysokl::HashMap<Key, UiPromptGlyph> table_;
};

} // namespace cyvitryx
