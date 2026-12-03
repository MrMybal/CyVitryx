// CyVitryx - src/document/UiDocument.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/document/UiDocument.h"
#include "debug/Trace.h"

#include <cysokl/hash/Hash.h>
#include <cysokl/platform/Endian.h>

#include <cfloat>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <system_error>
#include <type_traits>

namespace cyvitryx {

// ===========================================================================
// Minimal strict zero-dependency JSON AST + recursive-descent parser & writer
// ===========================================================================
namespace {

// JSON nesting budget: a node at depth k sits at JSON depth 2 + 2k and its deepest field adds 4 more levels.
constexpr u32 kMaxJsonDepth = 2u * kUiDocMaxDepth + 16u;

struct JsonValue {
    enum class Type : u8 { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolVal = false;
    f64 numVal = 0.0;
    std::string_view numText; // raw number lexeme (aliases the parsed source) for exact f32 parsing
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::vector<std::pair<std::string, JsonValue>> objVal;

    [[nodiscard]] const JsonValue* find(std::string_view key) const noexcept {
        if (type != Type::Object) return nullptr;
        for (const auto& [k, v] : objVal) {
            if (k == key) return &v;
        }
        return nullptr;
    }
};

static void appendUtf8(std::string& out, u32 cp) {
    if (cp < 0x80u) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000u) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

class JsonParser {
public:
    explicit JsonParser(std::string_view src) : src_(src) {
        // Tolerate a UTF-8 byte order mark (written by many Windows editors).
        if (src_.size() >= 3 && static_cast<u8>(src_[0]) == 0xEFu && static_cast<u8>(src_[1]) == 0xBBu &&
            static_cast<u8>(src_[2]) == 0xBFu) {
            pos_ = 3;
        }
    }

    bool parse(JsonValue& out) {
        skipWs();
        if (!parseValue(out, 0)) return false;
        skipWs();
        return pos_ == src_.size();
    }

private:
    void skipWs() noexcept {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool match(char ch) noexcept {
        skipWs();
        if (pos_ < src_.size() && src_[pos_] == ch) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool parseValue(JsonValue& out, u32 depth) {
        skipWs();
        if (pos_ >= src_.size()) return false;
        const char c = src_[pos_];
        if (c == '{' || c == '[') {
            // Bounded recursion: hostile input such as 100k '[' fails cleanly instead of overflowing the stack.
            if (depth >= kMaxJsonDepth) return false;
            return c == '{' ? parseObject(out, depth + 1) : parseArray(out, depth + 1);
        }
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return parseString(out.strVal);
        }
        if (c == 't' && src_.substr(pos_, 4) == "true") {
            pos_ += 4;
            out.type = JsonValue::Type::Bool;
            out.boolVal = true;
            return true;
        }
        if (c == 'f' && src_.substr(pos_, 5) == "false") {
            pos_ += 5;
            out.type = JsonValue::Type::Bool;
            out.boolVal = false;
            return true;
        }
        if (c == 'n' && src_.substr(pos_, 4) == "null") {
            pos_ += 4;
            out.type = JsonValue::Type::Null;
            return true;
        }
        return parseNumber(out);
    }

    bool parseHex4(u32& out) noexcept {
        if (src_.size() - pos_ < 4) return false;
        u32 v = 0;
        for (int i = 0; i < 4; ++i) {
            const char h = src_[pos_++];
            v <<= 4;
            if (h >= '0' && h <= '9') {
                v |= static_cast<u32>(h - '0');
            } else if (h >= 'a' && h <= 'f') {
                v |= static_cast<u32>(10 + (h - 'a'));
            } else if (h >= 'A' && h <= 'F') {
                v |= static_cast<u32>(10 + (h - 'A'));
            } else {
                return false;
            }
        }
        out = v;
        return true;
    }

    bool parseString(std::string& out) {
        if (!match('"')) return false;
        out.clear();
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') return true;
            if (c != '\\') {
                // Raw control characters are tolerated for compatibility with files written by older versions.
                out.push_back(c);
                continue;
            }
            if (pos_ >= src_.size()) return false;
            const char esc = src_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                u32 cp = 0;
                if (!parseHex4(cp)) return false;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    // High surrogate: combine with a following \uDC00-\uDFFF low surrogate when present,
                    // otherwise emit U+FFFD (lone surrogates cannot be encoded in UTF-8).
                    const u32 hi = cp;
                    cp = 0xFFFDu;
                    if (src_.size() - pos_ >= 6 && src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                        const usize save = pos_;
                        pos_ += 2;
                        u32 lo = 0;
                        if (parseHex4(lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
                            cp = 0x10000u + ((hi - 0xD800u) << 10) + (lo - 0xDC00u);
                        } else {
                            pos_ = save; // not a low surrogate: decode it on its own on the next iteration
                        }
                    }
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    cp = 0xFFFDu; // lone low surrogate
                }
                appendUtf8(out, cp);
                break;
            }
            default: return false; // invalid escape sequence
            }
        }
        return false;
    }

    static bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }

    bool parseNumber(JsonValue& out) {
        // Strict RFC 8259 grammar: -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?
        const usize start = pos_;
        const usize n = src_.size();
        if (pos_ < n && src_[pos_] == '-') ++pos_;
        if (pos_ >= n || !isDigit(src_[pos_])) return false;
        if (src_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < n && isDigit(src_[pos_])) ++pos_;
        }
        if (pos_ < n && src_[pos_] == '.') {
            ++pos_;
            if (pos_ >= n || !isDigit(src_[pos_])) return false;
            while (pos_ < n && isDigit(src_[pos_])) ++pos_;
        }
        bool negExponent = false;
        if (pos_ < n && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < n && (src_[pos_] == '-' || src_[pos_] == '+')) {
                negExponent = src_[pos_] == '-';
                ++pos_;
            }
            if (pos_ >= n || !isDigit(src_[pos_])) return false;
            while (pos_ < n && isDigit(src_[pos_])) ++pos_;
        }
        out.type = JsonValue::Type::Number;
        out.numText = src_.substr(start, pos_ - start);
        const char* first = out.numText.data();
        const char* last = first + out.numText.size();
        f64 v = 0.0;
        const auto res = std::from_chars(first, last, v); // locale-independent (unlike strtod)
        if (res.ec == std::errc::result_out_of_range) {
            v = negExponent ? 0.0 : std::numeric_limits<f64>::infinity();
            if (src_[start] == '-') v = -v;
        } else if (res.ec != std::errc{} || res.ptr != last) {
            return false;
        }
        out.numVal = v;
        return true;
    }

    bool parseArray(JsonValue& out, u32 depth) {
        if (!match('[')) return false;
        out.type = JsonValue::Type::Array;
        out.arrVal.clear();
        if (match(']')) return true;
        while (true) {
            JsonValue elem;
            if (!parseValue(elem, depth)) return false;
            out.arrVal.push_back(std::move(elem));
            if (match(']')) return true;
            if (!match(',')) return false;
        }
    }

    bool parseObject(JsonValue& out, u32 depth) {
        if (!match('{')) return false;
        out.type = JsonValue::Type::Object;
        out.objVal.clear();
        if (match('}')) return true;
        while (true) {
            std::string key;
            if (!parseString(key)) return false;
            if (!match(':')) return false;
            JsonValue val;
            if (!parseValue(val, depth)) return false;
            out.objVal.emplace_back(std::move(key), std::move(val));
            if (match('}')) return true;
            if (!match(',')) return false;
        }
    }

    std::string_view src_;
    usize pos_ = 0;
};

