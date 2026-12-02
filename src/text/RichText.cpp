// CyVitryx - src/text/RichText.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/text/RichText.h"

#include <cyskalyr/core/Math.h>

#include <algorithm>
#include <cstdlib>

namespace cyvitryx {

namespace {

static bool parseHexColor(std::string_view hex, Color& out) noexcept {
    if (!hex.empty() && hex[0] == '#') {
        hex.remove_prefix(1);
    }
    if (hex.size() != 6 && hex.size() != 8) {
        return false;
    }
    auto parseByte = [](char hi, char lo, u8& val) -> bool {
        auto nib = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        const int h = nib(hi);
        const int l = nib(lo);
        if (h < 0 || l < 0) return false;
        val = static_cast<u8>((h << 4) | l);
        return true;
    };
    u8 r = 255, g = 255, b = 255, a = 255;
    if (!parseByte(hex[0], hex[1], r) || !parseByte(hex[2], hex[3], g) || !parseByte(hex[4], hex[5], b)) {
        return false;
    }
    if (hex.size() == 8 && !parseByte(hex[6], hex[7], a)) {
        return false;
    }
    out = cyskalyr::toLinear(Color8{r, g, b, a});
    return true;
}

} // namespace

std::string RichTextDocument::plainText() const {
    std::string out;
    for (const auto& run : runs) {
        if (!run.isIcon) {
            out += run.text;
        }
    }
    return out;
}

RichTextDocument parseRichText(std::string_view markup, Color defaultColor) {
    RichTextDocument doc;
    std::vector<Color> colorStack{defaultColor};
    std::vector<RichTextStyleFlags> styleStack{RichTextStyleFlags::None};
    std::vector<RichTextEffect> effectStack{RichTextEffect::None};

    auto flushText = [&](std::string& buf) {
        if (buf.empty()) return;
        RichTextRun run{};
        run.text = std::move(buf);
        buf.clear();
        run.color = colorStack.back();
        run.style = styleStack.back();
        run.effect = effectStack.back();
        doc.runs.push_back(std::move(run));
    };

    std::string current;
    usize i = 0;
    while (i < markup.size()) {
        if (markup[i] == '[') {
            const usize close = markup.find(']', i + 1);
            if (close != std::string_view::npos) {
                const std::string_view tag = markup.substr(i + 1, close - i - 1);
                bool handled = true;
                if (tag == "b") {
                    flushText(current);
                    styleStack.push_back(styleStack.back() | RichTextStyleFlags::Bold);
                } else if (tag == "/b") {
                    flushText(current);
                    if (styleStack.size() > 1) styleStack.pop_back();
                } else if (tag == "i") {
                    flushText(current);
                    styleStack.push_back(styleStack.back() | RichTextStyleFlags::Italic);
                } else if (tag == "/i") {
                    flushText(current);
                    if (styleStack.size() > 1) styleStack.pop_back();
                } else if (tag == "u") {
                    flushText(current);
                    styleStack.push_back(styleStack.back() | RichTextStyleFlags::Underline);
                } else if (tag == "/u") {
                    flushText(current);
                    if (styleStack.size() > 1) styleStack.pop_back();
                } else if (tag == "wave") {
                    flushText(current);
                    effectStack.push_back(RichTextEffect::Wave);
                } else if (tag == "/wave") {
                    flushText(current);
                    if (effectStack.size() > 1) effectStack.pop_back();
                } else if (tag == "shake") {
                    flushText(current);
                    effectStack.push_back(RichTextEffect::Shake);
                } else if (tag == "/shake") {
                    flushText(current);
                    if (effectStack.size() > 1) effectStack.pop_back();
                } else if (tag == "pulse") {
                    flushText(current);
                    effectStack.push_back(RichTextEffect::Pulse);
                } else if (tag == "/pulse") {
                    flushText(current);
                    if (effectStack.size() > 1) effectStack.pop_back();
                } else if (tag.starts_with("color=")) {
                    Color parsed{};
                    if (parseHexColor(tag.substr(6), parsed)) {
                        flushText(current);
                        colorStack.push_back(parsed);
                    } else {
                        handled = false;
                    }
                } else if (tag == "/color") {
                    flushText(current);
                    if (colorStack.size() > 1) colorStack.pop_back();
                } else if (tag.starts_with("icon=")) {
                    flushText(current);
                    RichTextRun iconRun{};
                    iconRun.isIcon = true;
                    iconRun.iconName = std::string(tag.substr(5));
                    iconRun.color = colorStack.back();
                    iconRun.effect = effectStack.back();
                    doc.runs.push_back(std::move(iconRun));
                } else {
                    handled = false;
                }

                if (handled) {
                    i = close + 1;
                    continue;
                }
            }
        }
        current.push_back(markup[i]);
        ++i;
    }
    flushText(current);
    return doc;
}

RichTextLayoutResult layoutRichText(const RichTextDocument& doc, const FontAtlas* atlas, f32 fontSize, f32 maxWidth,
                                    f32 lineHeight, f32 elapsedTime) {
    RichTextLayoutResult res;
    const f32 lineStep = fontSize * lineHeight;
    const f32 scale = (atlas && atlas->basePixelHeight() > 0.0f) ? (fontSize / atlas->basePixelHeight()) : 1.0f;
    const f32 fallbackAdv = fontSize * 0.55f;

    f32 cursorX = 0.0f;
    f32 cursorY = 0.0f;
    u32 lineIdx = 0;
    u32 charIdx = 0;
    f32 maxLineW = 0.0f;

    auto advanceOf = [&](u32 cp) -> f32 {
        if (atlas) {
            if (const GlyphMetrics* g = atlas->findGlyph(cp)) {
                return g->advanceX * scale;
            }
        }
        return fallbackAdv;
    };

    auto measureWordWidth = [&](const char* p, const char* end) -> f32 {
        f32 w = 0.0f;
        while (p < end && *p != ' ' && *p != '\n' && *p != '\t') {
            const u32 cp = FontAtlas::decodeUtf8(p, end);
            w += advanceOf(cp);
        }
        return w;
    };

    auto newLine = [&]() {
        if (cursorX > maxLineW) maxLineW = cursorX;
        cursorX = 0.0f;
        cursorY += lineStep;
        ++lineIdx;
    };

    for (const RichTextRun& run : doc.runs) {
        if (run.isIcon) {
            const f32 iconSz = fontSize * 1.1f;
            if (maxWidth > 0.0f && cursorX > 0.0f && cursorX + iconSz > maxWidth) {
                newLine();
            }
            RichTextGlyphInstance gi{};
            gi.isIcon = true;
            gi.iconName = run.iconName;
            gi.rect = {cursorX, cursorY, iconSz, iconSz};
            gi.uvRect = {0.0f, 0.0f, 1.0f, 1.0f};
            gi.color = run.color;
            gi.effect = run.effect;
            gi.lineIndex = lineIdx;
            gi.charIndex = charIdx++;
            res.glyphs.push_back(std::move(gi));
            cursorX += iconSz + 2.0f;
            continue;
        }

        const char* p = run.text.data();
        const char* end = p + run.text.size();
        while (p < end) {
            if (*p == '\n') {
                ++p;
                newLine();
                continue;
            }
            if (*p == ' ') {
                const f32 spAdv = advanceOf(' ');
                if (maxWidth > 0.0f && cursorX + spAdv > maxWidth) {
                    newLine();
                } else {
                    cursorX += spAdv;
                }
                ++p;
                continue;
            }

            // Word-wrap check at word boundary
            const f32 wordW = measureWordWidth(p, end);
            if (maxWidth > 0.0f && cursorX > 0.0f && cursorX + wordW > maxWidth) {
                newLine();
            }

            // Emit characters of this word
            while (p < end && *p != ' ' && *p != '\n') {
                const u32 cp = FontAtlas::decodeUtf8(p, end);
                const GlyphMetrics* gm = atlas ? atlas->findGlyph(cp) : nullptr;
                const f32 adv = gm ? (gm->advanceX * scale) : fallbackAdv;
                const f32 gw = gm ? (gm->size.x * scale) : fallbackAdv;
                const f32 gh = gm ? (gm->size.y * scale) : fontSize;
                const f32 bx = gm ? (gm->bearing.x * scale) : 0.0f;
                const f32 by = gm ? (gm->bearing.y * scale) : 0.0f;

                f32 animDx = 0.0f;
                f32 animDy = 0.0f;
                Color col = run.color;
                if (run.effect == RichTextEffect::Wave) {
                    animDy = cyskalyr::sin(elapsedTime * run.effectSpeed + static_cast<f32>(charIdx) * 0.65f) *
                             run.effectAmplitude;
                } else if (run.effect == RichTextEffect::Shake) {
                    animDx = cyskalyr::sin(elapsedTime * 37.0f + static_cast<f32>(charIdx) * 13.7f) *
                             (run.effectAmplitude * 0.6f);
                    animDy = cyskalyr::cos(elapsedTime * 41.0f + static_cast<f32>(charIdx) * 19.3f) *
                             (run.effectAmplitude * 0.6f);
                } else if (run.effect == RichTextEffect::Pulse) {
                    const f32 pulse = 0.75f + 0.25f * cyskalyr::sin(elapsedTime * run.effectSpeed);
                    col.a *= pulse;
                }

                RichTextGlyphInstance gi{};
                gi.codepoint = cp;
                gi.rect = {cursorX + bx + animDx, cursorY + by + animDy, gw, gh};
                gi.uvRect = gm ? gm->uvRect : Rect2f{0.0f, 0.0f, 1.0f, 1.0f};
                gi.color = col;
                gi.style = run.style;
                gi.effect = run.effect;
                gi.lineIndex = lineIdx;
                gi.charIndex = charIdx++;
                res.glyphs.push_back(std::move(gi));

                cursorX += adv;
            }
        }
    }

    if (cursorX > maxLineW) maxLineW = cursorX;
    res.lineCount = lineIdx + 1;
    res.bounds = {maxLineW, static_cast<f32>(res.lineCount) * lineStep};
    return res;
}

} // namespace cyvitryx
