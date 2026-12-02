// CyVitryx - input/UiInput.h
// Backend-agnostic input events: Pointer, Keyboard, UTF-8 Text/IME, Gamepad, Touch.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/input/PromptProvider.h"

#include <string>

namespace cyvitryx {

enum class UiInputEventKind : u8 {
    PointerMove = 0,
    PointerDown = 1,
    PointerUp = 2,
    Scroll = 3,
    KeyDown = 4,
    KeyUp = 5,
    TextCommit = 6, // UTF-8 committed text (or IME commit)
    ImePreedit = 7, // Active IME composition string
    GamepadButtonDown = 8,
    GamepadButtonUp = 9,
    GamepadAxis = 10,
    TouchDown = 11,
    TouchMove = 12,
    TouchUp = 13,
};

enum class UiNavDirection : u8 {
    Up = 0,
    Down = 1,
    Left = 2,
    Right = 3,
};

enum class UiKey : u16 {
    Unknown = 0,
    Tab,
    Enter,
    Escape,
    Space,
    Backspace,
    Delete,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
};

enum class UiGamepadButton : u8 {
    None = 0,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    Accept, // South (A / Cross)
    Cancel, // East (B / Circle)
    West,
    North,
    LeftShoulder,
    RightShoulder,
};

struct UiInputEvent {
    UiInputEventKind kind = UiInputEventKind::PointerMove;
    UiInputDevice device = UiInputDevice::KeyboardMouse;
    Vec2 position{0.0f, 0.0f}; // screen logical pixels (Pointer / Touch)
    Vec2 delta{0.0f, 0.0f};    // scroll delta or gamepad left-stick axis [-1..1]
    u8 button = 0;             // mouse button (0=left,1=right,2=mid) or touch pointer id
    UiKey key = UiKey::Unknown;
    UiGamepadButton gamepadButton = UiGamepadButton::None;
    bool shiftHeld = false;
    bool ctrlHeld = false;
    std::string utf8Text; // TextCommit / ImePreedit

    [[nodiscard]] static UiInputEvent pointerMove(Vec2 pos) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::PointerMove;
        e.position = pos;
        return e;
    }
    [[nodiscard]] static UiInputEvent pointerDown(Vec2 pos, u8 btn = 0) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::PointerDown;
        e.position = pos;
        e.button = btn;
        return e;
    }
    [[nodiscard]] static UiInputEvent pointerUp(Vec2 pos, u8 btn = 0) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::PointerUp;
        e.position = pos;
        e.button = btn;
        return e;
    }
    [[nodiscard]] static UiInputEvent scroll(Vec2 pos, Vec2 delta) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::Scroll;
        e.position = pos;
        e.delta = delta;
        return e;
    }
    [[nodiscard]] static UiInputEvent keyDown(UiKey k, bool shift = false, bool ctrl = false) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::KeyDown;
        e.key = k;
        e.shiftHeld = shift;
        e.ctrlHeld = ctrl;
        return e;
    }
    [[nodiscard]] static UiInputEvent textCommit(std::string utf8) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::TextCommit;
        e.utf8Text = std::move(utf8);
        return e;
    }
    [[nodiscard]] static UiInputEvent gamepadDown(UiGamepadButton btn,
                                                  UiInputDevice dev = UiInputDevice::GamepadXbox) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::GamepadButtonDown;
        e.device = dev;
        e.gamepadButton = btn;
        return e;
    }
    [[nodiscard]] static UiInputEvent gamepadStick(Vec2 stick, UiInputDevice dev = UiInputDevice::GamepadXbox) {
        UiInputEvent e{};
        e.kind = UiInputEventKind::GamepadAxis;
        e.device = dev;
        e.delta = stick;
        return e;
    }
};

} // namespace cyvitryx
