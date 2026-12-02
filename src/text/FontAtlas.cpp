// CyVitryx - src/text/FontAtlas.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/text/FontAtlas.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4100 4244 4456 4457 4505 4996)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace cyvitryx {

namespace {

struct EdgeSeg {
    Vec2 p0;
    Vec2 p1;
    Vec2 ctrl;
    bool isQuad = false;
    u8 colorMask = 7; // bit 0=R, 1=G, 2=B
};

static Vec2 evalSeg(const EdgeSeg& e, f32 t) noexcept {
    if (!e.isQuad) {
        return e.p0 + (e.p1 - e.p0) * t;
    }
    const f32 s = 1.0f - t;
    return e.p0 * (s * s) + e.ctrl * (2.0f * s * t) + e.p1 * (t * t);
}

static f32 cross2(Vec2 a, Vec2 b) noexcept { return a.x * b.y - a.y * b.x; }

// Computes signed distance (positive inside, negative outside) from point p to a flattened polyline edge.
static void signedDistToSegment(Vec2 p, Vec2 a, Vec2 b, f32& outAbsDist, f32& outSign) noexcept {
    const Vec2 ab = b - a;
    const Vec2 ap = p - a;
    const f32 lenSq = ab.x * ab.x + ab.y * ab.y;
    f32 t = (lenSq > 1e-12f) ? cyskalyr::saturate((ap.x * ab.x + ap.y * ab.y) / lenSq) : 0.0f;
    const Vec2 closest = a + ab * t;
    const Vec2 d = p - closest;
    outAbsDist = std::sqrt(d.x * d.x + d.y * d.y);
    // Winding sign via cross product
    outSign = (cross2(ab, ap) >= 0.0f) ? 1.0f : -1.0f;
}

static u8 distToByte(f32 signedDistPx, f32 pxRange) noexcept {
    const f32 norm = cyskalyr::saturate(0.5f + signedDistPx / (2.0f * pxRange));
    return static_cast<u8>(cyskalyr::round(norm * 255.0f));
}

// Rasterizes an MSDF tile (RGB = colored edge distances, A = true SDF) from stb_truetype outline vertices.
static void rasterizeMsdfGlyph(const stbtt_vertex* verts, int numVerts, f32 scale, f32 shiftX, f32 shiftY, int tileW,
                               int tileH, f32 pxRange, const u8* refSdf, u8* outRgba, u32 atlasW, u32 dstX, u32 dstY) {
    // Extract flattened edges per contour with cyclic RGB corner coloring (Cyan=6, Magenta=5, Yellow=3)
    std::vector<EdgeSeg> edges;
    edges.reserve(static_cast<usize>(numVerts) * 2);

    Vec2 cur{0.0f, 0.0f};
    int edgeInContour = 0;
    const u8 palette[3] = {6u, 5u, 3u}; // Cyan (G+B), Magenta (R+B), Yellow (R+G)

    for (int i = 0; i < numVerts; ++i) {
        const stbtt_vertex& v = verts[i];
        const Vec2 target{static_cast<f32>(v.x) * scale - shiftX, -static_cast<f32>(v.y) * scale - shiftY};
        if (v.type == STBTT_vmove) {
            cur = target;
            edgeInContour = 0;
        } else if (v.type == STBTT_vline) {
            if (cyskalyr::lengthSquared(target - cur) > 1e-6f) {
                edges.push_back({cur, target, {}, false, palette[edgeInContour % 3]});
                ++edgeInContour;
            }
            cur = target;
        } else if (v.type == STBTT_vcurve) {
            const Vec2 ctrl{static_cast<f32>(v.cx) * scale - shiftX, -static_cast<f32>(v.cy) * scale - shiftY};
            const u8 cm = palette[edgeInContour % 3];
            // Subdivide quadratic curve into 4 line segments preserving the same edge color
            Vec2 prev = cur;
            EdgeSeg q{cur, target, ctrl, true, cm};
            for (int s = 1; s <= 4; ++s) {
                const Vec2 pt = evalSeg(q, static_cast<f32>(s) * 0.25f);
                if (cyskalyr::lengthSquared(pt - prev) > 1e-6f) {
                    edges.push_back({prev, pt, {}, false, cm});
                }
                prev = pt;
            }
            ++edgeInContour;
            cur = target;
        }
    }

    for (int y = 0; y < tileH; ++y) {
        for (int x = 0; x < tileW; ++x) {
            const Vec2 p{static_cast<f32>(x) + 0.5f, static_cast<f32>(y) + 0.5f};
            const u8 sdfByte = refSdf ? refSdf[y * tileW + x] : 0u;
            const f32 trueSign = (sdfByte >= 128u) ? 1.0f : -1.0f;

            f32 minDist[3] = {1e9f, 1e9f, 1e9f};
            for (const EdgeSeg& e : edges) {
                f32 ad = 0.0f;
                f32 sg = 1.0f;
                signedDistToSegment(p, e.p0, e.p1, ad, sg);
                for (int ch = 0; ch < 3; ++ch) {
                    if ((e.colorMask & (1u << ch)) != 0 && ad < minDist[ch]) {
                        minDist[ch] = ad;
                    }
                }
            }

            const usize outIdx = (static_cast<usize>(dstY + y) * atlasW + static_cast<usize>(dstX + x)) * 4u;
            if (edges.empty()) {
                outRgba[outIdx + 0] = sdfByte;
                outRgba[outIdx + 1] = sdfByte;
                outRgba[outIdx + 2] = sdfByte;
                outRgba[outIdx + 3] = sdfByte;
            } else {
                outRgba[outIdx + 0] = distToByte(trueSign * minDist[0], pxRange);
                outRgba[outIdx + 1] = distToByte(trueSign * minDist[1], pxRange);
                outRgba[outIdx + 2] = distToByte(trueSign * minDist[2], pxRange);
                outRgba[outIdx + 3] = sdfByte;
            }
        }
    }
}

} // namespace

