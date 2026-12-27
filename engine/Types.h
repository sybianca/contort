// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <array>
#include <cstddef>

namespace contort {
using Stereo = std::array<double, 2>;
using Bands = std::array<Stereo, 3>;
inline constexpr std::size_t kLatency = 84;
}