static void appendEscaped(std::string& out, std::string_view s) {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<u8>(c) < 0x20u) {
                out += "\\u00";
                out.push_back(kHex[(static_cast<u8>(c) >> 4) & 0xFu]);
                out.push_back(kHex[static_cast<u8>(c) & 0xFu]);
            } else {
                out.push_back(c);
            }
            break;
        }
    }
    out.push_back('"');
}

static void appendIndent(std::string& out, u32 depth) { out.append(static_cast<usize>(depth) * 2u, ' '); }

// Shortest round-trip-exact, locale-independent float. JSON has no NaN/Infinity literals, so non-finite values are
// written as the strings "NaN", "Infinity" and "-Infinity" (accepted back by readF32).
static void appendFloat(std::string& out, f32 v) {
    if (std::isnan(v)) {
        out += "\"NaN\"";
        return;
    }
    if (std::isinf(v)) {
        out += v > 0.0f ? "\"Infinity\"" : "\"-Infinity\"";
        return;
    }
    char buf[32];
    const auto res = std::to_chars(buf, buf + sizeof(buf), v);
    out.append(buf, res.ptr);
}

static void appendUint(std::string& out, u64 v) {
    char buf[24];
    const auto res = std::to_chars(buf, buf + sizeof(buf), v);
    out.append(buf, res.ptr);
}

static void appendInt(std::string& out, i64 v) {
    char buf[24];
    const auto res = std::to_chars(buf, buf + sizeof(buf), v);
    out.append(buf, res.ptr);
}

static void appendBool(std::string& out, bool b) { out += b ? "true" : "false"; }

static void appendFloat2(std::string& out, f32 a, f32 b) {
    out.push_back('[');
    appendFloat(out, a);
    out += ", ";
    appendFloat(out, b);
    out.push_back(']');
}

static void appendFloat4(std::string& out, f32 a, f32 b, f32 c, f32 d) {
    out.push_back('[');
    appendFloat(out, a);
    out += ", ";
    appendFloat(out, b);
    out += ", ";
    appendFloat(out, c);
    out += ", ";
    appendFloat(out, d);
    out.push_back(']');
}

static void appendLength(std::string& out, Length len) {
    out += "{\"v\": ";
    appendFloat(out, len.value);
    out += ", \"u\": ";
    appendUint(out, static_cast<u32>(len.unit));
    out.push_back('}');
}

// True when the subtree rooted at `n` (at nesting `depth`) goes deeper than kUiDocMaxDepth.
// The recursion itself is bounded by kUiDocMaxDepth + 2 frames.
static bool exceedsMaxDepth(const UiDocNode& n, u32 depth) noexcept {
    if (depth > kUiDocMaxDepth) return true;
    for (const auto& c : n.children) {
        if (exceedsMaxDepth(c, depth + 1)) return true;
    }
    return false;
}

static void writeDocNodeJson(std::string& out, const UiDocNode& n, u32 depth) {
    out += "{\n";
    auto field = [&](std::string_view key) {
        appendIndent(out, depth + 1);
        appendEscaped(out, key);
        out += ": ";
    };

    field("kind");
    appendEscaped(out, toString(n.kind));
    out += ",\n";

    field("name");
    appendEscaped(out, n.name);
    out += ",\n";

    field("idKey");
    appendEscaped(out, n.idKey);
    out += ",\n";

    field("styleClasses");
    out.push_back('[');
    for (usize i = 0; i < n.styleClasses.size(); ++i) {
        if (i > 0) out += ", ";
        appendEscaped(out, n.styleClasses[i]);
    }
    out += "],\n";

    field("layer");
    appendUint(out, static_cast<u32>(n.layer));
    out += ",\n";
    field("zOrder");
    appendInt(out, n.zOrder);
    out += ",\n";
    field("flags");
    out.push_back('[');
    appendBool(out, n.interactive);
    out += ", ";
    appendBool(out, n.focusable);
    out += ", ";
    appendBool(out, n.clipChildren);
    out += ", ";
    appendBool(out, n.draggable);
    out += ", ";
    appendBool(out, n.dropTarget);
    out += "],\n";

    field("transform");
    out += "{\"t\": ";
    appendFloat2(out, n.transform.translation.x, n.transform.translation.y);
    out += ", \"s\": ";
    appendFloat2(out, n.transform.scale.x, n.transform.scale.y);
    out += ", \"p\": ";
    appendFloat2(out, n.transform.pivot.x, n.transform.pivot.y);
    out += ", \"r\": ";
    appendFloat(out, n.transform.rotationRad);
    out += "},\n";

    field("layout");
    out += "{\"mode\": ";
    appendUint(out, static_cast<u32>(n.layoutMode));
    out += ", \"w\": ";
    appendLength(out, n.width);
    out += ", \"h\": ";
    appendLength(out, n.height);
    out += ", \"pad\": ";
    appendFloat4(out, n.padding.left, n.padding.top, n.padding.right, n.padding.bottom);
    out += ", \"mar\": ";
    appendFloat4(out, n.margin.left, n.margin.top, n.margin.right, n.margin.bottom);
    out += ", \"grow\": ";
    appendFloat(out, n.flexGrow);
    out += ", \"shrink\": ";
    appendFloat(out, n.flexShrink);
    out += ", \"dir\": ";
    appendUint(out, static_cast<u32>(n.flexDirection));
    out += ", \"justify\": ";
    appendUint(out, static_cast<u32>(n.justify));
    out += ", \"align\": ";
    appendUint(out, static_cast<u32>(n.alignItems));
    out += ", \"rgap\": ";
    appendFloat(out, n.rowGap);
    out += ", \"cgap\": ";
    appendFloat(out, n.columnGap);
    out += ", \"gridCols\": ";
    appendUint(out, n.gridAutoColumns);
    out += ", \"anchorMinMax\": ";
    appendFloat4(out, n.anchor.minX, n.anchor.minY, n.anchor.maxX, n.anchor.maxY);
    out += ", \"anchorOff\": ";
    appendFloat4(out, n.anchor.offsetLeft, n.anchor.offsetTop, n.anchor.offsetRight, n.anchor.offsetBottom);
    out += ", \"anchorPivot\": ";
    appendFloat2(out, n.anchor.pivot.x, n.anchor.pivot.y);
    out += "},\n";

    field("style");
    out += "{\"hasBg\": ";
    appendBool(out, n.hasBackground);
    out += ", \"bg\": ";
    appendFloat4(out, n.backgroundColor.r, n.backgroundColor.g, n.backgroundColor.b, n.backgroundColor.a);
    out += ", \"hasBorder\": ";
    appendBool(out, n.hasBorder);
    out += ", \"bw\": ";
    appendFloat(out, n.borderWidth);
    out += ", \"bc\": ";
    appendFloat4(out, n.borderColor.r, n.borderColor.g, n.borderColor.b, n.borderColor.a);
    out += ", \"hasRad\": ";
    appendBool(out, n.hasCornerRadii);
    out += ", \"rad\": ";
    appendFloat4(out, n.cornerRadii.topLeft, n.cornerRadii.topRight, n.cornerRadii.bottomRight, n.cornerRadii.bottomLeft);
    out += ", \"hasOp\": ";
    appendBool(out, n.hasOpacity);
    out += ", \"op\": ";
    appendFloat(out, n.opacity);
    out += ", \"hasTc\": ";
    appendBool(out, n.hasTextColor);
    out += ", \"tc\": ";
    appendFloat4(out, n.textColor.r, n.textColor.g, n.textColor.b, n.textColor.a);
    out += ", \"hasFs\": ";
    appendBool(out, n.hasFontSize);
    out += ", \"fs\": ";
    appendFloat(out, n.fontSize);
    out += ", \"lh\": ";
    appendFloat(out, n.lineHeight);
    out += ", \"vis\": ";
    appendUint(out, static_cast<u32>(n.visibility));
    out += "},\n";

    field("material");
    out += "{\"name\": ";
    appendEscaped(out, n.materialName);
    out += ", \"blurEnabled\": ";
    appendBool(out, n.backdrop.enabled);
    out += ", \"blurRadius\": ";
    appendFloat(out, n.backdrop.blurRadius);
    out += ", \"scalars\": [";
    for (usize i = 0; i < n.materialScalars.size(); ++i) {
        if (i > 0) out += ", ";
        out += "{\"k\": ";
        appendEscaped(out, n.materialScalars[i].name);
        out += ", \"v\": ";
        appendFloat(out, n.materialScalars[i].value);
        out.push_back('}');
    }
    out += "], \"vecs\": [";
    for (usize i = 0; i < n.materialVecs.size(); ++i) {
        if (i > 0) out += ", ";
        out += "{\"k\": ";
        appendEscaped(out, n.materialVecs[i].name);
        out += ", \"v\": ";
        appendFloat4(out, n.materialVecs[i].value.x, n.materialVecs[i].value.y, n.materialVecs[i].value.z,
                     n.materialVecs[i].value.w);
        out.push_back('}');
    }
    out += "]},\n";

    field("content");
    out += "{\"text\": ";
    appendEscaped(out, n.text);
    out += ", \"i18n\": ";
    appendEscaped(out, n.localizationKey);
    out += ", \"bind\": ";
    appendEscaped(out, n.bindingExpr);
    out += ", \"val\": ";
    appendFloat(out, n.value);
    out += ", \"min\": ";
    appendFloat(out, n.minValue);
    out += ", \"max\": ";
    appendFloat(out, n.maxValue);
    out += ", \"checked\": ";
    appendBool(out, n.checked);
    out += "},\n";

    field("children");
    out.push_back('[');
    if (!n.children.empty()) {
        out.push_back('\n');
        for (usize i = 0; i < n.children.size(); ++i) {
            appendIndent(out, depth + 2);
            writeDocNodeJson(out, n.children[i], depth + 2);
            if (i + 1 < n.children.size()) out.push_back(',');
            out.push_back('\n');
        }
        appendIndent(out, depth + 1);
    }
    out += "]\n";
    appendIndent(out, depth);
    out.push_back('}');
}

