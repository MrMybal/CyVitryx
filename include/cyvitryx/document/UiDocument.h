// CyVitryx - document/UiDocument.h
// Declarative .cyui document model, strict Git-friendly JSON codec, compact binary codec,
// and pluggable IUiDocCodec interface (ready for CyKive).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/layout/LayoutTypes.h"
#include "cyvitryx/style/Style.h"
#include "cyvitryx/style/UiMaterial.h"
#include "cyvitryx/widgets/Widget.h"

#include <cysokl/containers/Span.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cyvitryx {

struct UiDocScalarParam {
    std::string name;
    f32 value = 0.0f;
};

struct UiDocVecParam {
    std::string name;
    Vec4 value{0.0f, 0.0f, 0.0f, 0.0f};
};

struct UiDocNode {
    WidgetKind kind = WidgetKind::Panel;
    std::string name;
    std::string idKey;
    std::vector<std::string> styleClasses;

    UiLayer layer = UiLayer::Default;
    i32 zOrder = 0;
    bool interactive = false;
    bool focusable = false;
    bool clipChildren = false;
    bool draggable = false;
    bool dropTarget = false;

    Transform2D transform{};
    LayoutMode layoutMode = LayoutMode::Flex;
    Length width = Length::autoSize();
    Length height = Length::autoSize();
    Edges padding{};
    Edges margin{};
    f32 flexGrow = 0.0f;
    f32 flexShrink = 1.0f;
    FlexDirection flexDirection = FlexDirection::Column;
    JustifyContent justify = JustifyContent::FlexStart;
    AlignItems alignItems = AlignItems::Stretch;
    f32 rowGap = 0.0f;
    f32 columnGap = 0.0f;
    u16 gridAutoColumns = 0;
    AnchorProps anchor{};

    // Inline visual style overrides
    bool hasBackground = false;
    Color backgroundColor = Color::transparent();
    bool hasBorder = false;
    f32 borderWidth = 0.0f;
    Color borderColor = Color::transparent();
    bool hasCornerRadii = false;
    CornerRadii cornerRadii{};
    bool hasOpacity = false;
    f32 opacity = 1.0f;
    bool hasTextColor = false;
    Color textColor = Color::white();
    bool hasFontSize = false;
    f32 fontSize = 16.0f;
    Visibility visibility = Visibility::Visible;

    // Slang Material binding + animatable uniform defaults
    std::string materialName;
    BackdropBlurDesc backdrop{};
    std::vector<UiDocScalarParam> materialScalars;
    std::vector<UiDocVecParam> materialVecs;

    // Content payload
    std::string text;
    std::string localizationKey;
    std::string bindingExpr;
    f32 value = 0.0f;
    f32 minValue = 0.0f;
    f32 maxValue = 1.0f;
    bool checked = false;

    std::vector<UiDocNode> children;
};

struct UiDocument {
    u32 schemaVersion = 1;
    std::string name = "Untitled";
    std::string themeName = "CyngineDark";
    UiDocNode root{};
};

// Pluggable serialization codec interface (allows CyKive or custom asset pipelines to plug in).
class IUiDocCodec {
public:
    virtual ~IUiDocCodec() = default;
    [[nodiscard]] virtual std::string_view formatName() const noexcept = 0;
    [[nodiscard]] virtual Status encode(const UiDocument& doc, std::vector<u8>& outBytes) const = 0;
    [[nodiscard]] virtual Status decode(cysokl::Span<const u8> bytes, UiDocument& outDoc) const = 0;
};

// Strict, deterministic, Git-friendly .cyui JSON codec (zero external JSON dependencies).
class JsonUiDocCodec final : public IUiDocCodec {
public:
    [[nodiscard]] std::string_view formatName() const noexcept override { return "cyui-json"; }
    [[nodiscard]] Status encode(const UiDocument& doc, std::vector<u8>& outBytes) const override;
    [[nodiscard]] Status decode(cysokl::Span<const u8> bytes, UiDocument& outDoc) const override;

    [[nodiscard]] Result<std::string> encodeToString(const UiDocument& doc) const;
    [[nodiscard]] Status decodeFromString(std::string_view json, UiDocument& outDoc) const;
};

// Compact binary .cyuib codec with magic header, schema version, and XXH64 integrity verification.
class BinaryUiDocCodec final : public IUiDocCodec {
public:
    static constexpr u32 kMagic = 0x49555943u; // "CYUI" little-endian

    [[nodiscard]] std::string_view formatName() const noexcept override { return "cyui-binary"; }
    [[nodiscard]] Status encode(const UiDocument& doc, std::vector<u8>& outBytes) const override;
    [[nodiscard]] Status decode(cysokl::Span<const u8> bytes, UiDocument& outDoc) const override;
};

// Captures a live WidgetTree subtree into a declarative UiDocument (WYSIWYG save).
[[nodiscard]] UiDocument captureDocument(const WidgetTree& tree, WidgetId subtreeRoot = {},
                                         const UiMaterialLibrary* materials = nullptr,
                                         std::string_view docName = "Captured");

// Instantiates a UiDocument into `tree` under `parent` (or replaces root children if parent is invalid).
[[nodiscard]] Result<WidgetId> instantiateDocument(const UiDocument& doc, WidgetTree& tree, WidgetId parent = {},
                                                   const UiMaterialLibrary* materials = nullptr);

} // namespace cyvitryx
