// CyVitryx - src/input/PromptProvider.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/input/PromptProvider.h"

namespace cyvitryx {

DefaultPromptProvider::DefaultPromptProvider() {
    auto reg = [&](const char* action, const char* kbm, const char* xbox, const char* ps, const char* sw) {
        const Name a(action);
        registerPrompt(a, UiInputDevice::KeyboardMouse, {a, UiInputDevice::KeyboardMouse, kbm, {}, {0, 0, 1, 1}});
        registerPrompt(a, UiInputDevice::GamepadXbox, {a, UiInputDevice::GamepadXbox, xbox, {}, {0, 0, 1, 1}});
        registerPrompt(a, UiInputDevice::GamepadPlayStation, {a, UiInputDevice::GamepadPlayStation, ps, {}, {0, 0, 1, 1}});
        registerPrompt(a, UiInputDevice::GamepadSwitch, {a, UiInputDevice::GamepadSwitch, sw, {}, {0, 0, 1, 1}});
    };
    reg("ui.accept", "[Enter]", "(A)", "(Cross)", "(B)");
    reg("ui.cancel", "[Esc]", "(B)", "(Circle)", "(A)");
    reg("ui.tab_prev", "[Q]", "(LB)", "(L1)", "(L)");
    reg("ui.tab_next", "[E]", "(RB)", "(R1)", "(R)");
    reg("ui.interact", "[F]", "(X)", "(Square)", "(Y)");
}

void DefaultPromptProvider::registerPrompt(Name action, UiInputDevice device, UiPromptGlyph glyph) {
    table_.insertOrAssign(Key{action, device}, std::move(glyph));
}

bool DefaultPromptProvider::resolvePrompt(Name action, UiInputDevice device, UiPromptGlyph& outGlyph) const {
    if (const UiPromptGlyph* found = table_.find(Key{action, device})) {
        outGlyph = *found;
        return true;
    }
    if (device != UiInputDevice::KeyboardMouse) {
        if (const UiPromptGlyph* fb = table_.find(Key{action, UiInputDevice::KeyboardMouse})) {
            outGlyph = *fb;
            return true;
        }
    }
    return false;
}

} // namespace cyvitryx
