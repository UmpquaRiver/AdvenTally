// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLatin1StringView>

namespace adv {

/** Application version, from the CMake project() version. */
inline constexpr QLatin1StringView kVersion{ADVENTALLY_VERSION};

} // namespace adv
