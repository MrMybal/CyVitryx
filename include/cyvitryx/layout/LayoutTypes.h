// CyVitryx - layout/LayoutTypes.h
// Layout units, Flexbox, Grid, Canvas/Anchors, SafeArea and High-DPI descriptors.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"

#include <cysokl/containers/SmallVector.h>

namespace cyvitryx {

enum class LengthUnit : u8 {
    Auto = 0,
    Pixels = 1,
    Percent = 2,
    Fraction = 3, // Grid 'fr' track unit
};

struct Length {
    f32 value = 0.0f;
    LengthUnit unit = LengthUnit::Auto;

    [[nodiscard]] static constexpr Length autoSize() noexcept { return {0.0f, LengthUnit::Auto}; }
    [[nodiscard]] static constexpr Length px(f32 v) noexcept { return {v, LengthUnit::Pixels}; }
    [[nodiscard]] static constexpr Length pct(f32 v) noexcept { return {v, LengthUnit::Percent}; }
    [[nodiscard]] static constexpr Length fr(f32 v) noexcept { return {v, LengthUnit::Fraction}; }

    [[nodiscard]] constexpr bool isAuto() const noexcept { return unit == LengthUnit::Auto; }
    [[nodiscard]] constexpr bool isPixels() const noexcept { return unit == LengthUnit::Pixels; }
    [[nodiscard]] constexpr bool isPercent() const noexcept { return unit == LengthUnit::Percent; }
    [[nodiscard]] constexpr bool isFraction() const noexcept { return unit == LengthUnit::Fraction; }

    friend constexpr bool operator==(const Length&, const Length&) noexcept = default;
};

enum class LayoutMode : u8 {
    Flex = 0,
    Grid = 1,
    Canvas = 2,
};

enum class FlexDirection : u8 {
    Row = 0,
    Column = 1,
    RowReverse = 2,
    ColumnReverse = 3,
};

enum class JustifyContent : u8 {
    FlexStart = 0,
    Center = 1,
    FlexEnd = 2,
    SpaceBetween = 3,
    SpaceAround = 4,
    SpaceEvenly = 5,
};

enum class AlignItems : u8 {
    Stretch = 0,
    FlexStart = 1,
    Center = 2,
    FlexEnd = 3,
};

enum class AlignSelf : u8 {
    Auto = 0,
    Stretch = 1,
    FlexStart = 2,
    Center = 3,
    FlexEnd = 4,
};

enum class FlexWrap : u8 {
    NoWrap = 0,
    Wrap = 1,
};

struct FlexProps {
    FlexDirection direction = FlexDirection::Column;
    JustifyContent justify = JustifyContent::FlexStart;
    AlignItems alignItems = AlignItems::Stretch;
    FlexWrap wrap = FlexWrap::NoWrap;
    f32 rowGap = 0.0f;
    f32 columnGap = 0.0f;

    friend constexpr bool operator==(const FlexProps&, const FlexProps&) noexcept = default;
};

struct GridTrack {
    Length size = Length::fr(1.0f);
    f32 minPx = 0.0f;
    f32 maxPx = 1.0e9f;

    friend constexpr bool operator==(const GridTrack&, const GridTrack&) noexcept = default;
};

struct GridProps {
    cysokl::SmallVector<GridTrack, 8> columns{};
    cysokl::SmallVector<GridTrack, 8> rows{};
    f32 columnGap = 0.0f;
    f32 rowGap = 0.0f;
    u16 autoColumnCount = 0; // If columns is empty and >0, creates N equal 1fr columns
};

struct GridPlacement {
    i16 column = -1; // -1 = auto placement
    i16 row = -1;
    u16 columnSpan = 1;
    u16 rowSpan = 1;

