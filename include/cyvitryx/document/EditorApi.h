// CyVitryx - document/EditorApi.h
// WYSIWYG Editor integration API: Z-order hit-testing, property introspection & live editing,
// layout gizmos, and Hot-Reload with selection preservation.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/binding/DataBinding.h"
#include "cyvitryx/document/UiDocument.h"

#include <string>
#include <string_view>
#include <vector>

namespace cyvitryx {

enum class EditorPropertyKind : u8 {
    String = 0,
    Float = 1,
    Int = 2,
    Bool = 3,
    Color = 4,
    Vec2 = 5,
    MaterialScalar = 6,
    MaterialColor = 7,
};

struct EditorPropertyDesc {
    std::string name;
    std::string category; // "General", "Layout", "Style", "Material", "Content"
    EditorPropertyKind kind = EditorPropertyKind::String;
    BindingValue value{};
    f32 minValue = 0.0f;
    f32 maxValue = 1.0f;
};

struct EditorLayoutGizmo {
    WidgetId widget{};
    Rect2f borderBox{};
    Rect2f contentBox{};
    Rect2f marginBox{};
    Rect2f parentContentBox{};
    Vec2 anchorMinPx{};
    Vec2 anchorMaxPx{};
    Vec2 pivotPx{};
};

struct HotReloadReport {
    u32 revision = 0;
    WidgetId rebuiltRoot{};
    WidgetId restoredSelection{};
};

class EditorApi {
public:
    // Topmost widget under `point` in exact paint / Z-order (respecting UiLayer, zOrder, tree order, clip).
    // The point is mapped through each widget's world transform (Transform2D composed down the hierarchy, as
    // rendered), so translated / rotated / scaled widgets are hit where they are drawn.
    [[nodiscard]] WidgetId hitTest(const WidgetTree& tree, Vec2 point) const noexcept;

    // All widgets under `point` sorted front-to-back (topmost first).
    [[nodiscard]] std::vector<WidgetId> hitTestAll(const WidgetTree& tree, Vec2 point) const;

    // Returns full inspectable/editable property list for WYSIWYG property panels (including Slang uniforms).
    [[nodiscard]] std::vector<EditorPropertyDesc> inspectProperties(const WidgetTree& tree, WidgetId id) const;

    // Applies a live property edit by name (marks dirty flags automatically).
    [[nodiscard]] Status setProperty(WidgetTree& tree, WidgetId id, std::string_view propertyName,
                                     const BindingValue& value) const;

    // Computes margin/padding/border/anchor/pivot gizmo geometry for viewport overlay drawing.
    [[nodiscard]] EditorLayoutGizmo computeLayoutGizmo(const WidgetTree& tree, WidgetId id) const noexcept;

    // Live Hot-Reload: replaces `targetParent`'s children from `doc` while restoring selected widget by `idKey`.
    // On failure (invalid parent, document nested deeper than kUiDocMaxDepth) the existing children are kept.
    [[nodiscard]] Result<HotReloadReport> hotReload(WidgetTree& tree, WidgetId targetParent, const UiDocument& doc,
                                                    WidgetId currentSelection = {},
                                                    const UiMaterialLibrary* materials = nullptr);

    [[nodiscard]] u32 hotReloadRevision() const noexcept { return reloadRevision_; }

private:
    u32 reloadRevision_ = 0;
};

} // namespace cyvitryx
