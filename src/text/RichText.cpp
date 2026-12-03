// CyVitryx - src/text/RichText.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/text/RichText.h"
#include "debug/Trace.h"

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
    CYV_TRACE_SCOPE("CyVitryx.parseRichText");
    RichTextDocument doc;
    std::vector<Color> colorStack{defaultColor};
    // A closing tag cancels the most recent *matching* open tag, so mis-nested markup like "[b][i]x[/b]y" ends bold
    // and keeps italic instead of popping whatever is on top. Amortized O(1) per tag (player chat can be hostile).
    u32 styleOpenCount[3] = {0, 0, 0}; // Bold, Italic, Underline
    // Effects: a closing tag marks the topmost open entry of its kind closed (found in O(1) through a per-kind
    // stack of open positions); closed entries are popped once they reach the top. Only closed entries are ever
    // popped, so recorded positions stay valid. "[wave][shake]a[/wave][wave]b" thus closes the first wave and
    // "b" gets Wave (the most recent open effect), not Shake.
    struct EffectEntry {
        RichTextEffect effect;
        bool closed;
    };
    std::vector<EffectEntry> effectStack;
    std::vector<u32> openEffectPos[4]; // indexed by RichTextEffect: positions of open entries in effectStack

    auto currentStyle = [&]() {
        RichTextStyleFlags s = RichTextStyleFlags::None;
        if (styleOpenCount[0] > 0) s |= RichTextStyleFlags::Bold;
        if (styleOpenCount[1] > 0) s |= RichTextStyleFlags::Italic;
        if (styleOpenCount[2] > 0) s |= RichTextStyleFlags::Underline;
        return s;
    };
    auto closeStyle = [&](u32 slot) {
        if (styleOpenCount[slot] > 0) --styleOpenCount[slot];
    };
    auto openEffect = [&](RichTextEffect e) {
        openEffectPos[static_cast<u8>(e)].push_back(static_cast<u32>(effectStack.size()));
        effectStack.push_back({e, false});
    };
    auto closeEffect = [&](RichTextEffect e) {
        std::vector<u32>& open = openEffectPos[static_cast<u8>(e)];
        if (open.empty()) return; // stray closing tag
        effectStack[open.back()].closed = true;
        open.pop_back();
        while (!effectStack.empty() && effectStack.back().closed) {
            effectStack.pop_back();
        }
    };
    auto currentEffect = [&]() {
        // closeEffect pops closed entries off the top, so the top entry (if any) is always open.
        return effectStack.empty() ? RichTextEffect::None : effectStack.back().effect;
    };

    auto flushText = [&](std::string& buf) {
        if (buf.empty()) return;
        RichTextRun run{};
        run.text = std::move(buf);
        buf.clear();
        run.color = colorStack.back();
        run.style = currentStyle();
        run.effect = currentEffect();
        doc.runs.push_back(std::move(run));
    };

    std::string current;
    // First ']' after the current '[' (cached): unclosed '[' runs stay linear instead of rescanning the tail.
    usize nextClose = 0;
    bool closeValid = false;
    usize i = 0;
    while (i < markup.size()) {
        if (markup[i] == '[') {
            if (!closeValid || (nextClose != std::string_view::npos && nextClose <= i)) {
                nextClose = markup.find(']', i + 1);
                closeValid = true;
            }
            const usize close = nextClose;
            if (close == std::string_view::npos) {
                current.append(markup.data() + i, markup.size() - i); // no tag can close any more
                break;
            }
            const std::string_view tag = markup.substr(i + 1, close - i - 1);
            bool handled = true;
            if (tag == "b") {
                flushText(current);
                ++styleOpenCount[0];
            } else if (tag == "/b") {
                flushText(current);
                closeStyle(0);
            } else if (tag == "i") {
                flushText(current);
                ++styleOpenCount[1];
            } else if (tag == "/i") {
                flushText(current);
                closeStyle(1);
            } else if (tag == "u") {
                flushText(current);
                ++styleOpenCount[2];
            } else if (tag == "/u") {
                flushText(current);
                closeStyle(2);
            } else if (tag == "wave") {
                flushText(current);
                openEffect(RichTextEffect::Wave);
            } else if (tag == "/wave") {
                flushText(current);
                closeEffect(RichTextEffect::Wave);
            } else if (tag == "shake") {
                flushText(current);
                openEffect(RichTextEffect::Shake);
            } else if (tag == "/shake") {
                flushText(current);
                closeEffect(RichTextEffect::Shake);
            } else if (tag == "pulse") {
                flushText(current);
                openEffect(RichTextEffect::Pulse);
            } else if (tag == "/pulse") {
                flushText(current);
                closeEffect(RichTextEffect::Pulse);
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
                iconRun.effect = currentEffect();
                doc.runs.push_back(std::move(iconRun));
            } else {
                handled = false;
            }

            if (handled) {
                i = close + 1;
                continue;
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
    CYV_TRACE_SCOPE("CyVitryx.layoutRichText");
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

    // Width of the word starting at `p` in run `runIdx`, continuing into the following text runs while no
    // whitespace or icon intervenes: "[b]Hel[/b]lo" is one word and must wrap as a whole.
    auto measureWordWidth = [&](usize runIdx, const char* p, const char* end) -> f32 {
        f32 w = 0.0f;
        while (true) {
            while (p < end && *p != ' ' && *p != '\n') {
                const u32 cp = FontAtlas::decodeUtf8(p, end);
                w += advanceOf(cp);
            }
            if (p < end || ++runIdx >= doc.runs.size() || doc.runs[runIdx].isIcon) {
                return w;
            }
            p = doc.runs[runIdx].text.data();
            end = p + doc.runs[runIdx].text.size();
        }
    };

    auto newLine = [&]() {
        if (cursorX > maxLineW) maxLineW = cursorX;
        cursorX = 0.0f;
        cursorY += lineStep;
        ++lineIdx;
    };

    bool inWord = false; // the previous emitted glyph was a word character (possibly from the previous run)
    for (usize runIdx = 0; runIdx < doc.runs.size(); ++runIdx) {
        const RichTextRun& run = doc.runs[runIdx];
        if (run.isIcon) {
            inWord = false;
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
                inWord = false;
                continue;
            }
            if (*p == ' ') {
                inWord = false;
                const f32 spAdv = advanceOf(' ');
                if (maxWidth > 0.0f && cursorX + spAdv > maxWidth) {
                    newLine();
                } else {
                    cursorX += spAdv;
                }
                ++p;
                continue;
            }

            // Word-wrap check at a real word boundary only (never between two runs of the same word)
            if (!inWord) {
                const f32 wordW = measureWordWidth(runIdx, p, end);
                if (maxWidth > 0.0f && cursorX > 0.0f && cursorX + wordW > maxWidth) {
                    newLine();
                }
            }
            inWord = true;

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
