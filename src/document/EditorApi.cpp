// CyVitryx - src/document/EditorApi.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/document/EditorApi.h"

#include <cyskalyr/core/Scalar.h>

#include <algorithm>

namespace cyvitryx {

namespace {

struct HitCandidate {
    WidgetId id{};
    u16 layer = 0;
    i32 zOrder = 0;
    u32 treeOrder = 0;
};

static void collectHits(const WidgetTree& tree, WidgetId id, Vec2 point, const Rect2f& clip,
                        std::vector<HitCandidate>& out, u32& counter) {
    const WidgetNode* n = tree.get(id);
    if (!n || n->resolvedStyle.visibility != Visibility::Visible) {
        return;
    }
    const u32 myOrder = counter++;
    const Rect2f effectiveClip = n->clipChildren ? clip.intersect(n->layoutRect) : clip;
    if (n->hitTestVisible && clip.contains(point) && n->layoutRect.contains(point)) {
        out.push_back({id, static_cast<u16>(n->layer), n->zOrder, myOrder});
    }
    for (WidgetId cid : n->children) {
        collectHits(tree, cid, point, effectiveClip, out, counter);
    }
}

} // namespace

std::vector<WidgetId> EditorApi::hitTestAll(const WidgetTree& tree, Vec2 point) const {
    std::vector<HitCandidate> candidates;
    u32 counter = 0;
    const WidgetNode* root = tree.get(tree.root());
    const Rect2f rootClip = root ? root->layoutRect : Rect2f{0, 0, 1e6f, 1e6f};
    collectHits(tree, tree.root(), point, rootClip, candidates, counter);

    // Front-to-back sort (highest layer -> highest zOrder -> latest treeOrder)
    std::sort(candidates.begin(), candidates.end(), [](const HitCandidate& a, const HitCandidate& b) {
        if (a.layer != b.layer) return a.layer > b.layer;
        if (a.zOrder != b.zOrder) return a.zOrder > b.zOrder;
        return a.treeOrder > b.treeOrder;
    });

    std::vector<WidgetId> result;
    result.reserve(candidates.size());
    for (const auto& c : candidates) {
        result.push_back(c.id);
    }
    return result;
}

WidgetId EditorApi::hitTest(const WidgetTree& tree, Vec2 point) const noexcept {
    WidgetId best{};
    u16 bestLayer = 0;
    i32 bestZ = -2147483647;
    u32 bestOrder = 0;
    u32 order = 0;

    const WidgetNode* root = tree.get(tree.root());
    const Rect2f rootClip = root ? root->layoutRect : Rect2f{0, 0, 1e6f, 1e6f};

    auto visit = [&](auto& self, WidgetId id, const Rect2f& clip) -> void {
        const WidgetNode* n = tree.get(id);
        if (!n || n->resolvedStyle.visibility != Visibility::Visible) return;
        const u32 myOrder = order++;
        if (n->hitTestVisible && clip.contains(point) && n->layoutRect.contains(point)) {
            const u16 l = static_cast<u16>(n->layer);
            const bool better = !best.isValid() || l > bestLayer || (l == bestLayer && n->zOrder > bestZ) ||
                                (l == bestLayer && n->zOrder == bestZ && myOrder > bestOrder);
            if (better) {
                best = id;
                bestLayer = l;
                bestZ = n->zOrder;
                bestOrder = myOrder;
            }
        }
        const Rect2f nextClip = n->clipChildren ? clip.intersect(n->layoutRect) : clip;
        for (WidgetId cid : n->children) {
            self(self, cid, nextClip);
        }
    };
    visit(visit, tree.root(), rootClip);
    return best;
}

std::vector<EditorPropertyDesc> EditorApi::inspectProperties(const WidgetTree& tree, WidgetId id) const {
    std::vector<EditorPropertyDesc> props;
    const WidgetNode* n = tree.get(id);
    if (!n) return props;

    props.push_back({"name", "General", EditorPropertyKind::String, n->name, 0, 0});
    props.push_back({"idKey", "General", EditorPropertyKind::String, n->idKey, 0, 0});
    props.push_back({"zOrder", "General", EditorPropertyKind::Int, static_cast<i64>(n->zOrder), -1000, 1000});
    props.push_back({"interactive", "General", EditorPropertyKind::Bool, n->interactive, 0, 1});
    props.push_back({"clipChildren", "General", EditorPropertyKind::Bool, n->clipChildren, 0, 1});

    props.push_back({"width", "Layout", EditorPropertyKind::Float, static_cast<f64>(n->layout.width.value), 0, 4096});
    props.push_back({"height", "Layout", EditorPropertyKind::Float, static_cast<f64>(n->layout.height.value), 0, 4096});
    props.push_back({"flexGrow", "Layout", EditorPropertyKind::Float, static_cast<f64>(n->layout.flexGrow), 0, 16});

    props.push_back({"opacity", "Style", EditorPropertyKind::Float, static_cast<f64>(n->resolvedStyle.opacity), 0, 1});
    props.push_back(
        {"backgroundColor", "Style", EditorPropertyKind::Color, n->resolvedStyle.backgroundColor, 0, 1});
    props.push_back({"borderColor", "Style", EditorPropertyKind::Color, n->resolvedStyle.borderColor, 0, 1});
    props.push_back(
        {"borderWidth", "Style", EditorPropertyKind::Float, static_cast<f64>(n->resolvedStyle.borderWidth), 0, 32});
    props.push_back({"cornerRadius", "Style", EditorPropertyKind::Float,
                     static_cast<f64>(n->resolvedStyle.cornerRadii.topLeft), 0, 128});
    props.push_back({"textColor", "Style", EditorPropertyKind::Color, n->resolvedStyle.textColor, 0, 1});
    props.push_back({"fontSize", "Style", EditorPropertyKind::Float, static_cast<f64>(n->resolvedStyle.fontSize), 6, 128});

    props.push_back({"text", "Content", EditorPropertyKind::String, n->payload.text, 0, 0});
    props.push_back({"value", "Content", EditorPropertyKind::Float, static_cast<f64>(n->payload.value),
                     n->payload.minValue, n->payload.maxValue});

    if (n->material.isValid()) {
        for (u8 i = 0; i < n->material.scalarCount; ++i) {
            if (!n->material.scalarNames[i].empty()) {
                props.push_back({"material." + std::string(n->material.scalarNames[i].view()), "Material",
                                 EditorPropertyKind::MaterialScalar, static_cast<f64>(n->material.scalarValues[i]),
                                 -100, 100});
            }
        }
        for (u8 i = 0; i < n->material.vecCount; ++i) {
            if (!n->material.vecNames[i].empty()) {
                props.push_back({"material." + std::string(n->material.vecNames[i].view()), "Material",
                                 EditorPropertyKind::MaterialColor, Color(n->material.vecValues[i]), 0, 1});
            }
        }
    }
    return props;
}

Status EditorApi::setProperty(WidgetTree& tree, WidgetId id, std::string_view propertyName,
                              const BindingValue& value) const {
    WidgetNode* n = tree.get(id);
    if (!n) {
        return makeError(UiError::InvalidWidget, "EditorApi::setProperty: invalid WidgetId");
    }
    if (propertyName == "name") {
        n->name = bindingValueToString(value);
    } else if (propertyName == "idKey") {
        return tree.setIdKey(id, bindingValueToString(value));
    } else if (propertyName == "zOrder") {
        n->zOrder = static_cast<i32>(bindingValueToFloat(value, 0.0f));
        tree.markDirty(id, WidgetDirtyFlags::Visual);
    } else if (propertyName == "interactive") {
        n->interactive = bindingValueToBool(value, false);
    } else if (propertyName == "clipChildren") {
        n->clipChildren = bindingValueToBool(value, false);
        tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    } else if (propertyName == "width") {
        n->layout.width = Length::px(bindingValueToFloat(value, 0.0f));
        tree.markDirty(id, WidgetDirtyFlags::Layout);
    } else if (propertyName == "height") {
        n->layout.height = Length::px(bindingValueToFloat(value, 0.0f));
        tree.markDirty(id, WidgetDirtyFlags::Layout);
    } else if (propertyName == "flexGrow") {
        n->layout.flexGrow = bindingValueToFloat(value, 0.0f);
        tree.markDirty(id, WidgetDirtyFlags::Layout);
    } else if (propertyName == "opacity") {
        n->inlineStyle.setOpacity(cyskalyr::saturate(bindingValueToFloat(value, 1.0f)));
        tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    } else if (propertyName == "backgroundColor") {
        if (const auto* c = std::get_if<Color>(&value)) {
            n->inlineStyle.setBackground(*c);
            tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        }
    } else if (propertyName == "borderColor") {
        if (const auto* c = std::get_if<Color>(&value)) {
            n->inlineStyle.setBorder(n->inlineStyle.borderWidth, *c);
            tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        }
    } else if (propertyName == "borderWidth") {
        n->inlineStyle.setBorder(bindingValueToFloat(value, 0.0f), n->inlineStyle.borderColor);
        tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    } else if (propertyName == "cornerRadius") {
        n->inlineStyle.setCornerRadii(CornerRadii::all(bindingValueToFloat(value, 0.0f)));
        tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    } else if (propertyName == "textColor") {
        if (const auto* c = std::get_if<Color>(&value)) {
            n->inlineStyle.setTextColor(*c);
            tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        }
    } else if (propertyName == "fontSize") {
        n->inlineStyle.setFont(n->inlineStyle.fontId, bindingValueToFloat(value, 16.0f));
        tree.markDirty(id, WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout);
    } else if (propertyName == "text") {
        n->payload.text = bindingValueToString(value);
        tree.markDirty(id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
    } else if (propertyName == "value") {
        n->payload.value = bindingValueToFloat(value, 0.0f);
        tree.markDirty(id, WidgetDirtyFlags::Visual);
    } else if (propertyName.starts_with("material.")) {
        const Name param(propertyName.substr(9));
        if (const auto* c = std::get_if<Color>(&value)) {
            n->material.setColor(param, *c);
        } else {
            n->material.setScalar(param, bindingValueToFloat(value, 0.0f));
        }
        n->hasCustomMaterial = true;
        tree.markDirty(id, WidgetDirtyFlags::Visual);
    } else {
        return Status(cysokl::ErrorCode::InvalidArgument, "EditorApi::setProperty: unknown property");
    }
    return Status::success();
}

EditorLayoutGizmo EditorApi::computeLayoutGizmo(const WidgetTree& tree, WidgetId id) const noexcept {
    EditorLayoutGizmo g{};
    const WidgetNode* n = tree.get(id);
    if (!n) return g;
    g.widget = id;
    g.borderBox = n->layoutRect;
    g.contentBox = n->contentRect;
    const Edges& m = n->layout.margin;
    g.marginBox = {n->layoutRect.x - m.left, n->layoutRect.y - m.top, n->layoutRect.width + m.horizontal(),
                   n->layoutRect.height + m.vertical()};
    if (const WidgetNode* p = tree.get(n->parent)) {
        g.parentContentBox = p->contentRect;
        g.anchorMinPx = {p->contentRect.x + n->layout.anchor.minX * p->contentRect.width,
                         p->contentRect.y + n->layout.anchor.minY * p->contentRect.height};
        g.anchorMaxPx = {p->contentRect.x + n->layout.anchor.maxX * p->contentRect.width,
                         p->contentRect.y + n->layout.anchor.maxY * p->contentRect.height};
    }
    g.pivotPx = {n->layoutRect.x + n->transform.pivot.x * n->layoutRect.width,
                 n->layoutRect.y + n->transform.pivot.y * n->layoutRect.height};
    return g;
}

Result<HotReloadReport> EditorApi::hotReload(WidgetTree& tree, WidgetId targetParent, const UiDocument& doc,
                                             WidgetId currentSelection, const UiMaterialLibrary* materials) {
    const WidgetId parent = tree.isAlive(targetParent) ? targetParent : tree.root();
    std::string preservedIdKey;
    if (const WidgetNode* sel = tree.get(currentSelection)) {
        preservedIdKey = sel->idKey;
    }

    CY_TRY(tree.clearChildren(parent));
    CY_TRY_ASSIGN(WidgetId rebuiltRoot, instantiateDocument(doc, tree, parent, materials));

    ++reloadRevision_;
    HotReloadReport report{};
    report.revision = reloadRevision_;
    report.rebuiltRoot = rebuiltRoot;
    if (!preservedIdKey.empty()) {
        report.restoredSelection = tree.findByIdKey(preservedIdKey);
    }
    return report;
}

} // namespace cyvitryx
