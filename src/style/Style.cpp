// CyVitryx - src/style/Style.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/style/Style.h"

namespace cyvitryx {

void ResolvedStyle::apply(const StyleProps& props) noexcept {
    const StylePropBit m = props.mask;
    if (cysokl::hasAny(m, StylePropBit::BackgroundColor)) {
        backgroundColor = props.backgroundColor;
    }
    if (cysokl::hasAny(m, StylePropBit::BorderColor)) {
        borderColor = props.borderColor;
    }
    if (cysokl::hasAny(m, StylePropBit::ShadowColor)) {
        shadowColor = props.shadowColor;
    }
    if (cysokl::hasAny(m, StylePropBit::TextColor)) {
        textColor = props.textColor;
    }
    if (cysokl::hasAny(m, StylePropBit::BorderWidth)) {
        borderWidth = props.borderWidth;
    }
    if (cysokl::hasAny(m, StylePropBit::ShadowRadius)) {
        shadowRadius = props.shadowRadius;
    }
    if (cysokl::hasAny(m, StylePropBit::ShadowOffset)) {
        shadowOffset = props.shadowOffset;
    }
    if (cysokl::hasAny(m, StylePropBit::CornerRadii)) {
        cornerRadii = props.cornerRadii;
    }
    if (cysokl::hasAny(m, StylePropBit::Opacity)) {
        opacity = props.opacity;
    }
    if (cysokl::hasAny(m, StylePropBit::FontSize)) {
        fontSize = props.fontSize;
    }
    if (cysokl::hasAny(m, StylePropBit::LineHeight)) {
        lineHeight = props.lineHeight;
    }
    if (cysokl::hasAny(m, StylePropBit::FontId)) {
        fontId = props.fontId;
    }
    if (cysokl::hasAny(m, StylePropBit::Visibility)) {
        visibility = props.visibility;
    }
    if (cysokl::hasAny(m, StylePropBit::ClipChildren)) {
        clipChildren = props.clipChildren;
    }
    if (cysokl::hasAny(m, StylePropBit::MaterialId)) {
        materialId = props.materialId;
    }
    if (cysokl::hasAny(m, StylePropBit::Padding)) {
        padding = props.padding;
        hasPaddingOverride = true;
    }
    if (cysokl::hasAny(m, StylePropBit::Margin)) {
        margin = props.margin;
        hasMarginOverride = true;
    }
    if (cysokl::hasAny(m, StylePropBit::Width)) {
        width = props.width;
        hasWidthOverride = true;
    }
    if (cysokl::hasAny(m, StylePropBit::Height)) {
        height = props.height;
        hasHeightOverride = true;
    }
}

void StyleSheet::addRule(StyleRule rule) {
    if (usize* idx = selectorToIndex_.find(rule.selector)) {
        rules_[*idx] = std::move(rule);
        return;
    }
    const usize idx = rules_.size();
    selectorToIndex_.insert(rule.selector, idx);
    rules_.push_back(std::move(rule));
}

void StyleSheet::clear() noexcept {
    rules_.clear();
    selectorToIndex_.clear();
}

const StyleRule* StyleSheet::findRule(Name selector) const noexcept {
    const usize* idx = selectorToIndex_.find(selector);
    return idx ? &rules_[*idx] : nullptr;
}

void StyleSheet::resolve(cysokl::Span<const Name> classes, const StyleProps& inlineStyle, UiStateFlags state,
                         ResolvedStyle& out) const noexcept {
    out = ResolvedStyle{};
    for (usize i = 0; i < classes.size(); ++i) {
        const StyleRule* rule = findRule(classes[i]);
        if (!rule) {
            continue;
        }
        out.apply(rule->baseProps);
        for (const auto& ov : rule->stateOverrides) {
            if (ov.requiredState != UiStateFlags::None && cysokl::hasAll(state, ov.requiredState)) {
                out.apply(ov.props);
            }
        }
    }
    out.apply(inlineStyle);
}

void Theme::setColorToken(Name key, Color value) { colorTokens_.insertOrAssign(key, value); }

Color Theme::colorToken(Name key, Color fallback) const noexcept {
    const Color* found = colorTokens_.find(key);
    return found ? *found : fallback;
}

void Theme::setMetricToken(Name key, f32 value) { metricTokens_.insertOrAssign(key, value); }

f32 Theme::metricToken(Name key, f32 fallback) const noexcept {
    const f32* found = metricTokens_.find(key);
    return found ? *found : fallback;
}

Theme Theme::createDefaultDark() {
    Theme t("CyngineDark");
    // The palette is authored in sRGB (as designers pick it); Color holds linear light and the renderer encodes
    // its output back to sRGB, so decode here to keep the intended on-screen colors.
    const Color surface = Color::fromSrgb(0.05f, 0.07f, 0.10f, 0.92f);
    const Color surfaceElevated = Color::fromSrgb(0.09f, 0.12f, 0.17f, 0.96f);
    const Color accent = Color::fromSrgb(0.08f, 0.62f, 0.95f, 1.0f);
    const Color accentHover = Color::fromSrgb(0.18f, 0.74f, 1.0f, 1.0f);
    const Color accentPress = Color::fromSrgb(0.04f, 0.45f, 0.75f, 1.0f);
    const Color border = Color::fromSrgb(0.22f, 0.30f, 0.40f, 0.85f);
    const Color textPrimary = Color::fromSrgb(0.93f, 0.96f, 0.99f, 1.0f);
    const Color textMuted = Color::fromSrgb(0.55f, 0.62f, 0.70f, 1.0f);

    t.setColorToken(Name("surface"), surface);
    t.setColorToken(Name("surfaceElevated"), surfaceElevated);
    t.setColorToken(Name("accent"), accent);
    t.setColorToken(Name("border"), border);
    t.setColorToken(Name("textPrimary"), textPrimary);
    t.setColorToken(Name("textMuted"), textMuted);
    t.setMetricToken(Name("radiusSm"), 4.0f);
    t.setMetricToken(Name("radiusMd"), 8.0f);
    t.setMetricToken(Name("radiusLg"), 14.0f);
    t.setMetricToken(Name("paddingMd"), 12.0f);

    StyleRule panelRule;
    panelRule.selector = Name("panel");
    panelRule.baseProps.setBackground(surface)
        .setBorder(1.0f, border)
        .setCornerRadii(CornerRadii::all(8.0f))
        .setTextColor(textPrimary);
    t.styleSheet().addRule(std::move(panelRule));

    StyleRule buttonRule;
    buttonRule.selector = Name("button");
    buttonRule.baseProps.setBackground(surfaceElevated)
        .setBorder(1.5f, accent)
        .setCornerRadii(CornerRadii::all(6.0f))
        .setTextColor(textPrimary)
        .setPadding(Edges::symmetric(16.0f, 8.0f));
    buttonRule.stateOverrides.push_back(
        {UiStateFlags::Hovered, StyleProps{}.setBackground(accentHover).setBorder(1.5f, Color::white())});
    buttonRule.stateOverrides.push_back({UiStateFlags::Pressed, StyleProps{}.setBackground(accentPress)});
    buttonRule.stateOverrides.push_back(
        {UiStateFlags::Focused, StyleProps{}.setBorder(2.0f, Color::fromSrgb(1.0f, 0.85f, 0.25f, 1.0f))});
    buttonRule.stateOverrides.push_back({UiStateFlags::Disabled, StyleProps{}.setOpacity(0.45f).setTextColor(textMuted)});
    t.styleSheet().addRule(std::move(buttonRule));

    return t;
}

} // namespace cyvitryx