// ---------------------------------------------------------------------------
// Typed, range-checked JSON field readers (a missing or ill-typed field keeps the current value)
// ---------------------------------------------------------------------------
static f32 narrowToF32(f64 d) noexcept {
    if (std::isnan(d)) return std::numeric_limits<f32>::quiet_NaN();
    if (d > static_cast<f64>(FLT_MAX)) return std::numeric_limits<f32>::infinity();
    if (d < -static_cast<f64>(FLT_MAX)) return -std::numeric_limits<f32>::infinity();
    return static_cast<f32>(d);
}

static f32 readF32(const JsonValue* v, f32 fallback) noexcept {
    if (!v) return fallback;
    if (v->type == JsonValue::Type::Number) {
        // Parse the lexeme directly as float: exact round-trip of the shortest representation written by appendFloat.
        f32 f = 0.0f;
        const char* first = v->numText.data();
        const char* last = first + v->numText.size();
        const auto res = std::from_chars(first, last, f);
        if (res.ec == std::errc{} && res.ptr == last) return f;
        return narrowToF32(v->numVal); // over/underflow: saturate to +-inf / round to (signed) zero
    }
    if (v->type == JsonValue::Type::String) {
        if (v->strVal == "NaN") return std::numeric_limits<f32>::quiet_NaN();
        if (v->strVal == "Infinity") return std::numeric_limits<f32>::infinity();
        if (v->strVal == "-Infinity") return -std::numeric_limits<f32>::infinity();
    }
    return fallback;
}

static void readF32Into(const JsonValue* v, f32& inOut) noexcept { inOut = readF32(v, inOut); }

// Integer field in [minV, maxV]; anything else (non-number, NaN, out of range) yields `fallback`.
template <typename T>
static T readInt(const JsonValue* v, i64 minV, i64 maxV, T fallback) noexcept {
    if (!v || v->type != JsonValue::Type::Number || !std::isfinite(v->numVal)) return fallback;
    const f64 t = std::trunc(v->numVal);
    if (t < static_cast<f64>(minV) || t > static_cast<f64>(maxV)) return fallback;
    return static_cast<T>(static_cast<i64>(t));
}

// Enum field whose valid underlying values are [0, maxValue]; invalid values yield `fallback`.
template <typename E>
static E readEnum(const JsonValue* v, E maxValue, E fallback) noexcept {
    using U = std::underlying_type_t<E>;
    const i64 raw = readInt<i64>(v, 0, static_cast<i64>(static_cast<U>(maxValue)), -1);
    return raw < 0 ? fallback : static_cast<E>(static_cast<U>(raw));
}

static void readBoolInto(const JsonValue* v, bool& inOut) noexcept {
    if (v && v->type == JsonValue::Type::Bool) inOut = v->boolVal;
}

static void readStringInto(const JsonValue* v, std::string& inOut) {
    if (v && v->type == JsonValue::Type::String) inOut = v->strVal;
}

static void readFloat2(const JsonValue* v, f32& a, f32& b) noexcept {
    if (!v || v->type != JsonValue::Type::Array || v->arrVal.size() < 2) return;
    readF32Into(&v->arrVal[0], a);
    readF32Into(&v->arrVal[1], b);
}

static void readFloat4(const JsonValue* v, f32& a, f32& b, f32& c, f32& d) noexcept {
    if (!v || v->type != JsonValue::Type::Array || v->arrVal.size() < 4) return;
    readF32Into(&v->arrVal[0], a);
    readF32Into(&v->arrVal[1], b);
    readF32Into(&v->arrVal[2], c);
    readF32Into(&v->arrVal[3], d);
}

static Length readLength(const JsonValue* v) noexcept {
    if (!v || v->type != JsonValue::Type::Object) return Length::autoSize();
    Length out{};
    readF32Into(v->find("v"), out.value);
    out.unit = readEnum(v->find("u"), LengthUnit::Fraction, LengthUnit::Auto);
    return out;
}

