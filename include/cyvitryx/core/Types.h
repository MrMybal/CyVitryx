// CyVitryx - core/Types.h
// Fundamental strongly-typed handles, geometry primitives, colors, state flags, and error codes.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include <cyskalyr/core/Scalar.h>
#include <cyskalyr/extra/Color.h>
#include <cyskalyr/linear/Vec2.h>
#include <cyskalyr/linear/Vec3.h>
#include <cyskalyr/linear/Vec4.h>
#include <cysokl/hash/Name.h>
#include <cysokl/types/BitFlags.h>
#include <cysokl/types/Handle.h>
#include <cysokl/types/Primitives.h>
#include <cysokl/types/Status.h>

#include <cstdint>

namespace cyvitryx {

using cysokl::f32;
using cysokl::f64;
using cysokl::i16;
using cysokl::i32;
using cysokl::i64;
using cysokl::i8;
using cysokl::u16;
using cysokl::u32;
using cysokl::u64;
using cysokl::u8;
using cysokl::usize;

using cyskalyr::Color;
using cyskalyr::Color8;
using cyskalyr::Vec2;
using cyskalyr::Vec3;
using cyskalyr::Vec4;
using cysokl::Name;
using cysokl::Result;
using cysokl::Status;

// ---------------------------------------------------------------------------
// Module-specific ErrorCode range (0x8900 - 0x89FF, outside CySokl / CySkalyr)
// ---------------------------------------------------------------------------
enum class UiError : u16 {
    InvalidWidget = 0x8900,
    HierarchyCycle = 0x8901,
    InvalidDocument = 0x8902,
    InvalidMaterial = 0x8903,
    InvalidFont = 0x8904,
    InvalidTemplate = 0x8905,
    InvalidTimeline = 0x8906,
    InvalidBinding = 0x8907,
    CodecError = 0x8908,
};

[[nodiscard]] constexpr cysokl::ErrorCode toErrorCode(UiError err) noexcept {
    return static_cast<cysokl::ErrorCode>(static_cast<u16>(err));
}

[[nodiscard]] constexpr Status makeError(UiError err, const char* message) noexcept {
    return Status(toErrorCode(err), message);
}

// ---------------------------------------------------------------------------
// Generational handles (4 bytes each, 0 = invalid)
// ---------------------------------------------------------------------------
struct WidgetTag {};
struct StyleTag {};
struct MaterialTag {};
struct FontTag {};
struct TextureTag {};
struct TimelineTag {};
struct TemplateTag {};

using WidgetId = cysokl::GenHandle<WidgetTag>;
using StyleId = cysokl::GenHandle<StyleTag>;
using MaterialId = cysokl::GenHandle<MaterialTag>;
using FontId = cysokl::GenHandle<FontTag>;
using TextureId = cysokl::GenHandle<TextureTag>;
using TimelineId = cysokl::GenHandle<TimelineTag>;
using TemplateId = cysokl::GenHandle<TemplateTag>;

// ---------------------------------------------------------------------------
// 2D Geometry: Rect2f, Edges, CornerRadii, Transform2D
// ---------------------------------------------------------------------------
struct Rect2f {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 width = 0.0f;
    f32 height = 0.0f;

    [[nodiscard]] constexpr f32 left() const noexcept { return x; }
    [[nodiscard]] constexpr f32 top() const noexcept { return y; }
    [[nodiscard]] constexpr f32 right() const noexcept { return x + width; }
    [[nodiscard]] constexpr f32 bottom() const noexcept { return y + height; }
    [[nodiscard]] constexpr Vec2 position() const noexcept { return {x, y}; }
    [[nodiscard]] constexpr Vec2 size() const noexcept { return {width, height}; }
    [[nodiscard]] constexpr Vec2 center() const noexcept { return {x + width * 0.5f, y + height * 0.5f}; }
    [[nodiscard]] constexpr bool isEmpty() const noexcept { return width <= 0.0f || height <= 0.0f; }

    [[nodiscard]] constexpr bool contains(Vec2 p) const noexcept {
        return p.x >= x && p.x <= (x + width) && p.y >= y && p.y <= (y + height);
    }

