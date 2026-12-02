// CyVitryx - src/document/UiDocument.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/document/UiDocument.h"

#include <cysokl/hash/Hash.h>
#include <cysokl/platform/Endian.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cyvitryx {

// ===========================================================================
// Minimal strict zero-dependency JSON AST + recursive-descent parser & writer
// ===========================================================================
namespace {

struct JsonValue {
    enum class Type : u8 { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolVal = false;
    f64 numVal = 0.0;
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

class JsonParser {
public:
    explicit JsonParser(std::string_view src) : src_(src) {}

    bool parse(JsonValue& out) {
        skipWs();
        if (!parseValue(out)) return false;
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

    bool parseValue(JsonValue& out) {
        skipWs();
        if (pos_ >= src_.size()) return false;
        const char c = src_[pos_];
        if (c == '{') return parseObject(out);
        if (c == '[') return parseArray(out);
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

    bool parseString(std::string& out) {
        if (!match('"')) return false;
        out.clear();
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) return false;
                const char esc = src_[pos_++];
                switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseNumber(JsonValue& out) {
        skipWs();
        const usize start = pos_;
        if (pos_ < src_.size() && (src_[pos_] == '-' || src_[pos_] == '+')) ++pos_;
        bool hasDigit = false;
        while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
            hasDigit = true;
            ++pos_;
        }
        if (pos_ < src_.size() && src_[pos_] == '.') {
            ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                hasDigit = true;
                ++pos_;
            }
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '-' || src_[pos_] == '+')) ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        if (!hasDigit) return false;
        std::string tmp(src_.substr(start, pos_ - start));
        char* endPtr = nullptr;
        out.numVal = std::strtod(tmp.c_str(), &endPtr);
        out.type = JsonValue::Type::Number;
        return endPtr == tmp.c_str() + tmp.size();
    }

    bool parseArray(JsonValue& out) {
        if (!match('[')) return false;
        out.type = JsonValue::Type::Array;
        out.arrVal.clear();
        if (match(']')) return true;
        while (true) {
            JsonValue elem;
            if (!parseValue(elem)) return false;
            out.arrVal.push_back(std::move(elem));
            if (match(']')) return true;
            if (!match(',')) return false;
        }
    }

    bool parseObject(JsonValue& out) {
        if (!match('{')) return false;
        out.type = JsonValue::Type::Object;
        out.objVal.clear();
        if (match('}')) return true;
        while (true) {
            std::string key;
            if (!parseString(key)) return false;
            if (!match(':')) return false;
            JsonValue val;
            if (!parseValue(val)) return false;
            out.objVal.emplace_back(std::move(key), std::move(val));
            if (match('}')) return true;
            if (!match(',')) return false;
        }
    }

    std::string_view src_;
    usize pos_ = 0;
};

static void appendEscaped(std::string& out, std::string_view s) {
    out.push_back('"');
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out.push_back(c); break;
        }
    }
    out.push_back('"');
}

static void appendIndent(std::string& out, int depth) {
    for (int i = 0; i < depth * 2; ++i) out.push_back(' ');
}

static void appendFloat(std::string& out, f32 v) {
    char buf[48];
    if (std::fabs(v - std::round(v)) < 1e-5f && std::fabs(v) < 1e7f) {
        std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(v));
    } else {
        std::snprintf(buf, sizeof(buf), "%.6g", static_cast<double>(v));
    }
    out += buf;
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
    out += std::to_string(static_cast<u32>(len.unit));
    out.push_back('}');
}