u32 FontAtlas::decodeUtf8(const char*& ptr, const char* end) noexcept {
    if (ptr >= end) {
        return 0;
    }
    const u8 c0 = static_cast<u8>(*ptr++);
    if (c0 < 0x80u) {
        return c0;
    }
    if ((c0 & 0xE0u) == 0xC0u && ptr < end) {
        const u8 c1 = static_cast<u8>(*ptr++);
        return ((static_cast<u32>(c0 & 0x1Fu) << 6) | static_cast<u32>(c1 & 0x3Fu));
    }
    if ((c0 & 0xF0u) == 0xE0u && ptr + 1 < end) {
        const u8 c1 = static_cast<u8>(*ptr++);
        const u8 c2 = static_cast<u8>(*ptr++);
        return ((static_cast<u32>(c0 & 0x0Fu) << 12) | (static_cast<u32>(c1 & 0x3Fu) << 6) |
                static_cast<u32>(c2 & 0x3Fu));
    }
    if ((c0 & 0xF8u) == 0xF0u && ptr + 2 < end) {
        const u8 c1 = static_cast<u8>(*ptr++);
        const u8 c2 = static_cast<u8>(*ptr++);
        const u8 c3 = static_cast<u8>(*ptr++);
        return ((static_cast<u32>(c0 & 0x07u) << 18) | (static_cast<u32>(c1 & 0x3Fu) << 12) |
                (static_cast<u32>(c2 & 0x3Fu) << 6) | static_cast<u32>(c3 & 0x3Fu));
    }
    return '?';
}

Status FontAtlas::loadFromFile(std::string_view filePath, const FontAtlasConfig& config) {
    std::ifstream file(std::string(filePath), std::ios::binary | std::ios::ate);
    if (!file) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromFile: could not open font file");
    }
    const std::streamsize sz = file.tellg();
    if (sz <= 0) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromFile: empty font file");
    }
    file.seekg(0, std::ios::beg);
    std::vector<u8> bytes(static_cast<usize>(sz));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), sz)) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromFile: read failed");
    }
    return loadFromMemory({bytes.data(), bytes.size()}, config);
}