static bool readDocNodeJson(const JsonValue& j, UiDocNode& n, u32 depth) {
    if (j.type != JsonValue::Type::Object || depth > kUiDocMaxDepth) return false;
    if (const auto* v = j.find("kind"); v && v->type == JsonValue::Type::String) {
        n.kind = widgetKindFromString(v->strVal);
    }
    readStringInto(j.find("name"), n.name);
    readStringInto(j.find("idKey"), n.idKey);
    if (const auto* v = j.find("styleClasses"); v && v->type == JsonValue::Type::Array) {
        n.styleClasses.clear();
        for (const auto& c : v->arrVal) {
            if (c.type == JsonValue::Type::String) n.styleClasses.push_back(c.strVal);
        }
    }
    n.layer = static_cast<UiLayer>(readInt<u16>(j.find("layer"), 0, 0xFFFF, static_cast<u16>(n.layer)));
    n.zOrder = readInt<i32>(j.find("zOrder"), std::numeric_limits<i32>::min(), std::numeric_limits<i32>::max(),
                            n.zOrder);
    if (const auto* v = j.find("flags"); v && v->type == JsonValue::Type::Array && v->arrVal.size() >= 5) {
        readBoolInto(&v->arrVal[0], n.interactive);
        readBoolInto(&v->arrVal[1], n.focusable);
        readBoolInto(&v->arrVal[2], n.clipChildren);
        readBoolInto(&v->arrVal[3], n.draggable);
        readBoolInto(&v->arrVal[4], n.dropTarget);
    }
    // Schema v2 (absent from v1 files: the transform stays identity).
    if (const auto* t = j.find("transform"); t && t->type == JsonValue::Type::Object) {
        readFloat2(t->find("t"), n.transform.translation.x, n.transform.translation.y);
        readFloat2(t->find("s"), n.transform.scale.x, n.transform.scale.y);
        readFloat2(t->find("p"), n.transform.pivot.x, n.transform.pivot.y);
        readF32Into(t->find("r"), n.transform.rotationRad);
    }
    if (const auto* l = j.find("layout"); l && l->type == JsonValue::Type::Object) {
        n.layoutMode = readEnum(l->find("mode"), LayoutMode::Canvas, n.layoutMode);
        n.width = readLength(l->find("w"));
        n.height = readLength(l->find("h"));
        readFloat4(l->find("pad"), n.padding.left, n.padding.top, n.padding.right, n.padding.bottom);
        readFloat4(l->find("mar"), n.margin.left, n.margin.top, n.margin.right, n.margin.bottom);
        readF32Into(l->find("grow"), n.flexGrow);
        readF32Into(l->find("shrink"), n.flexShrink);
        n.flexDirection = readEnum(l->find("dir"), FlexDirection::ColumnReverse, n.flexDirection);
        n.justify = readEnum(l->find("justify"), JustifyContent::SpaceEvenly, n.justify);
        n.alignItems = readEnum(l->find("align"), AlignItems::FlexEnd, n.alignItems);
        readF32Into(l->find("rgap"), n.rowGap);
        readF32Into(l->find("cgap"), n.columnGap);
        n.gridAutoColumns = readInt<u16>(l->find("gridCols"), 0, 0xFFFF, n.gridAutoColumns);
        readFloat4(l->find("anchorMinMax"), n.anchor.minX, n.anchor.minY, n.anchor.maxX, n.anchor.maxY);
        readFloat4(l->find("anchorOff"), n.anchor.offsetLeft, n.anchor.offsetTop, n.anchor.offsetRight,
                   n.anchor.offsetBottom);
        readFloat2(l->find("anchorPivot"), n.anchor.pivot.x, n.anchor.pivot.y);
    }
    if (const auto* s = j.find("style"); s && s->type == JsonValue::Type::Object) {
        readBoolInto(s->find("hasBg"), n.hasBackground);
        readFloat4(s->find("bg"), n.backgroundColor.r, n.backgroundColor.g, n.backgroundColor.b, n.backgroundColor.a);
        readBoolInto(s->find("hasBorder"), n.hasBorder);
        readF32Into(s->find("bw"), n.borderWidth);
        readFloat4(s->find("bc"), n.borderColor.r, n.borderColor.g, n.borderColor.b, n.borderColor.a);
        readBoolInto(s->find("hasRad"), n.hasCornerRadii);
        readFloat4(s->find("rad"), n.cornerRadii.topLeft, n.cornerRadii.topRight, n.cornerRadii.bottomRight,
                   n.cornerRadii.bottomLeft);
        readBoolInto(s->find("hasOp"), n.hasOpacity);
        readF32Into(s->find("op"), n.opacity);
        readBoolInto(s->find("hasTc"), n.hasTextColor);
        readFloat4(s->find("tc"), n.textColor.r, n.textColor.g, n.textColor.b, n.textColor.a);
        readBoolInto(s->find("hasFs"), n.hasFontSize);
        readF32Into(s->find("fs"), n.fontSize);
        readF32Into(s->find("lh"), n.lineHeight); // schema v2
        n.visibility = readEnum(s->find("vis"), Visibility::Collapsed, n.visibility);
    }
    if (const auto* m = j.find("material"); m && m->type == JsonValue::Type::Object) {
        readStringInto(m->find("name"), n.materialName);
        readBoolInto(m->find("blurEnabled"), n.backdrop.enabled);
        readF32Into(m->find("blurRadius"), n.backdrop.blurRadius);
        if (const auto* sc = m->find("scalars"); sc && sc->type == JsonValue::Type::Array) {
            n.materialScalars.clear();
            for (const auto& item : sc->arrVal) {
                const auto* k = item.find("k");
                const auto* v = item.find("v");
                if (k && v && k->type == JsonValue::Type::String) {
                    n.materialScalars.push_back({k->strVal, readF32(v, 0.0f)});
                }
            }
        }
        if (const auto* vc = m->find("vecs"); vc && vc->type == JsonValue::Type::Array) {
            n.materialVecs.clear();
            for (const auto& item : vc->arrVal) {
                const auto* k = item.find("k");
                const auto* v = item.find("v");
                if (k && v && k->type == JsonValue::Type::String) {
                    Vec4 vec{};
                    readFloat4(v, vec.x, vec.y, vec.z, vec.w);
                    n.materialVecs.push_back({k->strVal, vec});
                }
            }
        }
    }
    if (const auto* c = j.find("content"); c && c->type == JsonValue::Type::Object) {
        readStringInto(c->find("text"), n.text);
        readStringInto(c->find("i18n"), n.localizationKey);
        readStringInto(c->find("bind"), n.bindingExpr);
        readF32Into(c->find("val"), n.value);
        readF32Into(c->find("min"), n.minValue);
        readF32Into(c->find("max"), n.maxValue);
        readBoolInto(c->find("checked"), n.checked);
    }
    if (const auto* ch = j.find("children"); ch && ch->type == JsonValue::Type::Array) {
        n.children.clear();
        n.children.reserve(ch->arrVal.size());
        for (const auto& childJson : ch->arrVal) {
            UiDocNode cn{};
            if (!readDocNodeJson(childJson, cn, depth + 1)) return false;
            n.children.push_back(std::move(cn));
        }
    }
    return true;
}

