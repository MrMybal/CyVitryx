// CyVitryx - src/text/Localization.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/text/Localization.h"
#include "debug/Trace.h"

namespace cyvitryx {

void LocalizationTable::setString(std::string_view locale, std::string_view key, std::string_view value) {
    LocaleMap* map = locales_.find(locale);
    if (!map) {
        locales_.insert(std::string(locale), LocaleMap{});
        map = locales_.find(locale);
    }
    if (map) {
        map->insertOrAssign(std::string(key), std::string(value));
    }
}

std::string_view LocalizationTable::resolve(std::string_view key) const noexcept {
    if (const LocaleMap* activeMap = locales_.find(activeLocale_)) {
        if (const std::string* val = activeMap->find(key)) {
            return *val;
        }
    }
    if (activeLocale_ != fallbackLocale_) {
        if (const LocaleMap* fbMap = locales_.find(fallbackLocale_)) {
            if (const std::string* val = fbMap->find(key)) {
                return *val;
            }
        }
    }
    return key;
}

std::string LocalizationTable::resolveString(std::string_view key) const { return std::string(resolve(key)); }

std::string LocalizationTable::format(std::string_view key, cysokl::Span<const FormatArg> args) const {
    const std::string_view tmpl = resolve(key);
    std::string out;
    out.reserve(tmpl.size() + 32);
    // Position of the first '}' after the current '{', cached across iterations: every '{' between two '}' shares
    // the same answer, so unbalanced input (e.g. 100k '{' from player chat) stays linear instead of quadratic.
    usize nextClose = 0;
    bool closeValid = false;
    usize i = 0;
    while (i < tmpl.size()) {
        if (tmpl[i] == '{') {
            if (!closeValid || (nextClose != std::string_view::npos && nextClose <= i)) {
                nextClose = tmpl.find('}', i + 1);
                closeValid = true;
            }
            const usize close = nextClose;
            if (close == std::string_view::npos) {
                out.append(tmpl.data() + i, tmpl.size() - i); // no '}' left: nothing more can be substituted
                break;
            }
            const std::string_view token = tmpl.substr(i + 1, close - i - 1);
            bool replaced = false;
            for (usize a = 0; a < args.size(); ++a) {
                if (args[a].name == token) {
                    out.append(args[a].value.data(), args[a].value.size());
                    replaced = true;
                    break;
                }
            }
            if (replaced) {
                i = close + 1;
                continue;
            }
        }
        out.push_back(tmpl[i]);
        ++i;
    }
    return out;
}

u32 LocalizationTable::applyToTree(WidgetTree& tree) const {
    CYV_TRACE_SCOPE("CyVitryx.LocalizationTable.applyToTree");
    u32 updated = 0;
    tree.traversePreOrder(tree.root(), [&](WidgetNode& n) {
        if (n.payload.localizationKey.empty()) {
            return;
        }
        const std::string_view translated = resolve(n.payload.localizationKey);
        if (n.payload.text != translated) {
            n.payload.text.assign(translated.data(), translated.size());
            tree.markDirty(n.id, WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
            ++updated;
        }
    });
    return updated;
}

} // namespace cyvitryx