Status FontAtlas::loadFromMemory(cysokl::Span<const u8> fontBytes, const FontAtlasConfig& config) {
    if (fontBytes.empty()) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: empty font buffer");
    }
    stbtt_fontinfo info{};
    const int offset = stbtt_GetFontOffsetForIndex(fontBytes.data(), 0);
    if (offset < 0 || !stbtt_InitFont(&info, fontBytes.data(), offset)) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: invalid TTF/OTF data");
    }

    width_ = config.atlasWidth > 0 ? config.atlasWidth : 512;
    height_ = config.atlasHeight > 0 ? config.atlasHeight : 512;
    basePixelHeight_ = config.pixelHeight > 4.0f ? config.pixelHeight : 32.0f;
    pxRange_ = config.pxRange > 1.0f ? config.pxRange : 4.0f;
    mode_ = config.mode;

    pixels_.assign(static_cast<usize>(width_) * static_cast<usize>(height_) * 4u, 0u);
    glyphs_.clear();

    const f32 scale = stbtt_ScaleForPixelHeight(&info, basePixelHeight_);
    int asc = 0, desc = 0, lg = 0;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &lg);
    ascent_ = static_cast<f32>(asc) * scale;
    descent_ = static_cast<f32>(desc) * scale;
    lineGap_ = static_cast<f32>(lg) * scale;

    const int sdfPad = static_cast<int>(std::ceil(pxRange_));
    const f32 pixelDistScale = 128.0f / pxRange_;

    u32 penX = config.paddingPx;
    u32 penY = config.paddingPx;
    u32 rowH = 0;

    for (u32 cp = config.firstCodepoint; cp <= config.lastCodepoint; ++cp) {
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, static_cast<int>(cp), &adv, &lsb);

        int gw = 0, gh = 0, xoff = 0, yoff = 0;
        unsigned char* sdfBitmap = stbtt_GetCodepointSDF(&info, scale, static_cast<int>(cp), sdfPad, 128,
                                                         pixelDistScale, &gw, &gh, &xoff, &yoff);

        GlyphMetrics gm{};
        gm.codepoint = cp;
        gm.advanceX = static_cast<f32>(adv) * scale;
        gm.bearing = {static_cast<f32>(xoff), ascent_ + static_cast<f32>(yoff)};
        gm.size = {static_cast<f32>(gw), static_cast<f32>(gh)};

        if (sdfBitmap && gw > 0 && gh > 0) {
            if (penX + static_cast<u32>(gw) + config.paddingPx > width_) {
                penX = config.paddingPx;
                penY += rowH + config.paddingPx;
                rowH = 0;
            }
            if (penY + static_cast<u32>(gh) + config.paddingPx <= height_) {
                if (mode_ == AtlasMode::Msdf) {
                    stbtt_vertex* verts = nullptr;
                    const int numVerts = stbtt_GetCodepointShape(&info, static_cast<int>(cp), &verts);
                    rasterizeMsdfGlyph(verts, numVerts, scale, static_cast<f32>(xoff), static_cast<f32>(yoff), gw, gh,
                                       pxRange_, sdfBitmap, pixels_.data(), width_, penX, penY);
                    if (verts) {
                        stbtt_FreeShape(&info, verts);
                    }
                } else {
                    for (int y = 0; y < gh; ++y) {
                        for (int x = 0; x < gw; ++x) {
                            const u8 v = sdfBitmap[y * gw + x];
                            const usize idx =
                                (static_cast<usize>(penY + y) * width_ + static_cast<usize>(penX + x)) * 4u;
                            pixels_[idx + 0] = v;
                            pixels_[idx + 1] = v;
                            pixels_[idx + 2] = v;
                            pixels_[idx + 3] = v;
                        }
                    }
                }

                gm.atlasX = static_cast<u16>(penX);
                gm.atlasY = static_cast<u16>(penY);
                gm.atlasW = static_cast<u16>(gw);
                gm.atlasH = static_cast<u16>(gh);
                const f32 invW = 1.0f / static_cast<f32>(width_);
                const f32 invH = 1.0f / static_cast<f32>(height_);
                gm.uvRect = {static_cast<f32>(penX) * invW, static_cast<f32>(penY) * invH,
                             static_cast<f32>(gw) * invW, static_cast<f32>(gh) * invH};

                penX += static_cast<u32>(gw) + config.paddingPx;
                if (static_cast<u32>(gh) > rowH) rowH = static_cast<u32>(gh);
            }
            stbtt_FreeSDF(sdfBitmap, nullptr);
        }

        glyphs_.insertOrAssign(cp, gm);
    }

    return Status::success();
}