// ===========================================================================
// Binary writer/reader helpers (little-endian via cysokl::Endian)
// ===========================================================================
constexpr usize kBinHeaderSize = 16; // magic u32 + schema u32 + XXH64 u64
constexpr usize kV2NodeExtraBytes = 8 * sizeof(f32); // transform (7 x f32) + lineHeight

struct BinWriter {
    std::vector<u8>& buf;
    template <typename T>
    void writePod(T v) {
        const usize off = buf.size();
        buf.resize(off + sizeof(T));
        cysokl::storeLE<T>(buf.data() + off, v);
    }
    void writeBool(bool b) { buf.push_back(b ? 1u : 0u); }
    void writeString(std::string_view s) {
        writePod<u32>(static_cast<u32>(s.size()));
        buf.insert(buf.end(), reinterpret_cast<const u8*>(s.data()),
                   reinterpret_cast<const u8*>(s.data()) + s.size());
    }
    void writeColor(Color c) {
        writePod<f32>(c.r);
        writePod<f32>(c.g);
        writePod<f32>(c.b);
        writePod<f32>(c.a);
    }
    void writeEdges(Edges e) {
        writePod<f32>(e.left);
        writePod<f32>(e.top);
        writePod<f32>(e.right);
        writePod<f32>(e.bottom);
    }
    void writeLength(Length l) {
        writePod<f32>(l.value);
        writePod<u8>(static_cast<u8>(l.unit));
    }
};

struct BinReader {
    cysokl::Span<const u8> data;
    usize pos = 0;

    [[nodiscard]] usize remaining() const noexcept { return data.size() - pos; }

    template <typename T>
    bool readPod(T& out) noexcept {
        if (sizeof(T) > remaining()) return false;
        out = cysokl::loadLE<T>(data.data() + pos);
        pos += sizeof(T);
        return true;
    }
    bool readBool(bool& out) noexcept {
        u8 b = 0;
        if (!readPod<u8>(b)) return false;
        out = (b != 0);
        return true;
    }
    bool readString(std::string& out) {
        u32 len = 0;
        if (!readPod<u32>(len) || len > remaining()) return false;
        out.assign(reinterpret_cast<const char*>(data.data() + pos), len);
        pos += len;
        return true;
    }
    bool readColor(Color& c) noexcept {
        return readPod(c.r) && readPod(c.g) && readPod(c.b) && readPod(c.a);
    }
    bool readEdges(Edges& e) noexcept {
        return readPod(e.left) && readPod(e.top) && readPod(e.right) && readPod(e.bottom);
    }
    bool readLength(Length& l) noexcept {
        u8 u = 0;
        if (!readPod(l.value) || !readPod(u) || u > static_cast<u8>(LengthUnit::Fraction)) return false;
        l.unit = static_cast<LengthUnit>(u);
        return true;
    }
    // Validates an element count against the bytes left *before* any allocation: a forged count can never request
    // more elements than the remaining payload could possibly encode.
    [[nodiscard]] bool countFits(u32 count, usize minElemBytes) const noexcept {
        return static_cast<usize>(count) <= remaining() / minElemBytes;
    }
};

// Writes a node in the current schema (kUiDocSchemaVersion). Depth is validated by the caller.
static void writeNodeBin(BinWriter& w, const UiDocNode& n) {
    w.writePod<u16>(static_cast<u16>(n.kind));
    w.writeString(n.name);
    w.writeString(n.idKey);
    w.writePod<u32>(static_cast<u32>(n.styleClasses.size()));
    for (const auto& sc : n.styleClasses) w.writeString(sc);

    w.writePod<u16>(static_cast<u16>(n.layer));
    w.writePod<i32>(n.zOrder);
    w.writeBool(n.interactive);
    w.writeBool(n.focusable);
    w.writeBool(n.clipChildren);
    w.writeBool(n.draggable);
    w.writeBool(n.dropTarget);

    w.writePod<u8>(static_cast<u8>(n.layoutMode));
    w.writeLength(n.width);
    w.writeLength(n.height);
    w.writeEdges(n.padding);
    w.writeEdges(n.margin);
    w.writePod<f32>(n.flexGrow);
    w.writePod<f32>(n.flexShrink);
    w.writePod<u8>(static_cast<u8>(n.flexDirection));
    w.writePod<u8>(static_cast<u8>(n.justify));
    w.writePod<u8>(static_cast<u8>(n.alignItems));
    w.writePod<f32>(n.rowGap);
    w.writePod<f32>(n.columnGap);
    w.writePod<u16>(n.gridAutoColumns);
    w.writePod<f32>(n.anchor.minX);
    w.writePod<f32>(n.anchor.minY);
    w.writePod<f32>(n.anchor.maxX);
    w.writePod<f32>(n.anchor.maxY);
    w.writePod<f32>(n.anchor.offsetLeft);
    w.writePod<f32>(n.anchor.offsetTop);
    w.writePod<f32>(n.anchor.offsetRight);
    w.writePod<f32>(n.anchor.offsetBottom);
    w.writePod<f32>(n.anchor.pivot.x);
    w.writePod<f32>(n.anchor.pivot.y);

    w.writeBool(n.hasBackground);
    w.writeColor(n.backgroundColor);
    w.writeBool(n.hasBorder);
    w.writePod<f32>(n.borderWidth);
    w.writeColor(n.borderColor);
    w.writeBool(n.hasCornerRadii);
    w.writePod<f32>(n.cornerRadii.topLeft);
    w.writePod<f32>(n.cornerRadii.topRight);
    w.writePod<f32>(n.cornerRadii.bottomRight);
    w.writePod<f32>(n.cornerRadii.bottomLeft);
    w.writeBool(n.hasOpacity);
    w.writePod<f32>(n.opacity);
    w.writeBool(n.hasTextColor);
    w.writeColor(n.textColor);
    w.writeBool(n.hasFontSize);
    w.writePod<f32>(n.fontSize);
    w.writePod<u8>(static_cast<u8>(n.visibility));

    w.writeString(n.materialName);
    w.writeBool(n.backdrop.enabled);
    w.writePod<f32>(n.backdrop.blurRadius);
    w.writePod<u32>(static_cast<u32>(n.materialScalars.size()));
    for (const auto& p : n.materialScalars) {
        w.writeString(p.name);
        w.writePod<f32>(p.value);
    }
    w.writePod<u32>(static_cast<u32>(n.materialVecs.size()));
    for (const auto& p : n.materialVecs) {
        w.writeString(p.name);
        w.writePod<f32>(p.value.x);
        w.writePod<f32>(p.value.y);
        w.writePod<f32>(p.value.z);
        w.writePod<f32>(p.value.w);
    }

    w.writeString(n.text);
    w.writeString(n.localizationKey);
    w.writeString(n.bindingExpr);
    w.writePod<f32>(n.value);
    w.writePod<f32>(n.minValue);
    w.writePod<f32>(n.maxValue);
    w.writeBool(n.checked);

    // Schema v2 block (kV2NodeExtraBytes)
    w.writePod<f32>(n.transform.translation.x);
    w.writePod<f32>(n.transform.translation.y);
    w.writePod<f32>(n.transform.scale.x);
    w.writePod<f32>(n.transform.scale.y);
    w.writePod<f32>(n.transform.pivot.x);
    w.writePod<f32>(n.transform.pivot.y);
    w.writePod<f32>(n.transform.rotationRad);
    w.writePod<f32>(n.lineHeight);

    w.writePod<u32>(static_cast<u32>(n.children.size()));
    for (const auto& child : n.children) writeNodeBin(w, child);
}

