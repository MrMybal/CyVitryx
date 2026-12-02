// CyVitryx - src/widgets/Widget.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/widgets/Widget.h"

#include <algorithm>

namespace cyvitryx {

const char* toString(WidgetKind kind) noexcept {
    switch (kind) {
    case WidgetKind::Panel: return "Panel";
    case WidgetKind::Canvas: return "Canvas";
    case WidgetKind::FlexBox: return "FlexBox";
    case WidgetKind::HBox: return "HBox";
    case WidgetKind::VBox: return "VBox";
    case WidgetKind::Grid: return "Grid";
    case WidgetKind::ScrollView: return "ScrollView";
    case WidgetKind::TabView: return "TabView";
    case WidgetKind::Modal: return "Modal";
    case WidgetKind::Tooltip: return "Tooltip";
    case WidgetKind::VirtualList: return "VirtualList";
    case WidgetKind::VirtualGrid: return "VirtualGrid";
    case WidgetKind::Text: return "Text";
    case WidgetKind::RichText: return "RichText";
    case WidgetKind::Image: return "Image";
    case WidgetKind::NineSlice: return "NineSlice";
    case WidgetKind::VectorShape: return "VectorShape";
    case WidgetKind::Button: return "Button";
    case WidgetKind::Toggle: return "Toggle";
    case WidgetKind::Slider: return "Slider";
    case WidgetKind::ProgressBar: return "ProgressBar";
    case WidgetKind::RadialGauge: return "RadialGauge";
    case WidgetKind::TextInput: return "TextInput";
    case WidgetKind::Dropdown: return "Dropdown";
    case WidgetKind::ViewportWidget: return "ViewportWidget";
    case WidgetKind::Custom: return "Custom";
    }
    return "Unknown";
}

WidgetKind widgetKindFromString(std::string_view name) noexcept {
    if (name == "Panel") return WidgetKind::Panel;
    if (name == "Canvas") return WidgetKind::Canvas;
    if (name == "FlexBox") return WidgetKind::FlexBox;
    if (name == "HBox") return WidgetKind::HBox;
    if (name == "VBox") return WidgetKind::VBox;
    if (name == "Grid") return WidgetKind::Grid;
    if (name == "ScrollView") return WidgetKind::ScrollView;
    if (name == "TabView") return WidgetKind::TabView;
    if (name == "Modal") return WidgetKind::Modal;
    if (name == "Tooltip") return WidgetKind::Tooltip;
    if (name == "VirtualList") return WidgetKind::VirtualList;
    if (name == "VirtualGrid") return WidgetKind::VirtualGrid;
    if (name == "Text") return WidgetKind::Text;
    if (name == "RichText") return WidgetKind::RichText;
    if (name == "Image") return WidgetKind::Image;
    if (name == "NineSlice") return WidgetKind::NineSlice;
    if (name == "VectorShape") return WidgetKind::VectorShape;
    if (name == "Button") return WidgetKind::Button;
    if (name == "Toggle") return WidgetKind::Toggle;
    if (name == "Slider") return WidgetKind::Slider;
    if (name == "ProgressBar") return WidgetKind::ProgressBar;
    if (name == "RadialGauge") return WidgetKind::RadialGauge;
    if (name == "TextInput") return WidgetKind::TextInput;
    if (name == "Dropdown") return WidgetKind::Dropdown;
    if (name == "ViewportWidget") return WidgetKind::ViewportWidget;
    return WidgetKind::Custom;
}

WidgetTree::WidgetTree() {
    WidgetNode rootNode{};
    rootNode.kind = WidgetKind::Canvas;
    rootNode.name = "Root";
    rootNode.layout.mode = LayoutMode::Canvas;
    rootNode.layout.width = Length::pct(100.0f);
    rootNode.layout.height = Length::pct(100.0f);
    rootNode.hitTestVisible = false;
    root_ = nodes_.emplace(std::move(rootNode));
    if (WidgetNode* r = nodes_.find(root_)) {
        r->id = root_;
    }
}

WidgetId WidgetTree::createWidget(WidgetKind kind, std::string_view name, WidgetId parent) {
    WidgetNode node{};
    node.kind = kind;
    node.name = std::string(name);
    node.dirty = WidgetDirtyFlags::All;

    // Sensible defaults per kind
    switch (kind) {
    case WidgetKind::Canvas:
        node.layout.mode = LayoutMode::Canvas;
        break;
    case WidgetKind::HBox:
        node.layout.mode = LayoutMode::Flex;
        node.layout.flex.direction = FlexDirection::Row;
        break;
    case WidgetKind::VBox:
    case WidgetKind::FlexBox:
        node.layout.mode = LayoutMode::Flex;
        node.layout.flex.direction = FlexDirection::Column;
        break;
    case WidgetKind::Grid:
    case WidgetKind::VirtualGrid:
        node.layout.mode = LayoutMode::Grid;
        break;
    case WidgetKind::ScrollView:
    case WidgetKind::VirtualList:
        node.layout.mode = LayoutMode::Flex;
        node.layout.flex.direction = FlexDirection::Column;
        node.clipChildren = true;
        node.interactive = true;
        break;
    case WidgetKind::Modal:
        node.layer = UiLayer::Modal;
        node.layout.mode = LayoutMode::Canvas;
        node.interactive = true;
        break;
    case WidgetKind::Tooltip:
        node.layer = UiLayer::Tooltip;
        node.hitTestVisible = false;
        break;
    case WidgetKind::Button:
    case WidgetKind::Toggle:
    case WidgetKind::Slider:
    case WidgetKind::TextInput:
    case WidgetKind::Dropdown:
        node.interactive = true;
        node.focusable = true;
        break;
    default:
        break;
    }

    const WidgetId id = nodes_.emplace(std::move(node));
    if (WidgetNode* created = nodes_.find(id)) {
        created->id = id;
    }

    const WidgetId targetParent = isAlive(parent) ? parent : root_;
    if (WidgetNode* created = nodes_.find(id)) {
        created->parent = targetParent;
    }
    if (WidgetNode* p = nodes_.find(targetParent)) {
        p->children.push_back(id);
    }
    markDirty(id, WidgetDirtyFlags::All);
    return id;
}

bool WidgetTree::isAncestorOf(WidgetId potentialAncestor, WidgetId nodeId) const noexcept {
    WidgetId cur = nodeId;
    while (cur.isValid()) {
        if (cur == potentialAncestor) {
            return true;
        }
        const WidgetNode* n = nodes_.find(cur);
        cur = n ? n->parent : WidgetId::invalid();
    }
    return false;
}

Status WidgetTree::reparent(WidgetId child, WidgetId newParent, usize insertIndex) {
    if (!isAlive(child) || !isAlive(newParent)) {
        return makeError(UiError::InvalidWidget, "reparent: invalid child or parent WidgetId");
    }
    if (child == root_) {
        return makeError(UiError::HierarchyCycle, "reparent: cannot reparent root");
    }
    if (isAncestorOf(child, newParent)) {
        return makeError(UiError::HierarchyCycle, "reparent: cycle detected");
    }

    WidgetNode* childNode = nodes_.find(child);
    const WidgetId oldParent = childNode->parent;
    if (WidgetNode* oldP = nodes_.find(oldParent)) {
        auto& kids = oldP->children;
        kids.erase(std::remove(kids.begin(), kids.end(), child), kids.end());
        markDirty(oldParent, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    }

    childNode = nodes_.find(child);
    childNode->parent = newParent;

    WidgetNode* newP = nodes_.find(newParent);
    if (insertIndex >= newP->children.size()) {
        newP->children.push_back(child);
    } else {
        newP->children.insert(newP->children.begin() + static_cast<std::ptrdiff_t>(insertIndex), child);
    }
    markDirty(child, WidgetDirtyFlags::All);
    markDirty(newParent, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    return Status::success();
}

void WidgetTree::destroySubtreeUnchecked(WidgetId id) {
    // Copy child list before mutating SlotMap
    std::vector<WidgetId> kids;
    if (WidgetNode* n = nodes_.find(id)) {
        kids = std::move(n->children);
        if (!n->idKey.empty()) {
            idKeyMap_.erase(Name(n->idKey));
        }
    }
    for (WidgetId c : kids) {
        destroySubtreeUnchecked(c);
    }
    nodes_.erase(id);
}

Status WidgetTree::destroyWidget(WidgetId id) {
    if (!isAlive(id)) {
        return makeError(UiError::InvalidWidget, "destroyWidget: invalid or stale WidgetId");
    }
    if (id == root_) {
        return makeError(UiError::InvalidWidget, "destroyWidget: cannot destroy root widget");
    }

    const WidgetId parentId = nodes_.find(id)->parent;
    if (WidgetNode* p = nodes_.find(parentId)) {
        auto& kids = p->children;
        kids.erase(std::remove(kids.begin(), kids.end(), id), kids.end());
        markDirty(parentId, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    }
    destroySubtreeUnchecked(id);
    return Status::success();
}

Status WidgetTree::clearChildren(WidgetId parent) {
    WidgetNode* p = nodes_.find(parent);
    if (!p) {
        return makeError(UiError::InvalidWidget, "clearChildren: invalid WidgetId");
    }
    std::vector<WidgetId> kids = std::move(p->children);
    p->children.clear();
    for (WidgetId c : kids) {
        destroySubtreeUnchecked(c);
    }
    markDirty(parent, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    return Status::success();
}

bool WidgetTree::isAlive(WidgetId id) const noexcept { return nodes_.contains(id); }

WidgetNode* WidgetTree::get(WidgetId id) noexcept { return nodes_.find(id); }

const WidgetNode* WidgetTree::get(WidgetId id) const noexcept { return nodes_.find(id); }

Status WidgetTree::setIdKey(WidgetId id, std::string_view key) {
    WidgetNode* node = nodes_.find(id);
    if (!node) {
        return makeError(UiError::InvalidWidget, "setIdKey: invalid WidgetId");
    }
    if (!node->idKey.empty()) {
        idKeyMap_.erase(Name(node->idKey));
    }
    node->idKey = std::string(key);
    if (!node->idKey.empty()) {
        idKeyMap_.insertOrAssign(Name(node->idKey), id);
    }
    return Status::success();
}

WidgetId WidgetTree::findByIdKey(std::string_view key) const noexcept {
    if (key.empty()) {
        return WidgetId::invalid();
    }
    const WidgetId* found = idKeyMap_.find(Name(key));
    return (found && isAlive(*found)) ? *found : WidgetId::invalid();
}

void WidgetTree::markDirty(WidgetId id, WidgetDirtyFlags flags) noexcept {
    WidgetNode* node = nodes_.find(id);
    if (!node) {
        return;
    }
    node->dirty |= flags;

    WidgetDirtyFlags ancestorFlags = WidgetDirtyFlags::None;
    if (cysokl::hasAny(flags, WidgetDirtyFlags::Style | WidgetDirtyFlags::SubtreeStyle)) {
        ancestorFlags |= WidgetDirtyFlags::SubtreeStyle;
    }
    if (cysokl::hasAny(flags, WidgetDirtyFlags::Layout | WidgetDirtyFlags::SubtreeLayout)) {
        ancestorFlags |= WidgetDirtyFlags::SubtreeLayout;
    }
    if (cysokl::hasAny(flags, WidgetDirtyFlags::Visual | WidgetDirtyFlags::SubtreeVisual)) {
        ancestorFlags |= WidgetDirtyFlags::SubtreeVisual;
    }

    WidgetId cur = node->parent;
    while (cur.isValid()) {
        WidgetNode* anc = nodes_.find(cur);
        if (!anc) {
            break;
        }
        if (cysokl::hasAll(anc->dirty, ancestorFlags)) {
            break;
        }
        anc->dirty |= ancestorFlags;
        cur = anc->parent;
    }
}

void WidgetTree::markAllDirty(WidgetDirtyFlags flags) noexcept {
    for (WidgetNode& node : nodes_) {
        node.dirty |= flags;
    }
}

void WidgetTree::resolveStyles(const StyleSheet& sheet, const UiMaterialLibrary* materials) noexcept {
    resolveSubtreeStyles(root_, sheet, materials, 1.0f, false);
}

void WidgetTree::resolveSubtreeStyles(WidgetId id, const StyleSheet& sheet, const UiMaterialLibrary* materials,
                                      f32 parentOpacity, bool forceCascade) noexcept {
    WidgetNode* node = nodes_.find(id);
    if (!node) {
        return;
    }
    const bool needSelf = forceCascade || cysokl::hasAny(node->dirty, WidgetDirtyFlags::Style);
    const bool needSubtree = forceCascade || cysokl::hasAny(node->dirty, WidgetDirtyFlags::SubtreeStyle);

    if (!needSelf && !needSubtree) {
        return;
    }

    bool opacityChanged = false;
    if (needSelf) {
        const f32 prevOpacity = node->computedOpacity;
        const cysokl::Span<const Name> classes(node->styleClasses.data(), node->styleClasses.size());
        sheet.resolve(classes, node->inlineStyle, node->state, node->resolvedStyle);

        if (node->resolvedStyle.hasPaddingOverride) {
            node->layout.padding = node->resolvedStyle.padding;
        }
        if (node->resolvedStyle.hasMarginOverride) {
            node->layout.margin = node->resolvedStyle.margin;
        }
        if (node->resolvedStyle.hasWidthOverride) {
            node->layout.width = node->resolvedStyle.width;
        }
        if (node->resolvedStyle.hasHeightOverride) {
            node->layout.height = node->resolvedStyle.height;
        }
        if (node->resolvedStyle.clipChildren) {
            node->clipChildren = true;
        }
        if (materials && !node->hasCustomMaterial && node->resolvedStyle.materialId.isValid()) {
            node->material = materials->instantiate(node->resolvedStyle.materialId);
        }

        node->computedOpacity = parentOpacity * node->resolvedStyle.opacity;
        opacityChanged = (prevOpacity != node->computedOpacity);
        node->dirty = static_cast<WidgetDirtyFlags>(static_cast<u32>(node->dirty) &
                                                    ~static_cast<u32>(WidgetDirtyFlags::Style));
    }

    const f32 myOpacity = node->computedOpacity;
    const usize childCount = node->children.size();
    for (usize i = 0; i < childCount; ++i) {
        resolveSubtreeStyles(node->children[i], sheet, materials, myOpacity, forceCascade || opacityChanged);
    }

    node->dirty = static_cast<WidgetDirtyFlags>(static_cast<u32>(node->dirty) &
                                                ~static_cast<u32>(WidgetDirtyFlags::SubtreeStyle));
}

} // namespace cyvitryx
