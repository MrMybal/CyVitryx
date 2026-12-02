// CyVitryx - core/Version.h
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include <cysokl/types/Version.h>

namespace cyvitryx {

inline constexpr cysokl::Version kCyVitryxVersion{0, 1, 0};

[[nodiscard]] cysokl::Version linkedVersion() noexcept;
[[nodiscard]] cysokl::Version builtAgainstCySoklVersion() noexcept;
[[nodiscard]] cysokl::Version builtAgainstCySkalyrVersion() noexcept;

} // namespace cyvitryx