    friend constexpr bool operator==(const GridPlacement&, const GridPlacement&) noexcept = default;
};

struct AnchorProps {
    // Normalized [0..1] anchors within parent content rect (Canvas mode)
    f32 minX = 0.0f;
    f32 minY = 0.0f;
    f32 maxX = 0.0f;
    f32 maxY = 0.0f;
    // Pixel offsets from anchored edges (when min==max: offsetLeft=posX, offsetRight=width or use size)
    f32 offsetLeft = 0.0f;
    f32 offsetTop = 0.0f;
    f32 offsetRight = 0.0f;
    f32 offsetBottom = 0.0f;
    Vec2 pivot{0.0f, 0.0f};
    bool respectSafeArea = false;

    [[nodiscard]] static constexpr AnchorProps stretch(f32 inset = 0.0f) noexcept {
        return {0.0f, 0.0f, 1.0f, 1.0f, inset, inset, inset, inset, {0.0f, 0.0f}, false};
    }
    [[nodiscard]] static constexpr AnchorProps topLeft(f32 x, f32 y) noexcept {
        return {0.0f, 0.0f, 0.0f, 0.0f, x, y, 0.0f, 0.0f, {0.0f, 0.0f}, false};
    }
    [[nodiscard]] static constexpr AnchorProps center(f32 dx = 0.0f, f32 dy = 0.0f) noexcept {
        return {0.5f, 0.5f, 0.5f, 0.5f, dx, dy, 0.0f, 0.0f, {0.5f, 0.5f}, false};
    }
    [[nodiscard]] static constexpr AnchorProps bottomRight(f32 rx, f32 ry) noexcept {
        return {1.0f, 1.0f, 1.0f, 1.0f, -rx, -ry, 0.0f, 0.0f, {1.0f, 1.0f}, false};
    }

    friend constexpr bool operator==(const AnchorProps&, const AnchorProps&) noexcept = default;
};

struct LayoutProps {
    LayoutMode mode = LayoutMode::Flex;
    Length width = Length::autoSize();
    Length height = Length::autoSize();
    f32 minWidth = 0.0f;
    f32 minHeight = 0.0f;
    f32 maxWidth = 1.0e9f;
    f32 maxHeight = 1.0e9f;
    Edges padding{};
    Edges margin{};
    f32 flexGrow = 0.0f;
    f32 flexShrink = 1.0f;
    Length flexBasis = Length::autoSize();
    AlignSelf alignSelf = AlignSelf::Auto;
    FlexProps flex{};
    GridProps grid{};
    GridPlacement gridPlacement{};
    AnchorProps anchor{};
    bool positionAbsolute = false;
    bool respectSafeArea = false;
};

struct SafeAreaInsets {
    f32 left = 0.0f;
    f32 top = 0.0f;
    f32 right = 0.0f;
    f32 bottom = 0.0f;

    [[nodiscard]] constexpr Rect2f applyTo(const Rect2f& viewport) const noexcept {
        const f32 nx = viewport.x + left;
        const f32 ny = viewport.y + top;
        const f32 nw = viewport.width - (left + right);
        const f32 nh = viewport.height - (top + bottom);
        return {nx, ny, nw > 0.0f ? nw : 0.0f, nh > 0.0f ? nh : 0.0f};
    }

    friend constexpr bool operator==(const SafeAreaInsets&, const SafeAreaInsets&) noexcept = default;
};

struct DisplayMetrics {
    f32 viewportWidth = 1920.0f;  // logical points
    f32 viewportHeight = 1080.0f; // logical points
    f32 dpiScale = 1.0f;          // 1.0 = 96dpi, 2.0 = 4K/Retina, etc.
    SafeAreaInsets safeArea{};    // logical points (TV overscan / Android notch)

    [[nodiscard]] constexpr f32 physicalWidth() const noexcept { return viewportWidth * dpiScale; }
    [[nodiscard]] constexpr f32 physicalHeight() const noexcept { return viewportHeight * dpiScale; }
    [[nodiscard]] constexpr Rect2f logicalViewport() const noexcept {
        return {0.0f, 0.0f, viewportWidth, viewportHeight};
    }
    [[nodiscard]] constexpr Rect2f safeViewport() const noexcept { return safeArea.applyTo(logicalViewport()); }
};

} // namespace cyvitryx
