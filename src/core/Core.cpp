// CyVitryx - src/core/Core.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/core/Version.h"

#include <cyskalyr/core/Version.h>
#include <cysokl/types/Version.h>

namespace cyvitryx {

cysokl::Version linkedVersion() noexcept { return kCyVitryxVersion; }

cysokl::Version builtAgainstCySoklVersion() noexcept { return cysokl::kCySoklVersion; }

cysokl::Version builtAgainstCySkalyrVersion() noexcept { return cyskalyr::kCySkalyrVersion; }

} // namespace cyvitryx
