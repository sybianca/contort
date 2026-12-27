// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ParamTable.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace contort
{
// Builds the JUCE parameters from engine/ParamTable.h, in table order.
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

juce::String toJuce (std::string_view utf8);
// "12.0 dB", "4.00 kHz", "Saturation", "On": what hosts and the editor display.
juce::String parameterText (const params::Info&, double value);
// Accepts everything parameterText writes, plus a bare number. Unreadable text gives the default.
double parameterValue (const params::Info&, const juce::String& text);
} // namespace contort
