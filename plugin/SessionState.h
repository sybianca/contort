// SPDX-License-Identifier: AGPL-3.0-only
// The host session of one instance, as JSON (docs/SPEC.md): product "org.confine.contort", schema 1,
// kind "session". Never used on the audio thread; may run on any host thread.
#pragma once

#include "CompareSlots.h"
#include "ParameterSet.h"
#include "PresetStore.h"

#include <atomic>

#include <juce_core/juce_core.h>

namespace contort
{

// What the editor shows and a session remembers. Not parameters.
struct ViewState
{
    std::atomic<int> selectedBand { 0 };     // 0 Low, 1 Mid, 2 High
    std::atomic<bool> spectrum { true };     // input and output spectra shown
    std::atomic<int> scalePercent { 0 };     // 0: the session holds no window size
};

// The Auto Gain correction of the three bands, so that a reopened project does not start at 0 dB.
// The processing thread publishes `current`; a load leaves `restored` for it to take up.
struct AutoGainMemory
{
    std::array<std::atomic<float>, params::kBands> current {}, restored {};
    std::atomic<bool> pending { false };
};

struct SessionParts
{
    ParameterSet& parameters;
    CompareSlots& compare;
    PresetSession& presets;
    ViewState& view;
    AutoGainMemory& autoGain;
};

namespace session
{
inline constexpr int kSchema = 1;
inline constexpr int kMaxBytes = 256 * 1024;

juce::String save (const SessionParts&);

// False, with nothing changed at all, for anything that is not a session of this product and a known
// schema. Otherwise every parameter (bypass included), A/B, Link, preset choice, Mix lock and view are
// replaced; a missing value is the default, an unknown id is ignored.
bool load (const SessionParts&, const juce::String& text);
} // namespace session

} // namespace contort
