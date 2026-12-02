---
id: text
title: Text, fonts and localization
description: Supply a font atlas, format rich text and switch interface languages.
section: Development
parent: widgets
order: 40
revision: 1
previous: widgets
next: materials-animation
---

## Provide an atlas {#atlas}

`FontAtlas` parses TTF/OTF data through vendored stb_truetype and prepares SDF/MSDF glyph data. Build and retain the atlas before attaching it with `UiContext::setFontAtlas(&atlas)`. Its lifetime must cover all updates and rendering that use it. The renderer must upload the atlas pixels and connect the expected font texture to glyph primitives.

For a minimal demonstration without an external font file:

```cpp
cyvitryx::FontAtlas atlas;
atlas.buildFallbackAsciiAtlas();
ui.setFontAtlas(&atlas);
cyvitryx::widgets::createText(ui.tree(), ui.tree().root(), "OK", 20.0f);
```

The procedural fallback is an ASCII demonstration atlas. Supply the intended font and glyph coverage for translated interfaces; it is not a replacement for a complete multilingual font or a complex-script shaping engine.

## Format text {#rich-text}

Use `createText` for plain content and `createRichText` for markup. Supported markup includes `[color]`, `[b]`, `[i]`, `[icon]`, `[wave]` and `[shake]`. Use `widgets::setText` when replacing content so the relevant state is invalidated.

```cpp
cyvitryx::widgets::createRichText(ui.tree(), ui.tree().root(),
    "[color=#33E0FF][b]STATUS[/b][/color] [wave]ONLINE[/wave]", 22.0f);
```

Font choice, glyph availability, wrapping width and DPI all affect the result. Prepare text and atlas resources outside the steady-state frame path when allocations matter.

## Localize a screen {#localization}

Store translations in `LocalizationTable` and use stable localization keys on document or widget content. Switch the active locale through the table and refresh the affected UI. Keep literal keys distinct from displayed text, and provide font coverage for every offered language.

The host remains responsible for platform text input and IME events. The `TextInput` helpers edit UTF-8 data and cursor/selection state; check the [input guide](doc:input-world#input) before wiring OS events.