static void writeDocNodeJson(std::string& out, const UiDocNode& n, int depth) {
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
    out += std::to_string(static_cast<u32>(n.layer)) + ",\n";
    field("zOrder");
    out += std::to_string(n.zOrder) + ",\n";
    field("flags");
    out += "[" + std::string(n.interactive ? "true" : "false") + ", " + (n.focusable ? "true" : "false") + ", " +
           (n.clipChildren ? "true" : "false") + ", " + (n.draggable ? "true" : "false") + ", " +
           (n.dropTarget ? "true" : "false") + "],\n";

    field("layout");
    out += "{\"mode\": " + std::to_string(static_cast<u32>(n.layoutMode)) + ", \"w\": ";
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
    out += ", \"dir\": " + std::to_string(static_cast<u32>(n.flexDirection));
    out += ", \"justify\": " + std::to_string(static_cast<u32>(n.justify));
    out += ", \"align\": " + std::to_string(static_cast<u32>(n.alignItems));
    out += ", \"rgap\": ";
    appendFloat(out, n.rowGap);
    out += ", \"cgap\": ";
    appendFloat(out, n.columnGap);
    out += ", \"gridCols\": " + std::to_string(n.gridAutoColumns);
    out += ", \"anchorMinMax\": ";
    appendFloat4(out, n.anchor.minX, n.anchor.minY, n.anchor.maxX, n.anchor.maxY);
    out += ", \"anchorOff\": ";
    appendFloat4(out, n.anchor.offsetLeft, n.anchor.offsetTop, n.anchor.offsetRight, n.anchor.offsetBottom);
    out += ", \"anchorPivot\": [";
    appendFloat(out, n.anchor.pivot.x);
    out += ", ";
    appendFloat(out, n.anchor.pivot.y);
    out += "]},\n";

    field("style");
    out += "{\"hasBg\": " + std::string(n.hasBackground ? "true" : "false") + ", \"bg\": ";
    appendFloat4(out, n.backgroundColor.r, n.backgroundColor.g, n.backgroundColor.b, n.backgroundColor.a);
    out += ", \"hasBorder\": " + std::string(n.hasBorder ? "true" : "false") + ", \"bw\": ";
    appendFloat(out, n.borderWidth);
    out += ", \"bc\": ";
    appendFloat4(out, n.borderColor.r, n.borderColor.g, n.borderColor.b, n.borderColor.a);
    out += ", \"hasRad\": " + std::string(n.hasCornerRadii ? "true" : "false") + ", \"rad\": ";
    appendFloat4(out, n.cornerRadii.topLeft, n.cornerRadii.topRight, n.cornerRadii.bottomRight, n.cornerRadii.bottomLeft);
    out += ", \"hasOp\": " + std::string(n.hasOpacity ? "true" : "false") + ", \"op\": ";
    appendFloat(out, n.opacity);
    out += ", \"hasTc\": " + std::string(n.hasTextColor ? "true" : "false") + ", \"tc\": ";
    appendFloat4(out, n.textColor.r, n.textColor.g, n.textColor.b, n.textColor.a);
    out += ", \"hasFs\": " + std::string(n.hasFontSize ? "true" : "false") + ", \"fs\": ";
    appendFloat(out, n.fontSize);
    out += ", \"vis\": " + std::to_string(static_cast<u32>(n.visibility)) + "},\n";

    field("material");
    out += "{\"name\": ";
    appendEscaped(out, n.materialName);
    out += ", \"blurEnabled\": " + std::string(n.backdrop.enabled ? "true" : "false") + ", \"blurRadius\": ";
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
    out += ", \"checked\": " + std::string(n.checked ? "true" : "false") + "},\n";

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

static Length readLength(const JsonValue* v) noexcept {
    if (!v || v->type != JsonValue::Type::Object) return Length::autoSize();
    Length out{};
    if (const auto* x = v->find("v")) out.value = static_cast<f32>(x->numVal);
    if (const auto* u = v->find("u")) out.unit = static_cast<LengthUnit>(static_cast<u8>(u->numVal));
    return out;
}

static void readFloat4(const JsonValue* v, f32& a, f32& b, f32& c, f32& d) noexcept {
    if (!v || v->type != JsonValue::Type::Array || v->arrVal.size() < 4) return;
    a = static_cast<f32>(v->arrVal[0].numVal);
    b = static_cast<f32>(v->arrVal[1].numVal);
    c = static_cast<f32>(v->arrVal[2].numVal);
    d = static_cast<f32>(v->arrVal[3].numVal);
}

static bool readDocNodeJson(const JsonValue& j, UiDocNode& n) {
    if (j.type != JsonValue::Type::Object) return false;
    if (const auto* v = j.find("kind")) n.kind = widgetKindFromString(v->strVal);
    if (const auto* v = j.find("name")) n.name = v->strVal;
    if (const auto* v = j.find("idKey")) n.idKey = v->strVal;
    if (const auto* v = j.find("styleClasses"); v && v->type == JsonValue::Type::Array) {
        n.styleClasses.clear();
        for (const auto& c : v->arrVal) n.styleClasses.push_back(c.strVal);
    }
    if (const auto* v = j.find("layer")) n.layer = static_cast<UiLayer>(static_cast<u16>(v->numVal));
    if (const auto* v = j.find("zOrder")) n.zOrder = static_cast<i32>(v->numVal);
    if (const auto* v = j.find("flags"); v && v->type == JsonValue::Type::Array && v->arrVal.size() >= 5) {
        n.interactive = v->arrVal[0].boolVal;
        n.focusable = v->arrVal[1].boolVal;
        n.clipChildren = v->arrVal[2].boolVal;
        n.draggable = v->arrVal[3].boolVal;
        n.dropTarget = v->arrVal[4].boolVal;
    }
    if (const auto* l = j.find("layout"); l && l->type == JsonValue::Type::Object) {
        if (const auto* v = l->find("mode")) n.layoutMode = static_cast<LayoutMode>(static_cast<u8>(v->numVal));
        n.width = readLength(l->find("w"));
        n.height = readLength(l->find("h"));
        readFloat4(l->find("pad"), n.padding.left, n.padding.top, n.padding.right, n.padding.bottom);
        readFloat4(l->find("mar"), n.margin.left, n.margin.top, n.margin.right, n.margin.bottom);
        if (const auto* v = l->find("grow")) n.flexGrow = static_cast<f32>(v->numVal);
        if (const auto* v = l->find("shrink")) n.flexShrink = static_cast<f32>(v->numVal);
        if (const auto* v = l->find("dir")) n.flexDirection = static_cast<FlexDirection>(static_cast<u8>(v->numVal));
        if (const auto* v = l->find("justify")) n.justify = static_cast<JustifyContent>(static_cast<u8>(v->numVal));
        if (const auto* v = l->find("align")) n.alignItems = static_cast<AlignItems>(static_cast<u8>(v->numVal));
        if (const auto* v = l->find("rgap")) n.rowGap = static_cast<f32>(v->numVal);
        if (const auto* v = l->find("cgap")) n.columnGap = static_cast<f32>(v->numVal);
        if (const auto* v = l->find("gridCols")) n.gridAutoColumns = static_cast<u16>(v->numVal);
        readFloat4(l->find("anchorMinMax"), n.anchor.minX, n.anchor.minY, n.anchor.maxX, n.anchor.maxY);
        readFloat4(l->find("anchorOff"), n.anchor.offsetLeft, n.anchor.offsetTop, n.anchor.offsetRight,
                   n.anchor.offsetBottom);
        if (const auto* pv = l->find("anchorPivot"); pv && pv->type == JsonValue::Type::Array && pv->arrVal.size() >= 2) {
            n.anchor.pivot = {static_cast<f32>(pv->arrVal[0].numVal), static_cast<f32>(pv->arrVal[1].numVal)};
        }
    }
    if (const auto* s = j.find("style"); s && s->type == JsonValue::Type::Object) {
        if (const auto* v = s->find("hasBg")) n.hasBackground = v->boolVal;
        readFloat4(s->find("bg"), n.backgroundColor.r, n.backgroundColor.g, n.backgroundColor.b, n.backgroundColor.a);
        if (const auto* v = s->find("hasBorder")) n.hasBorder = v->boolVal;
        if (const auto* v = s->find("bw")) n.borderWidth = static_cast<f32>(v->numVal);
        readFloat4(s->find("bc"), n.borderColor.r, n.borderColor.g, n.borderColor.b, n.borderColor.a);
        if (const auto* v = s->find("hasRad")) n.hasCornerRadii = v->boolVal;
        readFloat4(s->find("rad"), n.cornerRadii.topLeft, n.cornerRadii.topRight, n.cornerRadii.bottomRight,
                   n.cornerRadii.bottomLeft);
        if (const auto* v = s->find("hasOp")) n.hasOpacity = v->boolVal;
        if (const auto* v = s->find("op")) n.opacity = static_cast<f32>(v->numVal);
        if (const auto* v = s->find("hasTc")) n.hasTextColor = v->boolVal;
        readFloat4(s->find("tc"), n.textColor.r, n.textColor.g, n.textColor.b, n.textColor.a);
        if (const auto* v = s->find("hasFs")) n.hasFontSize = v->boolVal;
        if (const auto* v = s->find("fs")) n.fontSize = static_cast<f32>(v->numVal);
        if (const auto* v = s->find("vis")) n.visibility = static_cast<Visibility>(static_cast<u8>(v->numVal));
    }
    if (const auto* m = j.find("material"); m && m->type == JsonValue::Type::Object) {
        if (const auto* v = m->find("name")) n.materialName = v->strVal;
        if (const auto* v = m->find("blurEnabled")) n.backdrop.enabled = v->boolVal;
        if (const auto* v = m->find("blurRadius")) n.backdrop.blurRadius = static_cast<f32>(v->numVal);
        if (const auto* sc = m->find("scalars"); sc && sc->type == JsonValue::Type::Array) {
            n.materialScalars.clear();
            for (const auto& item : sc->arrVal) {
                const auto* k = item.find("k");
                const auto* v = item.find("v");
                if (k && v) n.materialScalars.push_back({k->strVal, static_cast<f32>(v->numVal)});
            }
        }
        if (const auto* vc = m->find("vecs"); vc && vc->type == JsonValue::Type::Array) {
            n.materialVecs.clear();
            for (const auto& item : vc->arrVal) {
                const auto* k = item.find("k");
                const auto* v = item.find("v");
                if (k && v) {
                    Vec4 vec{};
                    readFloat4(v, vec.x, vec.y, vec.z, vec.w);
                    n.materialVecs.push_back({k->strVal, vec});
                }
            }
        }
    }
    if (const auto* c = j.find("content"); c && c->type == JsonValue::Type::Object) {
        if (const auto* v = c->find("text")) n.text = v->strVal;
        if (const auto* v = c->find("i18n")) n.localizationKey = v->strVal;
        if (const auto* v = c->find("bind")) n.bindingExpr = v->strVal;
        if (const auto* v = c->find("val")) n.value = static_cast<f32>(v->numVal);
        if (const auto* v = c->find("min")) n.minValue = static_cast<f32>(v->numVal);
        if (const auto* v = c->find("max")) n.maxValue = static_cast<f32>(v->numVal);
        if (const auto* v = c->find("checked")) n.checked = v->boolVal;
    }
    if (const auto* ch = j.find("children"); ch && ch->type == JsonValue::Type::Array) {
        n.children.clear();
        n.children.reserve(ch->arrVal.size());
        for (const auto& childJson : ch->arrVal) {
            UiDocNode cn{};
            if (!readDocNodeJson(childJson, cn)) return false;
            n.children.push_back(std::move(cn));
        }
    }
    return true;
}

// Binary writer/reader helpers (little-endian via cysokl::Endian)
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
    template <typename T>
    bool readPod(T& out) noexcept {
        if (pos + sizeof(T) > data.size()) return false;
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
        if (!readPod<u32>(len) || pos + len > data.size()) return false;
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
        if (!readPod(l.value) || !readPod(u)) return false;
        l.unit = static_cast<LengthUnit>(u);
        return true;
    }
};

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

    w.writePod<u32>(static_cast<u32>(n.children.size()));
    for (const auto& child : n.children) writeNodeBin(w, child);
}