// Smallest possible encoding of one node (empty strings/lists, no children) for the given schema.
static usize minNodeBinSize(u32 schema) {
    static const usize kCurrent = [] {
        std::vector<u8> bytes;
        BinWriter w{bytes};
        writeNodeBin(w, UiDocNode{});
        return bytes.size();
    }();
    return schema >= 2 ? kCurrent : kCurrent - kV2NodeExtraBytes;
}

template <typename E>
static bool decodeEnum(u32 raw, E maxValue, E& out) noexcept {
    using U = std::underlying_type_t<E>;
    if (raw > static_cast<u32>(static_cast<U>(maxValue))) return false;
    out = static_cast<E>(static_cast<U>(raw));
    return true;
}

static bool readNodeBin(BinReader& r, UiDocNode& n, u32 schema, u32 depth) {
    if (depth > kUiDocMaxDepth) return false; // bounded recursion on forged nesting
    u16 kindRaw = 0;
    if (!r.readPod(kindRaw) || !decodeEnum(kindRaw, WidgetKind::Custom, n.kind)) return false;
    if (!r.readString(n.name) || !r.readString(n.idKey)) return false;
    u32 scCount = 0;
    if (!r.readPod(scCount) || !r.countFits(scCount, sizeof(u32))) return false;
    n.styleClasses.resize(scCount);
    for (u32 i = 0; i < scCount; ++i) {
        if (!r.readString(n.styleClasses[i])) return false;
    }

    u16 layerRaw = 0;
    if (!r.readPod(layerRaw) || !r.readPod(n.zOrder)) return false;
    n.layer = static_cast<UiLayer>(layerRaw); // custom intermediate layers are legal sort keys
    if (!r.readBool(n.interactive) || !r.readBool(n.focusable) || !r.readBool(n.clipChildren) ||
        !r.readBool(n.draggable) || !r.readBool(n.dropTarget))
        return false;

    u8 lm = 0, fd = 0, jc = 0, ai = 0, vis = 0;
    if (!r.readPod(lm) || !r.readLength(n.width) || !r.readLength(n.height) || !r.readEdges(n.padding) ||
        !r.readEdges(n.margin) || !r.readPod(n.flexGrow) || !r.readPod(n.flexShrink) || !r.readPod(fd) ||
        !r.readPod(jc) || !r.readPod(ai) || !r.readPod(n.rowGap) || !r.readPod(n.columnGap) ||
        !r.readPod(n.gridAutoColumns))
        return false;
    if (!decodeEnum(lm, LayoutMode::Canvas, n.layoutMode) ||
        !decodeEnum(fd, FlexDirection::ColumnReverse, n.flexDirection) ||
        !decodeEnum(jc, JustifyContent::SpaceEvenly, n.justify) || !decodeEnum(ai, AlignItems::FlexEnd, n.alignItems))
        return false;

    if (!r.readPod(n.anchor.minX) || !r.readPod(n.anchor.minY) || !r.readPod(n.anchor.maxX) ||
        !r.readPod(n.anchor.maxY) || !r.readPod(n.anchor.offsetLeft) || !r.readPod(n.anchor.offsetTop) ||
        !r.readPod(n.anchor.offsetRight) || !r.readPod(n.anchor.offsetBottom) || !r.readPod(n.anchor.pivot.x) ||
        !r.readPod(n.anchor.pivot.y))
        return false;

    if (!r.readBool(n.hasBackground) || !r.readColor(n.backgroundColor) || !r.readBool(n.hasBorder) ||
        !r.readPod(n.borderWidth) || !r.readColor(n.borderColor) || !r.readBool(n.hasCornerRadii) ||
        !r.readPod(n.cornerRadii.topLeft) || !r.readPod(n.cornerRadii.topRight) ||
        !r.readPod(n.cornerRadii.bottomRight) || !r.readPod(n.cornerRadii.bottomLeft) || !r.readBool(n.hasOpacity) ||
        !r.readPod(n.opacity) || !r.readBool(n.hasTextColor) || !r.readColor(n.textColor) ||
        !r.readBool(n.hasFontSize) || !r.readPod(n.fontSize) || !r.readPod(vis))
        return false;
    if (!decodeEnum(vis, Visibility::Collapsed, n.visibility)) return false;

    if (!r.readString(n.materialName) || !r.readBool(n.backdrop.enabled) || !r.readPod(n.backdrop.blurRadius))
        return false;
    u32 scalarCnt = 0;
    if (!r.readPod(scalarCnt) || !r.countFits(scalarCnt, sizeof(u32) + sizeof(f32))) return false;
    n.materialScalars.resize(scalarCnt);
    for (u32 i = 0; i < scalarCnt; ++i) {
        if (!r.readString(n.materialScalars[i].name) || !r.readPod(n.materialScalars[i].value)) return false;
    }
    u32 vecCnt = 0;
    if (!r.readPod(vecCnt) || !r.countFits(vecCnt, sizeof(u32) + 4 * sizeof(f32))) return false;
    n.materialVecs.resize(vecCnt);
    for (u32 i = 0; i < vecCnt; ++i) {
        if (!r.readString(n.materialVecs[i].name) || !r.readPod(n.materialVecs[i].value.x) ||
            !r.readPod(n.materialVecs[i].value.y) || !r.readPod(n.materialVecs[i].value.z) ||
            !r.readPod(n.materialVecs[i].value.w))
            return false;
    }

    if (!r.readString(n.text) || !r.readString(n.localizationKey) || !r.readString(n.bindingExpr) ||
        !r.readPod(n.value) || !r.readPod(n.minValue) || !r.readPod(n.maxValue) || !r.readBool(n.checked))
        return false;

    if (schema >= 2) {
        if (!r.readPod(n.transform.translation.x) || !r.readPod(n.transform.translation.y) ||
            !r.readPod(n.transform.scale.x) || !r.readPod(n.transform.scale.y) || !r.readPod(n.transform.pivot.x) ||
            !r.readPod(n.transform.pivot.y) || !r.readPod(n.transform.rotationRad) || !r.readPod(n.lineHeight))
            return false;
    }

    u32 childCnt = 0;
    if (!r.readPod(childCnt) || !r.countFits(childCnt, minNodeBinSize(schema))) return false;
    n.children.resize(childCnt);
    for (u32 i = 0; i < childCnt; ++i) {
        if (!readNodeBin(r, n.children[i], schema, depth + 1)) return false;
    }
    return true;
}

