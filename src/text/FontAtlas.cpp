// CyVitryx - src/text/FontAtlas.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/text/FontAtlas.h"
#include "debug/Trace.h"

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

// ---------------------------------------------------------------------------
// sfnt structure validation (run before stb_truetype ever dereferences the buffer)
// ---------------------------------------------------------------------------
constexpr u32 kMaxCompositeDepth = 16;          // real fonts nest components 1-3 levels deep
constexpr u32 kMaxGlyphVertices = 1u << 16;     // bound on a fully expanded (composite) glyph outline

static u16 rdU16(const u8* p) noexcept { return static_cast<u16>((static_cast<u32>(p[0]) << 8) | p[1]); }
static i16 rdI16(const u8* p) noexcept { return static_cast<i16>(rdU16(p)); }
static u32 rdU32(const u8* p) noexcept {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) | (static_cast<u32>(p[2]) << 8) | p[3];
}

class SfntValidator {
public:
    SfntValidator(const u8* data, usize size, usize fontStart) noexcept : d_(data), size_(size), start_(fontStart) {}

    // Returns nullptr when the font is structurally safe for the stb_truetype calls FontAtlas makes, or a reason.
    const char* validate() {
        if (start_ > size_ || size_ - start_ < 12) return "truncated offset table";
        const u32 numTables = rdU16(d_ + start_ + 4);
        if (static_cast<u64>(numTables) * 16u > size_ - start_ - 12) return "table directory exceeds buffer";
        for (u32 i = 0; i < numTables; ++i) {
            const u8* rec = d_ + start_ + 12 + static_cast<usize>(i) * 16u;
            const u64 off = rdU32(rec + 8);
            const u64 len = rdU32(rec + 12);
            if (off + len > size_) return "table record exceeds buffer";
        }
        if (!find("cmap", cmap_) || !find("head", head_) || !find("hhea", hhea_) || !find("hmtx", hmtx_) ||
            !find("maxp", maxp_)) {
            return "missing required table (cmap/head/hhea/hmtx/maxp)";
        }
        if (head_.len < 54) return "head table too short";
        if (hhea_.len < 36) return "hhea table too short";
        if (maxp_.len < 6) return "maxp table too short";
        numGlyphs_ = rdU16(d_ + maxp_.off + 4);
        const i32 fheight = static_cast<i32>(rdI16(d_ + hhea_.off + 4)) - static_cast<i32>(rdI16(d_ + hhea_.off + 6));
        if (fheight <= 0) return "invalid hhea ascent/descent";

        const u32 numHMetrics = rdU16(d_ + hhea_.off + 34);
        if (numGlyphs_ > 0 && numHMetrics == 0) return "hhea.numberOfHMetrics is zero";
        const u64 hmtxNeed = static_cast<u64>(numHMetrics) * 4u +
                             (numGlyphs_ > numHMetrics ? static_cast<u64>(numGlyphs_ - numHMetrics) * 2u : 0u);
        if (hmtxNeed > hmtx_.len) return "hmtx table too short";

        if (const char* err = validateCmap()) return err;

        Table glyf{};
        if (find("glyf", glyf) && glyf.off != 0) {
            return validateGlyf(glyf);
        }
        Table cff{};
        if (!find("CFF ", cff) || cff.off == 0) return "no glyf or CFF outlines";
        // CFF charstrings are parsed by stb_truetype through its own (loosely bounded) reader: see FontAtlas.h.
        return nullptr;
    }

    [[nodiscard]] u32 numGlyphs() const noexcept { return numGlyphs_; }

private:
    struct Table {
        usize off = 0;
        usize len = 0;
    };

    // Mirrors stbtt__find_table: the first record with the tag wins.
    bool find(const char* tag, Table& out) const noexcept {
        const u32 numTables = rdU16(d_ + start_ + 4);
        for (u32 i = 0; i < numTables; ++i) {
            const u8* rec = d_ + start_ + 12 + static_cast<usize>(i) * 16u;
            if (std::memcmp(rec, tag, 4) == 0) {
                out.off = rdU32(rec + 8);
                out.len = rdU32(rec + 12);
                return true;
            }
        }
        return false;
    }

