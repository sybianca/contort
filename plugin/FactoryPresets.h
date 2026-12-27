// SPDX-License-Identifier: AGPL-3.0-only
// The embedded, read-only presets in stable menu order (docs/MATRICE.md).
#pragma once

#include "PresetFile.h"

#include <vector>

namespace contort
{

const std::vector<Preset>& factoryPresets();

} // namespace contort