static bool readNodeBin(BinReader& r, UiDocNode& n) {
    u16 kindRaw = 0;
    if (!r.readPod(kindRaw)) return false;
    n.kind = static_cast<WidgetKind>(kindRaw);
    if (!r.readString(n.name) || !r.readString(n.idKey)) return false;
    u32 scCount = 0;
    if (!r.readPod(scCount)) return false;
    n.styleClasses.resize(scCount);
    for (u32 i = 0; i < scCount; ++i) {
        if (!r.readString(n.styleClasses[i])) return false;
    }

    u16 layerRaw = 0;
    if (!r.readPod(layerRaw) || !r.readPod(n.zOrder)) return false;
    n.layer = static_cast<UiLayer>(layerRaw);
    if (!r.readBool(n.interactive) || !r.readBool(n.focusable) || !r.readBool(n.clipChildren) ||
        !r.readBool(n.draggable) || !r.readBool(n.dropTarget))
        return false;

    u8 lm = 0, fd = 0, jc = 0, ai = 0, vis = 0;
    if (!r.readPod(lm) || !r.readLength(n.width) || !r.readLength(n.height) || !r.readEdges(n.padding) ||
        !r.readEdges(n.margin) || !r.readPod(n.flexGrow) || !r.readPod(n.flexShrink) || !r.readPod(fd) ||
        !r.readPod(jc) || !r.readPod(ai) || !r.readPod(n.rowGap) || !r.readPod(n.columnGap) ||
        !r.readPod(n.gridAutoColumns))
        return false;
    n.layoutMode = static_cast<LayoutMode>(lm);
    n.flexDirection = static_cast<FlexDirection>(fd);
    n.justify = static_cast<JustifyContent>(jc);
    n.alignItems = static_cast<AlignItems>(ai);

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
    n.visibility = static_cast<Visibility>(vis);

    if (!r.readString(n.materialName) || !r.readBool(n.backdrop.enabled) || !r.readPod(n.backdrop.blurRadius))
        return false;
    u32 scalarCnt = 0;
    if (!r.readPod(scalarCnt)) return false;
    n.materialScalars.resize(scalarCnt);
    for (u32 i = 0; i < scalarCnt; ++i) {
        if (!r.readString(n.materialScalars[i].name) || !r.readPod(n.materialScalars[i].value)) return false;
    }
    u32 vecCnt = 0;
    if (!r.readPod(vecCnt)) return false;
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

    u32 childCnt = 0;
    if (!r.readPod(childCnt)) return false;
    n.children.resize(childCnt);
    for (u32 i = 0; i < childCnt; ++i) {
        if (!readNodeBin(r, n.children[i])) return false;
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
    out.hasFontSize = cysokl::hasAny(m, StylePropBit::FontSize);
    out.fontSize = n->inlineStyle.fontSize;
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
        if (src.hasFontSize) n->inlineStyle.setFont(FontId::invalid(), src.fontSize);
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
    std::string out;
    out.reserve(2048);
    out += "{\n";
    out += "  \"schemaVersion\": " + std::to_string(doc.schemaVersion) + ",\n";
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
    CY_TRY_ASSIGN(std::string json, encodeToString(doc));
    outBytes.assign(reinterpret_cast<const u8*>(json.data()),
                    reinterpret_cast<const u8*>(json.data()) + json.size());
    return Status::success();
}

Status JsonUiDocCodec::decodeFromString(std::string_view json, UiDocument& outDoc) const {
    JsonParser parser(json);
    JsonValue rootVal;
    if (!parser.parse(rootVal) || rootVal.type != JsonValue::Type::Object) {
        return makeError(UiError::InvalidDocument, "JsonUiDocCodec: malformed JSON");
    }
    UiDocument parsed{};
    if (const auto* v = rootVal.find("schemaVersion")) parsed.schemaVersion = static_cast<u32>(v->numVal);
    if (const auto* v = rootVal.find("name")) parsed.name = v->strVal;
    if (const auto* v = rootVal.find("themeName")) parsed.themeName = v->strVal;
    const JsonValue* rootNode = rootVal.find("root");
    if (!rootNode || !readDocNodeJson(*rootNode, parsed.root)) {
        return makeError(UiError::InvalidDocument, "JsonUiDocCodec: missing or invalid 'root' object");
    }
    outDoc = std::move(parsed);
    return Status::success();
}

Status JsonUiDocCodec::decode(cysokl::Span<const u8> bytes, UiDocument& outDoc) const {
    return decodeFromString(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), outDoc);
}

