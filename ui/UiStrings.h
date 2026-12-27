// SPDX-License-Identifier: AGPL-3.0-only
// Every text of the window. English only, UTF-8.
#pragma once

#include <juce_core/juce_core.h>

#include <array>

namespace contort::ui::strings
{
inline juce::String text (const char* utf8) { return juce::String::fromUTF8 (utf8); }

inline constexpr auto kProductName = "Contort";
inline constexpr auto kSubtitle = "Multiband Distortion";
inline constexpr std::array<const char*, 3> kBandNames { "Low", "Mid", "High" };
inline constexpr auto kSave = "Save";
inline constexpr auto kUndo = "Undo";
inline constexpr auto kRedo = "Redo";
inline constexpr auto kA = "A";
inline constexpr auto kB = "B";
inline constexpr auto kBypass = "Bypass";
inline constexpr auto kLink = "Link";
inline constexpr auto kSolo = "Solo";
inline constexpr auto kPreviousPreset = "Previous preset";
inline constexpr auto kNextPreset = "Next preset";
inline constexpr auto kPreset = "Preset";
inline constexpr auto kFactory = "Factory";
inline constexpr auto kUser = "User";
inline constexpr auto kNoPreset = "No preset";
inline constexpr auto kSaveTitle = "Save preset";
inline constexpr auto kSaveMessage = "Name of the preset";
inline constexpr auto kOverwrite = "Overwrite";
inline constexpr auto kDelete = "Delete current preset";
inline constexpr auto kCancel = "Cancel";

inline constexpr auto kCrossovers = "Crossovers";
inline constexpr auto kInOut = "In / Out";
inline constexpr auto kLowCut = "Low";
inline constexpr auto kHighCut = "High";
inline constexpr auto kStaticTransfer = "Static transfer";
inline constexpr auto kGateOpen = "Gate open";
inline constexpr auto kBandPassAtRest = "BP at rest";
inline constexpr auto kAxes = "Out \xc2\xb1" "2  /  In \xc2\xb1" "1";

inline constexpr auto kDucking = "Ducking";
inline constexpr auto kMaster = "Master";
inline constexpr auto kAutoGain = "Auto Gain";
inline constexpr auto kOversampling = "Oversampling";
inline constexpr auto kNoSidechain = "No sidechain";
inline constexpr auto kNoSignal = "No signal";
inline constexpr auto kSidechainActive = "Sidechain active";
inline constexpr auto kInternal = "Internal detector";
inline constexpr auto kMixLocked = "Mix \xc2\xb7 Locked";
inline constexpr auto kMixLockHelp = "Click to keep Global Mix when presets change";
inline constexpr auto kHelp = "Drag knobs horizontally \xc2\xb7 Shift: fine \xc2\xb7 Double-click: reset \xc2\xb7 Click a value to type it";

// Contextual help, one sentence per band control (in BandField order) then per common parameter (in
// params::Index order).
inline constexpr std::array<const char*, 8> kBandHelp {
    "Type: the distortion applied to this band.",
    "Drive: level into the distortion, added to Global Drive.",
    "Character: shape of the chosen distortion.",
    "Tone: tilts the highs of the distorted signal around 1.5 kHz.",
    "Level: volume of the distorted signal.",
    "Mix: balance between the clean and distorted band.",
    "Solo: listen to this band; several bands may be soloed.",
    "Bypass: plays this band clean, still ducked." };
inline constexpr std::array<const char*, 15> kCommonHelp {
    "Low / Mid crossover frequency.", "Mid / High crossover frequency.",
    "Input: level before the band split.", "Global Drive: added to the Drive of every band.",
    "Global Mix: balance between clean and distorted for all bands. Click the name to lock it.",
    "Output: final level.", "Auto Gain: evens out the loudness change of the distortion.",
    "Oversampling: higher values reduce aliasing and use more CPU.", "Bypass: plays the input, delayed to match.",
    "Duck: how much the trigger lowers the sound.", "Target: duck the Low band only, or all bands.",
    "Source: duck from the input or from the side-chain.", "Sensitivity: gain of the ducking detector.",
    "Attack: how fast the ducking engages.", "Release: how fast the sound comes back." };
inline constexpr auto kLinkHelp = "Link: moves Drive, Character, Tone, Level and Mix together across linked bands.";
} // namespace contort::ui::strings
