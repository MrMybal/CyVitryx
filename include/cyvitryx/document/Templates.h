// CyVitryx - document/Templates.h
// Reusable UI Prefabs/Templates with named slots and property overrides.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/binding/DataBinding.h"
#include "cyvitryx/document/UiDocument.h"

#include <cysokl/containers/HashMap.h>
#include <string>
#include <string_view>
#include <vector>

namespace cyvitryx {

struct TemplatePropertyOverride {
    std::string targetIdKey;  // idKey inside the template blueprint
    std::string propertyName; // "text", "backgroundColor", "opacity", "value", "material.<param>", etc.
    BindingValue value{};
};

struct TemplateSlotContent {
    std::string slotIdKey; // idKey of the container slot inside the template blueprint
    UiDocNode childNode{}; // Declarative child subtree to inject into the slot
};

struct TemplateInstantiateParams {
    std::string instanceIdPrefix; // Optional prefix for idKeys to keep multiple instances unique
    std::vector<TemplatePropertyOverride> propertyOverrides;
    std::vector<TemplateSlotContent> slotContents;
};

struct UiTemplate {
    std::string name;
    UiDocNode blueprint{};
    std::vector<std::string> declaredSlots;
};

class UiTemplateRegistry {
public:
    void registerTemplate(UiTemplate tmpl);
    [[nodiscard]] const UiTemplate* find(std::string_view name) const noexcept;
    [[nodiscard]] usize count() const noexcept { return templates_.size(); }

    // Instantiates a named template into `tree` under `parent`, applying slot injections & property overrides.
    [[nodiscard]] Result<WidgetId> instantiate(std::string_view templateName, WidgetTree& tree, WidgetId parent,
                                               const TemplateInstantiateParams& params = {},
                                               const UiMaterialLibrary* materials = nullptr) const;

private:
    cysokl::HashMap<std::string, UiTemplate> templates_;
};

} // namespace cyvitryx
