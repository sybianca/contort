// SPDX-License-Identifier: AGPL-3.0-only
// The embedded, read-only presets (docs/SPEC.md): "Init" (the defaults) and "Under the Kick".
#pragma once

#include "PresetFile.h"

#include <vector>

namespace contort
{

const std::vector<Preset>& factoryPresets();

} // namespace contort