static UiDocNode captureSubtree(const WidgetTree& tree, WidgetId id, const UiMaterialLibrary* materials) {
    UiDocNode out{};
    const WidgetNode* n = tree.get(id);
    if (!n) return out;

    out.kind = n->kind;
    out.name = n->name;
    out.idKey = n->idKey;
    for (usize i = 0; i < n->styleClasses.size(); ++i) {
        out.styleClasses.emplace_back(n->styleClasses[i].view());
    }
    out.layer = n->layer;
    out.zOrder = n->zOrder;
    out.interactive = n->interactive;
    out.focusable = n->focusable;
    out.clipChildren = n->clipChildren;
    out.draggable = n->draggable;
    out.dropTarget = n->dropTarget;

    out.transform = n->transform;
    out.layoutMode = n->layout.mode;
    out.width = n->layout.width;
    out.height = n->layout.height;
    out.padding = n->layout.padding;
    out.margin = n->layout.margin;
    out.flexGrow = n->layout.flexGrow;
    out.flexShrink = n->layout.flexShrink;
    out.flexDirection = n->layout.flex.direction;
    out.justify = n->layout.flex.justify;
    out.alignItems = n->layout.flex.alignItems;
    out.rowGap = n->layout.flex.rowGap;
    out.columnGap = n->layout.flex.columnGap;
    out.gridAutoColumns = n->layout.grid.autoColumnCount;
    out.anchor = n->layout.anchor;

    const StylePropBit m = n->inlineStyle.mask;
    out.hasBackground = cysokl::hasAny(m, StylePropBit::BackgroundColor);
    out.backgroundColor = n->inlineStyle.backgroundColor;
    out.hasBorder = cysokl::hasAny(m, StylePropBit::BorderWidth | StylePropBit::BorderColor);
    out.borderWidth = n->inlineStyle.borderWidth;
    out.borderColor = n->inlineStyle.borderColor;
    out.hasCornerRadii = cysokl::hasAny(m, StylePropBit::CornerRadii);
    out.cornerRadii = n->inlineStyle.cornerRadii;
    out.hasOpacity = cysokl::hasAny(m, StylePropBit::Opacity);
    out.opacity = n->inlineStyle.opacity;
    out.hasTextColor = cysokl::hasAny(m, StylePropBit::TextColor);
    out.textColor = n->inlineStyle.textColor;
    out.hasFontSize = cysokl::hasAny(m, StylePropBit::FontSize | StylePropBit::FontId | StylePropBit::LineHeight);
    out.fontSize = n->inlineStyle.fontSize;
    out.lineHeight = n->inlineStyle.lineHeight;
    out.fontId = n->inlineStyle.fontId;
    out.visibility = n->inlineStyle.visibility;

    if (n->material.isValid()) {
        if (materials) {
            if (const UiMaterialDesc* d = materials->find(n->material.materialId)) {
                out.materialName = d->name;
            }
        }
        out.backdrop = n->material.backdrop;
        for (u8 i = 0; i < n->material.scalarCount; ++i) {
            if (!n->material.scalarNames[i].empty()) {
                out.materialScalars.push_back({std::string(n->material.scalarNames[i].view()), n->material.scalarValues[i]});
            }
        }
        for (u8 i = 0; i < n->material.vecCount; ++i) {
            if (!n->material.vecNames[i].empty()) {
                out.materialVecs.push_back({std::string(n->material.vecNames[i].view()), n->material.vecValues[i]});
            }
        }
    }

    out.text = n->payload.text;
    out.localizationKey = n->payload.localizationKey;
    out.bindingExpr = n->payload.bindingExpr;
    out.value = n->payload.value;
    out.minValue = n->payload.minValue;
    out.maxValue = n->payload.maxValue;
    out.checked = n->payload.checked;

    out.children.reserve(n->children.size());
    for (WidgetId cid : n->children) {
        out.children.push_back(captureSubtree(tree, cid, materials));
    }
    return out;
}

static WidgetId instantiateSubtree(const UiDocNode& src, WidgetTree& tree, WidgetId parent,
                                   const UiMaterialLibrary* materials) {
    const WidgetId id = tree.createWidget(src.kind, src.name, parent);
    if (!src.idKey.empty()) {
        tree.setIdKey(id, src.idKey).ignore();
    }
    if (WidgetNode* n = tree.get(id)) {
        for (const auto& sc : src.styleClasses) {
            n->styleClasses.push_back(Name(sc));
        }
        n->layer = src.layer;
        n->zOrder = src.zOrder;
        n->interactive = src.interactive;
        n->focusable = src.focusable;
        n->clipChildren = src.clipChildren;
        n->draggable = src.draggable;
        n->dropTarget = src.dropTarget;

        n->transform = src.transform;
        n->layout.mode = src.layoutMode;
        n->layout.width = src.width;
        n->layout.height = src.height;
        n->layout.padding = src.padding;
        n->layout.margin = src.margin;
        n->layout.flexGrow = src.flexGrow;
        n->layout.flexShrink = src.flexShrink;
        n->layout.flex.direction = src.flexDirection;
        n->layout.flex.justify = src.justify;
        n->layout.flex.alignItems = src.alignItems;
        n->layout.flex.rowGap = src.rowGap;
        n->layout.flex.columnGap = src.columnGap;
        n->layout.grid.autoColumnCount = src.gridAutoColumns;
        n->layout.anchor = src.anchor;

        if (src.hasBackground) n->inlineStyle.setBackground(src.backgroundColor);
        if (src.hasBorder) n->inlineStyle.setBorder(src.borderWidth, src.borderColor);
        if (src.hasCornerRadii) n->inlineStyle.setCornerRadii(src.cornerRadii);
        if (src.hasOpacity) n->inlineStyle.setOpacity(src.opacity);
        if (src.hasTextColor) n->inlineStyle.setTextColor(src.textColor);
        if (src.hasFontSize) n->inlineStyle.setFont(src.fontId, src.fontSize, src.lineHeight);
        if (src.visibility != Visibility::Visible) n->inlineStyle.setVisibility(src.visibility);

        if (!src.materialName.empty() && materials) {
            n->material = materials->instantiateByName(src.materialName);
            n->hasCustomMaterial = n->material.isValid();
        }
        if (src.backdrop.enabled) {
            n->material.backdrop.enabled = true;
            n->material.backdrop.blurRadius = src.backdrop.blurRadius;
            n->hasCustomMaterial = true;
        }
        for (const auto& sp : src.materialScalars) {
            n->material.setScalar(Name(sp.name), sp.value);
            n->hasCustomMaterial = true;
        }
        for (const auto& vp : src.materialVecs) {
            n->material.setVec4(Name(vp.name), vp.value);
            n->hasCustomMaterial = true;
        }

        n->payload.text = src.text;
        n->payload.localizationKey = src.localizationKey;
        n->payload.bindingExpr = src.bindingExpr;
        n->payload.value = src.value;
        n->payload.minValue = src.minValue;
        n->payload.maxValue = src.maxValue;
        n->payload.checked = src.checked;
        if (src.checked) n->state |= UiStateFlags::Checked;
    }

    for (const auto& child : src.children) {
        instantiateSubtree(child, tree, id, materials);
    }
    return id;
}

} // namespace

