// CyVitryx - text/FontAtlas.h
// TTF/OTF loader (vendored stb_truetype) + analytical SDF/MSDF distance-field atlas generator.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"

#include <cysokl/containers/HashMap.h>
#include <cysokl/containers/Span.h>
#include <string_view>
#include <vector>

namespace cyvitryx {

enum class AtlasMode : u8 {
    Sdf = 0,  // Single-channel signed distance field (replicated in RGBA for uniform sampling)
    Msdf = 1, // 3-channel RGB multi-channel signed distance field (sharp corners via median(r,g,b))
};

struct GlyphMetrics {
    u32 codepoint = 0;
    Rect2f uvRect{};       // Normalized [0..1] atlas coordinates
    Vec2 bearing{0, 0};    // Offset from pen baseline (x right, y down from ascender)
    Vec2 size{0, 0};       // Rendered glyph quad size at atlas pixelHeight
    f32 advanceX = 0.0f;   // Horizontal advance at atlas pixelHeight
    u16 atlasX = 0;
    u16 atlasY = 0;
    u16 atlasW = 0;
    u16 atlasH = 0;
};

struct FontAtlasConfig {
    f32 pixelHeight = 32.0f;
    f32 pxRange = 4.0f; // Distance spread in texels (passed to UiMsdfText.slang)
    u32 atlasWidth = 512;
    u32 atlasHeight = 512;
    u32 paddingPx = 2;
    AtlasMode mode = AtlasMode::Msdf;
    u32 firstCodepoint = 32;
    u32 lastCodepoint = 126; // Printable ASCII by default (+ optional extra codepoints)
};

class FontAtlas {
public:
    FontAtlas() = default;

    // Loads a TTF/OTF font from memory via vendored stb_truetype and builds an SDF or MSDF RGBA8 atlas.
    // stb_truetype is never given the buffer size, so the font is structure-validated first: table directory,
    // head/maxp/hhea/hmtx sizes, every cmap subtable stb may select, and (TrueType outlines) every loca/glyf glyph
    // record including composite cycles, depth and expanded size. Malformed fonts return InvalidFont.
    // CFF/OTF outlines are parsed by stb_truetype's own CFF reader, which is not bounded by the CFF table size:
    // only load CFF-flavoured fonts from trusted sources.
    // Codepoints the font does not map (glyph index 0, ".notdef") are skipped and fall back at measure time.
    // Returns InvalidFont when the atlas is too small to hold every glyph (glyphs placed so far stay usable).
    Status loadFromMemory(cysokl::Span<const u8> fontBytes, const FontAtlasConfig& config = {});

    // Loads a TTF/OTF font from disk.
    Status loadFromFile(std::string_view filePath, const FontAtlasConfig& config = {});

    // Generates a self-contained procedural ASCII SDF/MSDF atlas (no external TTF required).
    void buildFallbackAsciiAtlas(const FontAtlasConfig& config = {});

    [[nodiscard]] const GlyphMetrics* findGlyph(u32 codepoint) const noexcept;
    [[nodiscard]] Vec2 measureText(std::string_view utf8, f32 fontSize) const noexcept;

    [[nodiscard]] bool isLoaded() const noexcept { return !pixels_.empty() && !glyphs_.empty(); }
    [[nodiscard]] u32 atlasWidth() const noexcept { return width_; }
    [[nodiscard]] u32 atlasHeight() const noexcept { return height_; }
    [[nodiscard]] f32 basePixelHeight() const noexcept { return basePixelHeight_; }
    [[nodiscard]] f32 pxRange() const noexcept { return pxRange_; }
    [[nodiscard]] f32 ascent() const noexcept { return ascent_; }
    [[nodiscard]] f32 descent() const noexcept { return descent_; }
    [[nodiscard]] f32 lineGap() const noexcept { return lineGap_; }
    [[nodiscard]] AtlasMode mode() const noexcept { return mode_; }
    [[nodiscard]] usize glyphCount() const noexcept { return glyphs_.size(); }
    [[nodiscard]] cysokl::Span<const u8> rgbaPixels() const noexcept {
        return {pixels_.data(), pixels_.size()};
    }

    static constexpr u32 kReplacementCodepoint = 0xFFFDu;

    // Decodes the next UTF-8 codepoint from [ptr, end), advancing ptr by at least one byte (returns 0 when
    // ptr >= end). Strict: truncated sequences, invalid continuation bytes, overlong encodings, surrogates and
    // values above U+10FFFF yield kReplacementCodepoint and consume only the maximal invalid subpart, so a following
    // ASCII byte such as a newline is never swallowed.
    [[nodiscard]] static u32 decodeUtf8(const char*& ptr, const char* end) noexcept;

private:
    u32 width_ = 0;
    u32 height_ = 0;
    f32 basePixelHeight_ = 32.0f;
    f32 pxRange_ = 4.0f;
    f32 ascent_ = 26.0f;
    f32 descent_ = -6.0f;
    f32 lineGap_ = 4.0f;
    AtlasMode mode_ = AtlasMode::Msdf;

    std::vector<u8> pixels_; // RGBA8 (width * height * 4)
    cysokl::HashMap<u32, GlyphMetrics> glyphs_;
};

} // namespace cyvitryx