    [[nodiscard]] constexpr Rect2f intersect(const Rect2f& o) const noexcept {
        const f32 nx = (x > o.x) ? x : o.x;
        const f32 ny = (y > o.y) ? y : o.y;
        const f32 nr = (right() < o.right()) ? right() : o.right();
        const f32 nb = (bottom() < o.bottom()) ? bottom() : o.bottom();
        return {nx, ny, (nr > nx) ? (nr - nx) : 0.0f, (nb > ny) ? (nb - ny) : 0.0f};
    }

    [[nodiscard]] constexpr Rect2f expand(f32 amount) const noexcept {
        return {x - amount, y - amount, width + 2.0f * amount, height + 2.0f * amount};
    }

    friend constexpr bool operator==(const Rect2f&, const Rect2f&) noexcept = default;
};

struct Edges {
    f32 left = 0.0f;
    f32 top = 0.0f;
    f32 right = 0.0f;
    f32 bottom = 0.0f;

    [[nodiscard]] static constexpr Edges all(f32 v) noexcept { return {v, v, v, v}; }
    [[nodiscard]] static constexpr Edges symmetric(f32 horizontal, f32 vertical) noexcept {
        return {horizontal, vertical, horizontal, vertical};
    }
    [[nodiscard]] constexpr f32 horizontal() const noexcept { return left + right; }
    [[nodiscard]] constexpr f32 vertical() const noexcept { return top + bottom; }

    friend constexpr bool operator==(const Edges&, const Edges&) noexcept = default;
};

struct CornerRadii {
    f32 topLeft = 0.0f;
    f32 topRight = 0.0f;
    f32 bottomRight = 0.0f;
    f32 bottomLeft = 0.0f;

    [[nodiscard]] static constexpr CornerRadii all(f32 r) noexcept { return {r, r, r, r}; }
    [[nodiscard]] constexpr bool isZero() const noexcept {
        return topLeft == 0.0f && topRight == 0.0f && bottomRight == 0.0f && bottomLeft == 0.0f;
    }

    friend constexpr bool operator==(const CornerRadii&, const CornerRadii&) noexcept = default;
};

struct Transform2D {
    Vec2 translation{0.0f, 0.0f};
    Vec2 scale{1.0f, 1.0f};
    Vec2 pivot{0.5f, 0.5f}; // normalized [0..1] within widget rect
    f32 rotationRad = 0.0f;

    [[nodiscard]] constexpr bool isIdentity() const noexcept {
        return translation.x == 0.0f && translation.y == 0.0f && scale.x == 1.0f && scale.y == 1.0f &&
               rotationRad == 0.0f;
    }

    friend constexpr bool operator==(const Transform2D&, const Transform2D&) noexcept = default;
};

// ---------------------------------------------------------------------------
// Widget interaction state flags
// ---------------------------------------------------------------------------
enum class UiStateFlags : u32 {
    None = 0,
    Hovered = 1u << 0,
    Pressed = 1u << 1,
    Focused = 1u << 2,
    Disabled = 1u << 3,
    Selected = 1u << 4,
    Checked = 1u << 5,
    Dragging = 1u << 6,
    DropTarget = 1u << 7,
};
CY_ENABLE_BITFLAGS(UiStateFlags);

// ---------------------------------------------------------------------------
// Accessibility colorblind simulation / correction modes (matches Slang enum)
// ---------------------------------------------------------------------------
enum class UiColorblindMode : u32 {
    None = 0,
    Protanopia = 1,
    Deuteranopia = 2,
    Tritanopia = 3,
    Achromatopsia = 4,
};

// ---------------------------------------------------------------------------
// Visibility & Layering
// ---------------------------------------------------------------------------
enum class Visibility : u8 {
    Visible = 0,
    Hidden = 1,    // takes space in layout, not drawn
    Collapsed = 2, // excluded from layout and draw
};

enum class UiLayer : u16 {
    Background = 0,
    Default = 100,
    Hud = 200,
    Overlay = 300,
    Modal = 400,
    Tooltip = 500,
    DragGhost = 600,
    Debug = 700,
};

} // namespace cyvitryx
