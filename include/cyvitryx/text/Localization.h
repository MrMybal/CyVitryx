// CyVitryx - text/Localization.h
// Dynamic i18n StringTable with locale switching, placeholder formatting, and live WidgetTree updates.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/widgets/Widget.h"

#include <cysokl/containers/HashMap.h>
#include <cysokl/containers/Span.h>
#include <string>
#include <string_view>
#include <utility>

namespace cyvitryx {

struct FormatArg {
    std::string_view name;
    std::string_view value;
};

class LocalizationTable {
public:
    void setFallbackLocale(std::string_view locale) { fallbackLocale_ = std::string(locale); }
    [[nodiscard]] std::string_view fallbackLocale() const noexcept { return fallbackLocale_; }

    void setActiveLocale(std::string_view locale) { activeLocale_ = std::string(locale); }
    [[nodiscard]] std::string_view activeLocale() const noexcept { return activeLocale_; }

    void setString(std::string_view locale, std::string_view key, std::string_view value);

    // Resolves `key` in activeLocale -> fallbackLocale -> returns `key` itself if missing.
    // Lifetime: the view aliases either the table storage (invalidated by the next setString(), which may rehash)
    // or `key` itself when the key is missing. Use resolveString() to keep the result.
    [[nodiscard]] std::string_view resolve(std::string_view key) const noexcept;
    [[nodiscard]] std::string_view resolve(const char* key) const noexcept {
        return resolve(key ? std::string_view(key) : std::string_view{});
    }
    // A temporary std::string key would leave the returned view dangling on a miss: use resolveString().
    std::string_view resolve(std::string&& key) const = delete;

    // Owning variant of resolve(): safe to keep across setString() and with temporary keys.
    [[nodiscard]] std::string resolveString(std::string_view key) const;

    // Resolves `key` and substitutes `{argName}` placeholders.
    [[nodiscard]] std::string format(std::string_view key, cysokl::Span<const FormatArg> args) const;

    // Live-updates every widget in `tree` that carries a non-empty `payload.localizationKey`.
    u32 applyToTree(WidgetTree& tree) const;

private:
    using LocaleMap = cysokl::HashMap<std::string, std::string>;
    std::string activeLocale_ = "en";
    std::string fallbackLocale_ = "en";
    cysokl::HashMap<std::string, LocaleMap> locales_;
};

} // namespace cyvitryx
