// CyVitryx - style/Style.h
// Cascading StyleProps, StyleSheet, Theme tokens, and zero-allocation ResolvedStyle.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/layout/LayoutTypes.h"
#include "cyvitryx/style/UiMaterial.h"

#include <cysokl/containers/HashMap.h>
#include <cysokl/containers/Span.h>
#include <string>
#include <string_view>
#include <vector>

namespace cyvitryx {

enum class StylePropBit : u64 {
    None = 0,
    BackgroundColor = 1ull << 0,
    BorderColor = 1ull << 1,
    ShadowColor = 1ull << 2,
    TextColor = 1ull << 3,
    BorderWidth = 1ull << 4,
    ShadowRadius = 1ull << 5,
    ShadowOffset = 1ull << 6,
    CornerRadii = 1ull << 7,
    Opacity = 1ull << 8,
    FontSize = 1ull << 9,
    LineHeight = 1ull << 10,
    FontId = 1ull << 11,
    Visibility = 1ull << 12,
    ClipChildren = 1ull << 13,
    MaterialId = 1ull << 14,
    Padding = 1ull << 15,
    Margin = 1ull << 16,
    Width = 1ull << 17,
    Height = 1ull << 18,
};
CY_ENABLE_BITFLAGS(StylePropBit);

struct StyleProps {
    StylePropBit mask = StylePropBit::None;

    Color backgroundColor = Color::transparent();
    Color borderColor = Color::transparent();
    Color shadowColor = Color::transparent();
    Color textColor = Color::white();

    f32 borderWidth = 0.0f;
    f32 shadowRadius = 0.0f;
    Vec2 shadowOffset{0.0f, 0.0f};
    CornerRadii cornerRadii{};
    f32 opacity = 1.0f;

    f32 fontSize = 16.0f;
    f32 lineHeight = 1.25f;
    FontId fontId{};

    Visibility visibility = Visibility::Visible;
    bool clipChildren = false;
    MaterialId materialId{};

    Edges padding{};
    Edges margin{};
    Length width = Length::autoSize();
    Length height = Length::autoSize();

    // Fluent setters (mark corresponding bit automatically)
    StyleProps& setBackground(Color c) noexcept {
        backgroundColor = c;
        mask |= StylePropBit::BackgroundColor;
        return *this;
    }
    StyleProps& setBorder(f32 widthPx, Color c) noexcept {
        borderWidth = widthPx;
        borderColor = c;
        mask |= StylePropBit::BorderWidth | StylePropBit::BorderColor;
        return *this;
    }
    StyleProps& setShadow(f32 radiusPx, Vec2 offsetPx, Color c) noexcept {
        shadowRadius = radiusPx;
        shadowOffset = offsetPx;
        shadowColor = c;
        mask |= StylePropBit::ShadowRadius | StylePropBit::ShadowOffset | StylePropBit::ShadowColor;
        return *this;
    }
    StyleProps& setTextColor(Color c) noexcept {
        textColor = c;
        mask |= StylePropBit::TextColor;
        return *this;
    }
    StyleProps& setCornerRadii(CornerRadii r) noexcept {
        cornerRadii = r;
        mask |= StylePropBit::CornerRadii;
        return *this;
    }
    StyleProps& setOpacity(f32 a) noexcept {
        opacity = a;
        mask |= StylePropBit::Opacity;
        return *this;
    }
    StyleProps& setFont(FontId id, f32 sizePx, f32 lineH = 1.25f) noexcept {
        fontId = id;
        fontSize = sizePx;
        lineHeight = lineH;
        mask |= StylePropBit::FontId | StylePropBit::FontSize | StylePropBit::LineHeight;
        return *this;
    }
    StyleProps& setVisibility(Visibility v) noexcept {
        visibility = v;
        mask |= StylePropBit::Visibility;
        return *this;
    }
    StyleProps& setClipChildren(bool clip) noexcept {
        clipChildren = clip;
        mask |= StylePropBit::ClipChildren;
        return *this;
    }
    StyleProps& setMaterial(MaterialId mat) noexcept {
        materialId = mat;
        mask |= StylePropBit::MaterialId;
        return *this;
    }
    StyleProps& setPadding(Edges e) noexcept {
        padding = e;
        mask |= StylePropBit::Padding;
        return *this;
    }
    StyleProps& setMargin(Edges e) noexcept {
        margin = e;
        mask |= StylePropBit::Margin;
        return *this;
    }
    StyleProps& setSize(Length w, Length h) noexcept {
        width = w;
        height = h;
        mask |= StylePropBit::Width | StylePropBit::Height;
        return *this;
    }
};

struct ResolvedStyle {
    Color backgroundColor = Color::transparent();
    Color borderColor = Color::transparent();
    Color shadowColor = Color::transparent();
    Color textColor = Color::white();

    f32 borderWidth = 0.0f;
    f32 shadowRadius = 0.0f;
    Vec2 shadowOffset{0.0f, 0.0f};
    CornerRadii cornerRadii{};
    f32 opacity = 1.0f;

    f32 fontSize = 16.0f;
    f32 lineHeight = 1.25f;
    FontId fontId{};

    Visibility visibility = Visibility::Visible;
    bool clipChildren = false;
    MaterialId materialId{};

    Edges padding{};
    Edges margin{};
    Length width = Length::autoSize();
    Length height = Length::autoSize();
    bool hasPaddingOverride = false;
    bool hasMarginOverride = false;
    bool hasWidthOverride = false;
    bool hasHeightOverride = false;

    void apply(const StyleProps& props) noexcept;
};

struct StateStyleOverride {
    UiStateFlags requiredState = UiStateFlags::None;
    StyleProps props{};
};

struct StyleRule {
    Name selector{}; // e.g. "button", "panel.hud", "accent"
    StyleProps baseProps{};
    std::vector<StateStyleOverride> stateOverrides;
};

class StyleSheet {
public:
    void addRule(StyleRule rule);
    void clear() noexcept;

    [[nodiscard]] const StyleRule* findRule(Name selector) const noexcept;

    // Zero-allocation cascade resolution: base defaults -> matching class rules (base + state overrides) -> inline.
    void resolve(cysokl::Span<const Name> classes, const StyleProps& inlineStyle, UiStateFlags state,
                 ResolvedStyle& out) const noexcept;

    [[nodiscard]] usize ruleCount() const noexcept { return rules_.size(); }
    [[nodiscard]] const std::vector<StyleRule>& rules() const noexcept { return rules_; }

private:
    std::vector<StyleRule> rules_;
    cysokl::HashMap<Name, usize> selectorToIndex_;
};

class Theme {
public:
    Theme() = default;
    explicit Theme(std::string name) : name_(std::move(name)) {}

    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    void setName(std::string name) { name_ = std::move(name); }

    void setColorToken(Name key, Color value);
    [[nodiscard]] Color colorToken(Name key, Color fallback = Color::white()) const noexcept;

    void setMetricToken(Name key, f32 value);
    [[nodiscard]] f32 metricToken(Name key, f32 fallback = 0.0f) const noexcept;

    [[nodiscard]] StyleSheet& styleSheet() noexcept { return sheet_; }
    [[nodiscard]] const StyleSheet& styleSheet() const noexcept { return sheet_; }

    // Creates a ready-to-use dark sci-fi / tactical Cyngine default theme.
    [[nodiscard]] static Theme createDefaultDark();

private:
    std::string name_ = "DefaultDark";
    cysokl::HashMap<Name, Color> colorTokens_;
    cysokl::HashMap<Name, f32> metricTokens_;
    StyleSheet sheet_;
};

} // namespace cyvitryx
