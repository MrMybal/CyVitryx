// CyVitryx - text/RichText.h
// RichText markup parser ([color], [b], [i], [u], [icon=...], [wave], [shake], [pulse]) + word-wrap layout.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/text/FontAtlas.h"

#include <string>
#include <string_view>
#include <vector>

namespace cyvitryx {

enum class RichTextStyleFlags : u32 {
    None = 0,
    Bold = 1u << 0,
    Italic = 1u << 1,
    Underline = 1u << 2,
    Strikethrough = 1u << 3,
};
CY_ENABLE_BITFLAGS(RichTextStyleFlags);

enum class RichTextEffect : u8 {
    None = 0,
    Wave = 1,
    Shake = 2,
    Pulse = 3,
};

struct RichTextRun {
    std::string text;
    std::string iconName; // non-empty when isIcon == true
    Color color = Color::white();
    RichTextStyleFlags style = RichTextStyleFlags::None;
    RichTextEffect effect = RichTextEffect::None;
    f32 effectAmplitude = 3.0f;
    f32 effectSpeed = 6.0f;
    bool isIcon = false;
};

struct RichTextDocument {
    std::vector<RichTextRun> runs;

    [[nodiscard]] std::string plainText() const;
};

struct RichTextGlyphInstance {
    u32 codepoint = 0;
    Rect2f rect{};     // local position & size relative to text box origin
    Rect2f uvRect{};   // atlas UV
    Color color = Color::white();
    RichTextStyleFlags style = RichTextStyleFlags::None;
    RichTextEffect effect = RichTextEffect::None;
    bool isIcon = false;
    std::string iconName;
    u32 lineIndex = 0;
    u32 charIndex = 0;
};

struct RichTextLayoutResult {
    std::vector<RichTextGlyphInstance> glyphs;
    Vec2 bounds{0.0f, 0.0f};
    u32 lineCount = 0;
};

// Parses markup like: "HP: [color=#FF3344][b]120[/b][/color] [icon=heart] [wave]Ready![/wave]"
[[nodiscard]] RichTextDocument parseRichText(std::string_view markup, Color defaultColor = Color::white());

// Word-wraps and lays out all runs into positioned glyph/icon instances (including per-character wave/shake offsets).
[[nodiscard]] RichTextLayoutResult layoutRichText(const RichTextDocument& doc, const FontAtlas* atlas, f32 fontSize,
                                                  f32 maxWidth, f32 lineHeight = 1.25f, f32 elapsedTime = 0.0f);

} // namespace cyvitryx
