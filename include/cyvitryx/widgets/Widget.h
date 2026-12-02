// CyVitryx - widgets/Widget.h
// Retained widget hierarchy with generational handles, dirty propagation, styles, materials, and metadata.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/layout/LayoutTypes.h"
#include "cyvitryx/style/Style.h"
#include "cyvitryx/style/UiMaterial.h"

#include <cysokl/containers/HashMap.h>
#include <cysokl/containers/SlotMap.h>
#include <cysokl/containers/SmallVector.h>
#include <string>
#include <string_view>
#include <vector>

namespace cyvitryx {

enum class WidgetKind : u16 {
    Panel = 0,
    Canvas,
    FlexBox,
    HBox,
    VBox,
    Grid,
    ScrollView,
    TabView,
    Modal,
    Tooltip,
    VirtualList,
    VirtualGrid,
    Text,
    RichText,
    Image,
    NineSlice,
    VectorShape,
    Button,
    Toggle,
    Slider,
    ProgressBar,
    RadialGauge,
    TextInput,
    Dropdown,
    ViewportWidget,
    Custom,
};

[[nodiscard]] const char* toString(WidgetKind kind) noexcept;
[[nodiscard]] WidgetKind widgetKindFromString(std::string_view name) noexcept;

enum class WidgetDirtyFlags : u32 {
    None = 0,
    Style = 1u << 0,
    Layout = 1u << 1,
    Visual = 1u << 2,
    SubtreeStyle = 1u << 3,
    SubtreeLayout = 1u << 4,
    SubtreeVisual = 1u << 5,
    All = Style | Layout | Visual | SubtreeStyle | SubtreeLayout | SubtreeVisual,
};
CY_ENABLE_BITFLAGS(WidgetDirtyFlags);

// Generic control / container state kept directly in WidgetNode for fast traversal & zero-alloc rendering.
struct WidgetPayload {
    std::string text;           // Text / RichText / Button label / TextInput / Tooltip text
    std::string localizationKey; // Optional i18n key resolved dynamically by Localization
    std::string placeholder;    // TextInput placeholder
    std::string tooltipText;    // Hover tooltip
    std::string bindingExpr;    // Optional MVVM binding path (e.g. "player.health")
    std::string dragType;       // DragAndDrop payload MIME/type tag

    TextureId textureId{};
    Rect2f uvRect{0.0f, 0.0f, 1.0f, 1.0f};
    Edges nineSliceBorders{};

    // Numeric control state (Slider / ProgressBar / RadialGauge / Toggle / TabView / Dropdown)
    f32 value = 0.0f;
    f32 minValue = 0.0f;
    f32 maxValue = 1.0f;
    f32 step = 0.0f;
    bool checked = false;
    i32 selectedIndex = 0;

    // RadialGauge / VectorShape parameters
    f32 startAngleRad = -1.5707963f; // -pi/2 (12 o'clock)
    f32 endAngleRad = 4.7123889f;    // +3pi/2
    f32 ringThickness = 12.0f;
    u32 vectorShapeType = 0; // 0=RoundedRect, 1=Circle, 2=BezierCurve
    Vec2 bezierP0{0.0f, 0.0f};
    Vec2 bezierP1{0.33f, 0.0f};
    Vec2 bezierP2{0.66f, 1.0f};
    Vec2 bezierP3{1.0f, 1.0f};

    // ScrollView state
    Vec2 scrollOffset{0.0f, 0.0f};
    Vec2 contentSize{0.0f, 0.0f};
    bool scrollHorizontal = false;
    bool scrollVertical = true;

    // TextInput state
    u32 cursorPos = 0;
    u32 selectionStart = 0;
    u32 selectionEnd = 0;
    u32 maxLength = 0; // 0 = unlimited
    bool multiline = false;
    bool passwordMode = false;

    // Dropdown / TabView items
    std::vector<std::string> options;
    bool dropdownOpen = false;

    // ViewportWidget (3D scene embed target handle / tag)
    u32 viewportTextureSlot = 0;
    u32 viewportId = 0;

    // Modal backdrop dimming
    bool modalOpen = false;
    bool modalDismissOnBackdrop = true;
};

struct WidgetNode {
    WidgetId id{};
    WidgetId parent{};
    std::vector<WidgetId> children;

