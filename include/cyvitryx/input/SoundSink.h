// CyVitryx - input/SoundSink.h
// Audio event sink interface for UI interactions and Timeline EventTracks (ready for CyPhonyr).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"

namespace cyvitryx {

struct UiSoundEvent {
    Name soundCue{};
    WidgetId sourceWidget{};
    f32 volume = 1.0f;
    f32 pitch = 1.0f;
    Vec2 screenPosition{0.0f, 0.0f};
};

class IUiSoundSink {
public:
    virtual ~IUiSoundSink() = default;
    virtual void playUiSound(const UiSoundEvent& ev) = 0;
};

} // namespace cyvitryx
