// CyVitryx - src/document/Templates.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/document/Templates.h"
#include "debug/Trace.h"

namespace cyvitryx {

namespace {

static void applyPrefix(UiDocNode& node, std::string_view prefix) {
    if (!prefix.empty() && !node.idKey.empty()) {
        node.idKey = std::string(prefix) + "." + node.idKey;
    }
    for (auto& c : node.children) {
        applyPrefix(c, prefix);
    }
}

// An empty idKey never designates a node (otherwise it would silently match the first node without an idKey,
// typically the blueprint root).
static UiDocNode* findNodeByIdKey(UiDocNode& node, std::string_view idKey) {
    if (idKey.empty()) return nullptr;
    if (node.idKey == idKey) return &node;
    for (auto& c : node.children) {
        if (UiDocNode* hit = findNodeByIdKey(c, idKey)) return hit;
    }
    return nullptr;
}

static void applyOverrideToDocNode(UiDocNode& node, const TemplatePropertyOverride& ov) {
    if (ov.propertyName == "text") {
        node.text = bindingValueToString(ov.value);
    } else if (ov.propertyName == "localizationKey") {
        node.localizationKey = bindingValueToString(ov.value);
    } else if (ov.propertyName == "opacity") {
        node.hasOpacity = true;
        node.opacity = bindingValueToFloat(ov.value, 1.0f);
    } else if (ov.propertyName == "value") {
        node.value = bindingValueToFloat(ov.value, 0.0f);
    } else if (ov.propertyName == "checked") {
        node.checked = bindingValueToBool(ov.value, false);
    } else if (ov.propertyName == "visibility") {
        node.visibility = bindingValueToBool(ov.value, true) ? Visibility::Visible : Visibility::Collapsed;
    } else if (ov.propertyName == "backgroundColor") {
        if (const auto* c = std::get_if<Color>(&ov.value)) {
            node.hasBackground = true;
            node.backgroundColor = *c;
        }
    } else if (ov.propertyName == "textColor") {
        if (const auto* c = std::get_if<Color>(&ov.value)) {
            node.hasTextColor = true;
            node.textColor = *c;
        }
    } else if (ov.propertyName.starts_with("material.")) {
        const std::string paramName = ov.propertyName.substr(9);
        if (const auto* c = std::get_if<Color>(&ov.value)) {
            bool updated = false;
            for (auto& vp : node.materialVecs) {
                if (vp.name == paramName) {
                    vp.value = c->toVec4();
                    updated = true;
                    break;
                }
            }
            if (!updated) node.materialVecs.push_back({paramName, c->toVec4()});
        } else {
            const f32 sv = bindingValueToFloat(ov.value, 0.0f);
            bool updated = false;
            for (auto& sp : node.materialScalars) {
                if (sp.name == paramName) {
                    sp.value = sv;
                    updated = true;
                    break;
                }
            }
            if (!updated) node.materialScalars.push_back({paramName, sv});
        }
    }
}

} // namespace

void UiTemplateRegistry::registerTemplate(UiTemplate tmpl) {
    templates_.insertOrAssign(tmpl.name, std::move(tmpl));
}

const UiTemplate* UiTemplateRegistry::find(std::string_view name) const noexcept {
    return templates_.find(name);
}

Result<WidgetId> UiTemplateRegistry::instantiate(std::string_view templateName, WidgetTree& tree, WidgetId parent,
                                                 const TemplateInstantiateParams& params,
                                                 const UiMaterialLibrary* materials) const {
    CYV_TRACE_SCOPE("CyVitryx.UiTemplateRegistry.instantiate");
    const UiTemplate* tmpl = find(templateName);
    if (!tmpl) {
        return makeError(UiError::InvalidTemplate, "UiTemplateRegistry::instantiate: template not found");
    }

    UiDocNode copy = tmpl->blueprint;

    // Apply slot injections first (using original blueprint slot idKeys)
    for (const auto& sc : params.slotContents) {
        if (UiDocNode* slotNode = findNodeByIdKey(copy, sc.slotIdKey)) {
            slotNode->children.push_back(sc.childNode);
        }
    }

    // Apply property overrides (using original blueprint target idKeys)
    for (const auto& ov : params.propertyOverrides) {
        if (UiDocNode* target = findNodeByIdKey(copy, ov.targetIdKey)) {
            applyOverrideToDocNode(*target, ov);
        }
    }

    // Prefix all idKeys if requested so multiple prefab instances coexist cleanly
    if (!params.instanceIdPrefix.empty()) {
        applyPrefix(copy, params.instanceIdPrefix);
    }

    UiDocument tempDoc{};
    tempDoc.name = tmpl->name;
    tempDoc.root = std::move(copy);
    return instantiateDocument(tempDoc, tree, parent, materials);
}

} // namespace cyvitryx