// ===========================================================================
// JsonUiDocCodec
// ===========================================================================
Result<std::string> JsonUiDocCodec::encodeToString(const UiDocument& doc) const {
    CYV_TRACE_SCOPE("CyVitryx.JsonUiDocCodec.encodeToString");
    if (exceedsMaxDepth(doc.root, 0)) {
        return makeError(UiError::InvalidDocument, "JsonUiDocCodec: document nesting exceeds kUiDocMaxDepth");
    }
    std::string out;
    out.reserve(2048);
    out += "{\n";
    out += "  \"schemaVersion\": ";
    appendUint(out, kUiDocSchemaVersion);
    out += ",\n";
    out += "  \"name\": ";
    appendEscaped(out, doc.name);
    out += ",\n";
    out += "  \"themeName\": ";
    appendEscaped(out, doc.themeName);
    out += ",\n";
    out += "  \"root\": ";
    writeDocNodeJson(out, doc.root, 1);
    out += "\n}\n";
    return out;
}

Status JsonUiDocCodec::encode(const UiDocument& doc, std::vector<u8>& outBytes) const {
    CYV_TRACE_SCOPE("CyVitryx.JsonUiDocCodec.encode");
    CY_TRY_ASSIGN(std::string json, encodeToString(doc));
    outBytes.assign(reinterpret_cast<const u8*>(json.data()),
                    reinterpret_cast<const u8*>(json.data()) + json.size());
    return Status::success();
}

Status JsonUiDocCodec::decodeFromString(std::string_view json, UiDocument& outDoc) const {
    CYV_TRACE_SCOPE("CyVitryx.JsonUiDocCodec.decodeFromString");
    JsonParser parser(json);
    JsonValue rootVal;
    if (!parser.parse(rootVal) || rootVal.type != JsonValue::Type::Object) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Malformed JSON document");
        return makeError(UiError::InvalidDocument, "JsonUiDocCodec: malformed JSON");
    }
    UiDocument parsed{};
    // A file without schemaVersion predates versioning: treat it as v1.
    const u32 schema = rootVal.find("schemaVersion")
                           ? readInt<u32>(rootVal.find("schemaVersion"), 0, std::numeric_limits<u32>::max(), 0u)
                           : 1u;
    if (schema == 0 || schema > kUiDocSchemaVersion) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Unsupported JSON document schema version");
        return makeError(UiError::InvalidDocument, "JsonUiDocCodec: unsupported (invalid or newer) schemaVersion");
    }
    readStringInto(rootVal.find("name"), parsed.name);
    readStringInto(rootVal.find("themeName"), parsed.themeName);
    const JsonValue* rootNode = rootVal.find("root");
    if (!rootNode || !readDocNodeJson(*rootNode, parsed.root, 0)) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Missing or invalid document root");
        return makeError(UiError::InvalidDocument, "JsonUiDocCodec: missing or invalid 'root' object");
    }
    parsed.schemaVersion = kUiDocSchemaVersion; // migrated in memory
    outDoc = std::move(parsed);
    return Status::success();
}

Status JsonUiDocCodec::decode(cysokl::Span<const u8> bytes, UiDocument& outDoc) const {
    CYV_TRACE_SCOPE("CyVitryx.JsonUiDocCodec.decode");
    return decodeFromString(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), outDoc);
}

// ===========================================================================
// BinaryUiDocCodec
// ===========================================================================
Status BinaryUiDocCodec::encode(const UiDocument& doc, std::vector<u8>& outBytes) const {
    CYV_TRACE_SCOPE("CyVitryx.BinaryUiDocCodec.encode");
    if (exceedsMaxDepth(doc.root, 0)) {
        return makeError(UiError::CodecError, "BinaryUiDocCodec: document nesting exceeds kUiDocMaxDepth");
    }
    outBytes.clear();
    outBytes.reserve(1024);
    BinWriter w{outBytes};
    w.writePod<u32>(kMagic);
    w.writePod<u32>(kUiDocSchemaVersion);
    w.writePod<u64>(0ull); // placeholder for XXH64 payload checksum
    const usize payloadStart = outBytes.size();
    w.writeString(doc.name);
    w.writeString(doc.themeName);
    writeNodeBin(w, doc.root);
    const u64 digest = cysokl::xxh64(outBytes.data() + payloadStart, outBytes.size() - payloadStart);
    cysokl::storeLE<u64>(outBytes.data() + 8, digest);
    return Status::success();
}

Status BinaryUiDocCodec::decode(cysokl::Span<const u8> bytes, UiDocument& outDoc) const {
    CYV_TRACE_SCOPE("CyVitryx.BinaryUiDocCodec.decode");
    if (bytes.size() < kBinHeaderSize) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Truncated binary document header");
        return makeError(UiError::CodecError, "BinaryUiDocCodec: truncated header");
    }
    BinReader r{bytes, 0};
    u32 magic = 0;
    u32 schema = 0;
    u64 expectedHash = 0;
    if (!r.readPod(magic) || magic != kMagic || !r.readPod(schema) || !r.readPod(expectedHash)) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Invalid binary document header");
        return makeError(UiError::CodecError, "BinaryUiDocCodec: invalid magic or header");
    }
    if (schema == 0 || schema > kUiDocSchemaVersion) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Unsupported binary document schema version");
        return makeError(UiError::CodecError, "BinaryUiDocCodec: unsupported (invalid or newer) schema version");
    }
    // XXH64 only detects accidental corruption: a forged file can carry a matching hash, so the payload reader
    // below validates every count, enum and nesting level on its own.
    const u64 actualHash = cysokl::xxh64(bytes.data() + kBinHeaderSize, bytes.size() - kBinHeaderSize);
    if (actualHash != expectedHash) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Binary document checksum mismatch");
        return makeError(UiError::CodecError, "BinaryUiDocCodec: XXH64 checksum mismatch");
    }
    UiDocument parsed{};
    if (!r.readString(parsed.name) || !r.readString(parsed.themeName) || !readNodeBin(r, parsed.root, schema, 0) ||
        r.remaining() != 0) {
        CYV_TRACE_LOG(Warning, "CyVitryx.Document", "Corrupt binary document payload");
        return makeError(UiError::CodecError, "BinaryUiDocCodec: corrupt node payload");
    }
    parsed.schemaVersion = kUiDocSchemaVersion; // migrated in memory
    outDoc = std::move(parsed);
    return Status::success();
}

// ===========================================================================
// Capture & Instantiate
// ===========================================================================
UiDocument captureDocument(const WidgetTree& tree, WidgetId subtreeRoot, const UiMaterialLibrary* materials,
                           std::string_view docName) {
    CYV_TRACE_SCOPE("CyVitryx.captureDocument");
    UiDocument doc{};
    doc.name = std::string(docName);
    const WidgetId start = tree.isAlive(subtreeRoot) ? subtreeRoot : tree.root();
    doc.root = captureSubtree(tree, start, materials);
    return doc;
}

Result<WidgetId> instantiateDocument(const UiDocument& doc, WidgetTree& tree, WidgetId parent,
                                     const UiMaterialLibrary* materials) {
    CYV_TRACE_SCOPE("CyVitryx.instantiateDocument");
    if (exceedsMaxDepth(doc.root, 0)) {
        return makeError(UiError::InvalidDocument, "instantiateDocument: document nesting exceeds kUiDocMaxDepth");
    }
    const WidgetId targetParent = tree.isAlive(parent) ? parent : tree.root();
    return instantiateSubtree(doc.root, tree, targetParent, materials);
}

} // namespace cyvitryx