void FontAtlas::buildFallbackAsciiAtlas(const FontAtlasConfig& config) {
    width_ = config.atlasWidth > 0 ? config.atlasWidth : 512;
    height_ = config.atlasHeight > 0 ? config.atlasHeight : 512;
    basePixelHeight_ = config.pixelHeight > 4.0f ? config.pixelHeight : 32.0f;
    pxRange_ = config.pxRange > 1.0f ? config.pxRange : 4.0f;
    mode_ = config.mode;
    ascent_ = basePixelHeight_ * 0.8f;
    descent_ = -basePixelHeight_ * 0.2f;
    lineGap_ = basePixelHeight_ * 0.15f;

    pixels_.assign(static_cast<usize>(width_) * static_cast<usize>(height_) * 4u, 0u);
    glyphs_.clear();

    const u32 cellW = 24;
    const u32 cellH = 32;
    u32 penX = 2;
    u32 penY = 2;

    for (u32 cp = 32; cp <= 126; ++cp) {
        if (penX + cellW + 2 > width_) {
            penX = 2;
            penY += cellH + 2;
        }
        GlyphMetrics gm{};
        gm.codepoint = cp;
        gm.advanceX = basePixelHeight_ * 0.6f;
        gm.bearing = {0.0f, 0.0f};
        gm.size = {static_cast<f32>(cellW), static_cast<f32>(cellH)};
        gm.atlasX = static_cast<u16>(penX);
        gm.atlasY = static_cast<u16>(penY);
        gm.atlasW = static_cast<u16>(cellW);
        gm.atlasH = static_cast<u16>(cellH);
        const f32 invW = 1.0f / static_cast<f32>(width_);
        const f32 invH = 1.0f / static_cast<f32>(height_);
        gm.uvRect = {static_cast<f32>(penX) * invW, static_cast<f32>(penY) * invH,
                     static_cast<f32>(cellW) * invW, static_cast<f32>(cellH) * invH};

        if (cp != ' ' && penY + cellH + 2 <= height_) {
            // Analytical rounded-capsule SDF glyph silhouette unique per codepoint for GPU visual tests
            const f32 cx = static_cast<f32>(cellW) * 0.5f;
            const f32 cy = static_cast<f32>(cellH) * 0.5f;
            const f32 halfW = 6.5f + static_cast<f32>(cp % 3) * 0.75f;
            const f32 halfH = 10.0f;
            for (u32 y = 0; y < cellH; ++y) {
                for (u32 x = 0; x < cellW; ++x) {
                    const f32 dx = std::fabs(static_cast<f32>(x) + 0.5f - cx) - halfW;
                    const f32 dy = std::fabs(static_cast<f32>(y) + 0.5f - cy) - halfH;
                    const f32 outside = std::sqrt(std::max(dx, 0.0f) * std::max(dx, 0.0f) +
                                                  std::max(dy, 0.0f) * std::max(dy, 0.0f));
                    const f32 inside = std::min(std::max(dx, dy), 0.0f);
                    const f32 signedDist = -(outside + inside) + 2.5f; // positive inside
                    const u8 v = distToByte(signedDist, pxRange_);
                    const usize idx = (static_cast<usize>(penY + y) * width_ + static_cast<usize>(penX + x)) * 4u;
                    pixels_[idx + 0] = v;
                    pixels_[idx + 1] = v;
                    pixels_[idx + 2] = v;
                    pixels_[idx + 3] = v;
                }
            }
        }
        glyphs_.insertOrAssign(cp, gm);
        penX += cellW + 2;
    }
}

const GlyphMetrics* FontAtlas::findGlyph(u32 codepoint) const noexcept {
    return glyphs_.find(codepoint);
}

Vec2 FontAtlas::measureText(std::string_view utf8, f32 fontSize) const noexcept {
    if (utf8.empty()) {
        return {0.0f, fontSize};
    }
    const f32 scale = (basePixelHeight_ > 0.0f) ? (fontSize / basePixelHeight_) : 1.0f;
    f32 curX = 0.0f;
    f32 maxW = 0.0f;
    u32 lines = 1;
    const char* p = utf8.data();
    const char* end = p + utf8.size();
    while (p < end) {
        const u32 cp = decodeUtf8(p, end);
        if (cp == '\n') {
            if (curX > maxW) maxW = curX;
            curX = 0.0f;
            ++lines;
            continue;
        }
        if (const GlyphMetrics* g = findGlyph(cp)) {
            curX += g->advanceX * scale;
        } else {
            curX += fontSize * 0.55f;
        }
    }
    if (curX > maxW) maxW = curX;
    return {maxW, static_cast<f32>(lines) * fontSize * 1.25f};
}

} // namespace cyvitryx