    WidgetKind kind = WidgetKind::Panel;
    std::string name;  // Editor display name
    std::string idKey; // Stable declarative ID (for .cyui / Timeline / MVVM / Templates)

    UiStateFlags state = UiStateFlags::None;
    WidgetDirtyFlags dirty = WidgetDirtyFlags::All;
    UiLayer layer = UiLayer::Default;
    i32 zOrder = 0;

    Transform2D transform{};
    LayoutProps layout{};
    StyleProps inlineStyle{};
    ResolvedStyle resolvedStyle{};
    cysokl::SmallVector<Name, 4> styleClasses{};

    UiMaterialInstance material{};
    bool hasCustomMaterial = false;

    // Computed geometry (filled by LayoutEngine)
    Rect2f layoutRect{};  // logical pixels, screen space
    Rect2f contentRect{}; // logical pixels, inside padding
    Rect2f clipRect{};    // effective scissor rect
    Vec2 intrinsicSize{0.0f, 0.0f};
    f32 computedOpacity = 1.0f;

    // Capabilities / flags
    bool interactive = false;
    bool focusable = false;
    bool clipChildren = false;
    bool draggable = false;
    bool dropTarget = false;
    bool hitTestVisible = true;
    u32 userTag = 0;

    WidgetPayload payload{};
};

class WidgetTree {
public:
    WidgetTree();

    [[nodiscard]] WidgetId root() const noexcept { return root_; }
    [[nodiscard]] usize widgetCount() const noexcept { return nodes_.size(); }

    // Creates a widget and optionally attaches it under `parent` (defaults to root if invalid? No: explicit).
    WidgetId createWidget(WidgetKind kind, std::string_view name = {}, WidgetId parent = {});

    // Destroys a widget and its entire subtree. Rejects destroying root.
    Status destroyWidget(WidgetId id);

    // Reparents `child` under `newParent` (detects cycles and invalid handles).
    Status reparent(WidgetId child, WidgetId newParent, usize insertIndex = ~usize{0});

    // Destroys all children of `parent` (keeps `parent` alive).
    Status clearChildren(WidgetId parent);

    [[nodiscard]] bool isAlive(WidgetId id) const noexcept;
    [[nodiscard]] WidgetNode* get(WidgetId id) noexcept;
    [[nodiscard]] const WidgetNode* get(WidgetId id) const noexcept;

    // Stable declarative idKey lookup (for .cyui, EditorApi, Timelines, MVVM).
    Status setIdKey(WidgetId id, std::string_view key);
    [[nodiscard]] WidgetId findByIdKey(std::string_view key) const noexcept;

    // Dirty propagation: marks `id` with `flags` and walks ancestors with Subtree* flags.
    void markDirty(WidgetId id, WidgetDirtyFlags flags) noexcept;
    void markAllDirty(WidgetDirtyFlags flags = WidgetDirtyFlags::All) noexcept;

    // Resolves styles across dirty nodes (zero heap allocations in steady state).
    void resolveStyles(const StyleSheet& sheet, const UiMaterialLibrary* materials = nullptr) noexcept;

    // Pre-order depth-first traversal (no allocations).
    template <typename Fn>
    void traversePreOrder(WidgetId start, Fn&& fn) {
        WidgetNode* node = get(start);
        if (!node) {
            return;
        }
        fn(*node);
        // Iterate by index so callbacks inspecting children remain safe.
        for (usize i = 0; i < node->children.size(); ++i) {
            traversePreOrder(node->children[i], fn);
        }
    }

    template <typename Fn>
    void traversePreOrder(WidgetId start, Fn&& fn) const {
        const WidgetNode* node = get(start);
        if (!node) {
            return;
        }
        fn(*node);
        for (usize i = 0; i < node->children.size(); ++i) {
            traversePreOrder(node->children[i], fn);
        }
    }

    [[nodiscard]] bool isAncestorOf(WidgetId potentialAncestor, WidgetId nodeId) const noexcept;

private:
    void resolveSubtreeStyles(WidgetId id, const StyleSheet& sheet, const UiMaterialLibrary* materials,
                              f32 parentOpacity, bool forceCascade) noexcept;
    void destroySubtreeUnchecked(WidgetId id);

    cysokl::SlotMap<WidgetId, WidgetNode> nodes_;
    cysokl::HashMap<Name, WidgetId> idKeyMap_;
    WidgetId root_{};
};

} // namespace cyvitryx