    // Validates the single cmap subtable stb_truetype will use, against the cmap table bounds, mirroring the reads
    // of stbtt_FindGlyphIndex. Selection reproduces stbtt_InitFont exactly: the encoding records are scanned in
    // order and the LAST MS Unicode BMP/full (3,1)/(3,10) or Unicode-platform (0,*) record wins; the last MS symbol
    // (3,0) record is the fallback when there is none. Other subtables (e.g. the format 14 Unicode Variation
    // Sequences of (0,5), common in CJK and emoji fonts) are never read by stb and are not validated.
    const char* validateCmap() const noexcept {
        if (cmap_.len < 4) return "cmap table too short";
        const u32 numSub = rdU16(d_ + cmap_.off + 2);
        if (4u + static_cast<u64>(numSub) * 8u > cmap_.len) return "cmap encoding records exceed table";
        bool haveUnicode = false;
        bool haveSymbol = false;
        u64 unicodeOff = 0;
        u64 symbolOff = 0;
        for (u32 i = 0; i < numSub; ++i) {
            const u8* rec = d_ + cmap_.off + 4 + static_cast<usize>(i) * 8u;
            const u16 platform = rdU16(rec);
            const u16 encoding = rdU16(rec + 2);
            if (platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10))) {
                haveUnicode = true;
                unicodeOff = rdU32(rec + 4);
            } else if (platform == 3 && encoding == 0) {
                haveSymbol = true;
                symbolOff = rdU32(rec + 4);
            }
        }
        if (!haveUnicode && !haveSymbol) return "no Unicode cmap subtable";
        const u64 subOff = haveUnicode ? unicodeOff : symbolOff;
        {
            if (subOff + 4 > cmap_.len) return "cmap subtable offset out of range";
            const u8* sub = d_ + cmap_.off + subOff;
            const u64 avail = cmap_.len - subOff;
            const u16 format = rdU16(sub);
            if (format == 0) {
                const u32 bytes = rdU16(sub + 2);
                if (bytes > avail) return "cmap format 0 out of range";
            } else if (format == 6) {
                if (avail < 10) return "cmap format 6 header out of range";
                const u64 count = rdU16(sub + 8);
                if (10u + count * 2u > avail) return "cmap format 6 out of range";
            } else if (format == 4) {
                if (avail < 14) return "cmap format 4 header out of range";
                const u32 segCount = rdU16(sub + 6) >> 1;
                const u32 searchRange = rdU16(sub + 8) >> 1;
                const u32 entrySelector = rdU16(sub + 10);
                const u32 rangeShift = rdU16(sub + 12) >> 1;
                if (segCount == 0) return "cmap format 4 has no segments";
                // stb's binary search trusts these header fields: require the exact spec relationship.
                if (entrySelector > 15 || searchRange != (1u << entrySelector) || searchRange > segCount ||
                    searchRange * 2u <= segCount || rangeShift != segCount - searchRange) {
                    return "cmap format 4 search parameters inconsistent";
                }
                const u64 arraysEnd = 16u + static_cast<u64>(segCount) * 8u;
                if (arraysEnd > avail) return "cmap format 4 arrays out of range";
                const usize endCount = 14;
                const usize startCount = 16 + static_cast<usize>(segCount) * 2u;
                const usize idRangeOffset = 16 + static_cast<usize>(segCount) * 6u;
                for (u32 s = 0; s < segCount; ++s) {
                    const u32 segStart = rdU16(sub + startCount + s * 2u);
                    const u32 segEnd = rdU16(sub + endCount + s * 2u);
                    const u32 ro = rdU16(sub + idRangeOffset + s * 2u);
                    if (ro == 0 || segStart > segEnd) continue;
                    const u64 last = idRangeOffset + s * 2u + static_cast<u64>(ro) + (segEnd - segStart) * 2u + 2u;
                    if (last > avail) return "cmap format 4 glyph id array out of range";
                }
            } else if (format == 12 || format == 13) {
                if (avail < 16) return "cmap format 12/13 header out of range";
                const u64 groups = rdU32(sub + 12);
                if (16u + groups * 12u > avail) return "cmap format 12/13 groups out of range";
            } else {
                return "unsupported cmap subtable format"; // stb_truetype asserts on these
            }
        }
        return nullptr;
    }

    // Validates loca/glyf so that every glyph outline stb_truetype may decode lies inside the glyf table, and that
    // composite glyphs form a shallow acyclic graph of bounded expanded size.
    const char* validateGlyf(const Table& glyf) {
        Table loca{};
        if (!find("loca", loca)) return "glyf font without loca";
        const u32 locFormat = rdU16(d_ + head_.off + 50);
        if (locFormat > 1) return "invalid head.indexToLocFormat";
        const u64 entrySize = locFormat == 0 ? 2u : 4u;
        if ((static_cast<u64>(numGlyphs_) + 1u) * entrySize > loca.len) return "loca table too short";

        auto locaAt = [&](u32 i) -> u64 {
            const u8* p = d_ + loca.off + static_cast<usize>(i) * entrySize;
            return locFormat == 0 ? static_cast<u64>(rdU16(p)) * 2u : static_cast<u64>(rdU32(p));
        };

        cost_.assign(numGlyphs_, 0u);
        state_.assign(numGlyphs_, 0u);
        children_.assign(numGlyphs_, {});
        std::vector<u8> flags;
        for (u32 g = 0; g < numGlyphs_; ++g) {
            const u64 a = locaAt(g);
            const u64 b = locaAt(g + 1);
            if (a == b) continue; // empty glyph (stb returns no outline)
            if (a > b || b > glyf.len) return "loca entry out of range";
            if (b - a < 10) return "glyph header truncated";
            const u8* gp = d_ + glyf.off + a;
            const u8* ge = d_ + glyf.off + b;
            const i32 numContours = rdI16(gp);
            if (numContours > 0) {
                const u8* endPts = gp + 10;
                if (static_cast<u64>(ge - gp) < 12u + static_cast<u64>(numContours) * 2u) return "glyph contours truncated";
                i32 prev = -1;
                for (i32 c = 0; c < numContours; ++c) {
                    const i32 e = rdU16(endPts + c * 2);
                    if (e <= prev) return "glyph contour end points not increasing";
                    prev = e;
                }
                const u32 numPoints = static_cast<u32>(prev) + 1u;
                const u8* p = endPts + numContours * 2;
                const u32 insLen = rdU16(p);
                p += 2;
                if (static_cast<u64>(ge - p) < insLen) return "glyph instructions truncated";
                p += insLen;
                flags.resize(numPoints);
                u32 repeat = 0;
                u8 f = 0;
                for (u32 i = 0; i < numPoints; ++i) {
                    if (repeat == 0) {
                        if (p >= ge) return "glyph flags truncated";
                        f = *p++;
                        if (f & 8u) {
                            if (p >= ge) return "glyph flags truncated";
                            repeat = *p++;
                        }
                    } else {
                        --repeat;
                    }
                    flags[i] = f;
                }
                u64 coordBytes = 0;
                for (u32 i = 0; i < numPoints; ++i) {
                    coordBytes += (flags[i] & 2u) ? 1u : ((flags[i] & 16u) ? 0u : 2u);
                    coordBytes += (flags[i] & 4u) ? 1u : ((flags[i] & 32u) ? 0u : 2u);
                }
                if (coordBytes > static_cast<u64>(ge - p)) return "glyph coordinates truncated";
                cost_[g] = numPoints + 2u * static_cast<u32>(numContours);
                if (cost_[g] > kMaxGlyphVertices) return "glyph outline too large";
            } else if (numContours < 0) {
                const u8* p = gp + 10;
                while (true) {
                    if (ge - p < 4) return "composite glyph component truncated";
                    const u16 cf = rdU16(p);
                    const u16 child = rdU16(p + 2);
                    p += 4;
                    if ((cf & 2u) == 0) return "composite point matching unsupported"; // stb asserts on it
                    usize extra = (cf & 1u) ? 4u : 2u;
                    if (cf & 8u) {
                        extra += 2u;
                    } else if (cf & 0x40u) {
                        extra += 4u;
                    } else if (cf & 0x80u) {
                        extra += 8u;
                    }
                    if (static_cast<usize>(ge - p) < extra) return "composite glyph component truncated";
                    p += extra;
                    if (child >= numGlyphs_) return "composite glyph references an invalid glyph";
                    children_[g].push_back(child);
                    if ((cf & 0x20u) == 0) break; // MORE_COMPONENTS
                }
                state_[g] = 3; // composite, cost resolved below
            }
        }
        for (u32 g = 0; g < numGlyphs_; ++g) {
            if (state_[g] == 3 && !resolveComposite(g, 0)) return "composite glyph cycle, depth or size limit exceeded";
        }
        return nullptr;
    }

    // Recursion bounded by kMaxCompositeDepth; each glyph is resolved once (memoized).
    bool resolveComposite(u32 g, u32 depth) {
        if (state_[g] == 2 || state_[g] == 0) return true; // resolved, or simple/empty
        if (state_[g] == 1 || depth > kMaxCompositeDepth) return false; // cycle or too deep
        state_[g] = 1;
        u64 total = 0;
        for (const u16 c : children_[g]) {
            if (!resolveComposite(c, depth + 1)) return false;
            total += cost_[c];
            if (total > kMaxGlyphVertices) return false;
        }
        cost_[g] = static_cast<u32>(total);
        state_[g] = 2;
        return true;
    }

    const u8* d_;
    usize size_;
    usize start_;
    Table cmap_{}, head_{}, hhea_{}, hmtx_{}, maxp_{};
    u32 numGlyphs_ = 0;
    std::vector<u32> cost_;
    std::vector<u8> state_; // 0 simple/empty, 1 visiting, 2 resolved composite, 3 unresolved composite
    std::vector<std::vector<u16>> children_;
};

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
    // Well-formed UTF-8 (Unicode Table 3-7): the lead byte fixes the length and the valid range of the second byte,
    // which rejects overlong forms (E0 80..9F, F0 80..8F), surrogates (ED A0..BF) and > U+10FFFF (F4 90.., F5..FF).
    u32 need = 0;
    u32 cp = 0;
    u8 lo = 0x80u;
    u8 hi = 0xBFu;
    if (c0 >= 0xC2u && c0 <= 0xDFu) {
        need = 1;
        cp = c0 & 0x1Fu;
    } else if (c0 >= 0xE0u && c0 <= 0xEFu) {
        need = 2;
        cp = c0 & 0x0Fu;
        if (c0 == 0xE0u) lo = 0xA0u;
        if (c0 == 0xEDu) hi = 0x9Fu;
    } else if (c0 >= 0xF0u && c0 <= 0xF4u) {
        need = 3;
        cp = c0 & 0x07u;
        if (c0 == 0xF0u) lo = 0x90u;
        if (c0 == 0xF4u) hi = 0x8Fu;
    } else {
        return kReplacementCodepoint; // stray continuation byte or invalid lead byte (C0, C1, F5..FF)
    }
    for (u32 i = 0; i < need; ++i) {
        if (ptr >= end) {
            return kReplacementCodepoint; // truncated sequence
        }
        const u8 c = static_cast<u8>(*ptr);
        if (c < lo || c > hi) {
            return kReplacementCodepoint; // do not consume: the byte starts the next character (e.g. '\n')
        }
        ++ptr;
        cp = (cp << 6) | (c & 0x3Fu);
        lo = 0x80u;
        hi = 0xBFu;
    }
    return cp;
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
    CYV_TRACE_SCOPE("CyVitryx.FontAtlas.loadFromMemory");
    if (fontBytes.empty()) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: empty font buffer");
    }
    // stb_truetype never receives the buffer size: check every header it reads before handing the bytes over.
    // stbtt_GetFontOffsetForIndex reads 12 bytes (16 for a 'ttcf' collection header).
    if (fontBytes.size() < 12 || (std::memcmp(fontBytes.data(), "ttcf", 4) == 0 && fontBytes.size() < 16)) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: truncated font header");
    }
    const int offset = stbtt_GetFontOffsetForIndex(fontBytes.data(), 0);
    if (offset < 0) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: invalid TTF/OTF data");
    }
    SfntValidator validator(fontBytes.data(), fontBytes.size(), static_cast<usize>(offset));
    if (const char* reason = validator.validate()) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Text", reason);
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: malformed font tables");
    }
    stbtt_fontinfo info{};
    if (!stbtt_InitFont(&info, fontBytes.data(), offset)) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: invalid TTF/OTF data");
    }
    const u32 numGlyphs = validator.numGlyphs();

    width_ = config.atlasWidth > 0 ? config.atlasWidth : 512;
    height_ = config.atlasHeight > 0 ? config.atlasHeight : 512;
    basePixelHeight_ = config.pixelHeight > 4.0f ? config.pixelHeight : 32.0f;
    pxRange_ = config.pxRange > 1.0f ? config.pxRange : 4.0f;
    mode_ = config.mode;

    pixels_.assign(static_cast<usize>(width_) * static_cast<usize>(height_) * 4u, 0u);
    glyphs_.clear();

    const f32 scale = stbtt_ScaleForPixelHeight(&info, basePixelHeight_);
    if (!(scale > 0.0f) || !std::isfinite(scale)) {
        return makeError(UiError::InvalidFont, "FontAtlas::loadFromMemory: invalid font scale");
    }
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
    u32 droppedGlyphs = 0;

    // 64-bit loop counter: lastCodepoint == UINT32_MAX must terminate. Codepoints stop at U+10FFFF.
    const u64 firstCp = config.firstCodepoint;
    const u64 lastCp = std::min<u64>(config.lastCodepoint, 0x10FFFFu);
    for (u64 cp64 = firstCp; cp64 <= lastCp; ++cp64) {
        const u32 cp = static_cast<u32>(cp64);
        const int glyph = stbtt_FindGlyphIndex(&info, static_cast<int>(cp));
        // Glyph 0 is .notdef: rasterizing it once per unmapped codepoint wastes the atlas. Indices beyond maxp
        // (forged cmap) are rejected as well, since stb does not range-check hmtx lookups.
        if (glyph <= 0 || static_cast<u32>(glyph) >= numGlyphs) {
            continue;
        }

        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&info, glyph, &adv, &lsb);

        GlyphMetrics gm{};
        gm.codepoint = cp;
        gm.advanceX = static_cast<f32>(adv) * scale;

        // Check the padded bitmap box before stb allocates it (w * h is computed in int by stb).
        int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
        stbtt_GetGlyphBitmapBox(&info, glyph, scale, scale, &bx0, &by0, &bx1, &by1);
        const i64 boxW = static_cast<i64>(bx1) - bx0 + 2 * sdfPad;
        const i64 boxH = static_cast<i64>(by1) - by0 + 2 * sdfPad;
        const i64 usableW = static_cast<i64>(width_) - 2 * static_cast<i64>(config.paddingPx);
        const i64 usableH = static_cast<i64>(height_) - 2 * static_cast<i64>(config.paddingPx);
        const bool hasInk = !stbtt_IsGlyphEmpty(&info, glyph);
        if (hasInk && (boxW > usableW || boxH > usableH)) {
            ++droppedGlyphs; // can never fit, whatever the packing
            glyphs_.insertOrAssign(cp, gm);
            continue;
        }

        // stbtt_GetGlyphSDF returns no bitmap for an empty box; otherwise its tile is exactly the padded bitmap box
        // with origin (bx0 - pad, by0 - pad). Packing is decided from that box BEFORE the (costly) SDF is generated,
        // so a full atlas no longer computes and discards an SDF for every remaining codepoint.
        const bool hasTile = hasInk && bx0 != bx1 && by0 != by1;
        int gw = 0, gh = 0, xoff = 0, yoff = 0;
        if (hasTile) {
            gw = static_cast<int>(boxW);
            gh = static_cast<int>(boxH);
            xoff = bx0 - sdfPad;
            yoff = by0 - sdfPad;
        }
        gm.bearing = {static_cast<f32>(xoff), ascent_ + static_cast<f32>(yoff)};
        gm.size = {static_cast<f32>(gw), static_cast<f32>(gh)};

        unsigned char* sdfBitmap = nullptr;
        if (hasTile && gw > 0 && gh > 0) {
            if (penX + static_cast<u32>(gw) + config.paddingPx > width_) {
                penX = config.paddingPx;
                penY += rowH + config.paddingPx;
                rowH = 0;
            }
            const bool fits = penX + static_cast<u32>(gw) + config.paddingPx <= width_ &&
                              penY + static_cast<u32>(gh) + config.paddingPx <= height_;
            bool placed = false;
            if (fits) {
                int sw = 0, sh = 0, sx = 0, sy = 0;
                sdfBitmap = stbtt_GetGlyphSDF(&info, scale, glyph, sdfPad, 128, pixelDistScale, &sw, &sh, &sx, &sy);
                // Always true with the vendored stb (same box computation); a mismatched tile is never written.
                placed = sdfBitmap != nullptr && sw == gw && sh == gh && sx == xoff && sy == yoff;
            }
            if (placed) {
                if (mode_ == AtlasMode::Msdf) {
                    stbtt_vertex* verts = nullptr;
                    const int numVerts = stbtt_GetGlyphShape(&info, glyph, &verts);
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
            } else {
                ++droppedGlyphs; // atlas full: keep advance metrics so layout stays correct, no SDF generated
            }
        }
        if (sdfBitmap) {
            stbtt_FreeSDF(sdfBitmap, nullptr);
        }

        glyphs_.insertOrAssign(cp, gm);
    }

    if (droppedGlyphs > 0) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Text", "Font atlas too small: some glyphs were not rasterized");
        return makeError(UiError::InvalidFont,
                         "FontAtlas::loadFromMemory: atlas full, increase atlasWidth/atlasHeight or reduce pixelHeight");
    }
    return Status::success();
}

void FontAtlas::buildFallbackAsciiAtlas(const FontAtlasConfig& config) {
    CYV_TRACE_SCOPE("CyVitryx.FontAtlas.buildFallbackAsciiAtlas");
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