// ===========================================================================
// BinaryUiDocCodec
// ===========================================================================
Status BinaryUiDocCodec::encode(const UiDocument& doc, std::vector<u8>& outBytes) const {
    outBytes.clear();
    outBytes.reserve(1024);
    BinWriter w{outBytes};
    w.writePod<u32>(kMagic);
    w.writePod<u32>(doc.schemaVersion);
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
    if (bytes.size() < 16) {
        return makeError(UiError::CodecError, "BinaryUiDocCodec: truncated header");
    }
    BinReader r{bytes, 0};
    u32 magic = 0;
    u32 schema = 0;
    u64 expectedHash = 0;
    if (!r.readPod(magic) || magic != kMagic || !r.readPod(schema) || !r.readPod(expectedHash)) {
        return makeError(UiError::CodecError, "BinaryUiDocCodec: invalid magic or header");
    }
    const u64 actualHash = cysokl::xxh64(bytes.data() + 16, bytes.size() - 16);
    if (actualHash != expectedHash) {
        return makeError(UiError::CodecError, "BinaryUiDocCodec: XXH64 checksum mismatch");
    }
    UiDocument parsed{};
    parsed.schemaVersion = schema;
    if (!r.readString(parsed.name) || !r.readString(parsed.themeName) || !readNodeBin(r, parsed.root)) {
        return makeError(UiError::CodecError, "BinaryUiDocCodec: corrupt node payload");
    }
    outDoc = std::move(parsed);
    return Status::success();
}

// ===========================================================================
// Capture & Instantiate
// ===========================================================================
UiDocument captureDocument(const WidgetTree& tree, WidgetId subtreeRoot, const UiMaterialLibrary* materials,
                           std::string_view docName) {
    UiDocument doc{};
    doc.name = std::string(docName);
    const WidgetId start = tree.isAlive(subtreeRoot) ? subtreeRoot : tree.root();
    doc.root = captureSubtree(tree, start, materials);
    return doc;
}

Result<WidgetId> instantiateDocument(const UiDocument& doc, WidgetTree& tree, WidgetId parent,
                                     const UiMaterialLibrary* materials) {
    const WidgetId targetParent = tree.isAlive(parent) ? parent : tree.root();
    return instantiateSubtree(doc.root, tree, targetParent, materials);
}

} // namespace cyvitryx
