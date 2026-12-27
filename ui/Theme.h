// SPDX-License-Identifier: AGPL-3.0-only
// Colours and type sizes of the Studio window (docs/ui/studio.html), kept in line with Confine.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace contort::ui::theme
{
inline const juce::Colour kBackground { 0xff2a2d2f };
inline const juce::Colour kGraphBackground { 0xff191b1d };
inline const juce::Colour kFooterBackground { 0xff222527 };
inline const juce::Colour kPanelActive { 0xff33383b };
inline const juce::Colour kBandFill { 0xff202326 };
inline const juce::Colour kBandFillActive { 0xff293940 };
inline const juce::Colour kPanelBorder { 0xff44494c };

inline const juce::Colour kText { 0xffecedea };
inline const juce::Colour kTextMuted { 0xffb4b9bb };
inline const juce::Colour kTextSecondary { 0xffa9afb2 };

inline const juce::Colour kEffect { 0xff93cbea };   // curve, output spectrum, knob arc
inline const juce::Colour kReduction { 0xfff5a06a }; // ducking, live point
inline const juce::Colour kDry { 0xffb4b9bb };      // input spectrum
inline const juce::Colour kGrid { 0xff404548 };
inline const juce::Colour kButtonFill { 0xff222527 };
inline const juce::Colour kButtonOn { 0xffecedea };
inline const juce::Colour kButtonOnText { 0xff191b1d };
inline const juce::Colour kOutline { 0xff50565a };
inline const juce::Colour kKnobFace { 0xff3a3f42 };
inline const juce::Colour kKnobTrack { 0xff555c60 };
inline const juce::Colour kFocusRing { 0xffffffff };

inline constexpr float kFontTitlePx = 17.0f;
inline constexpr float kFontBandPx = 16.0f;
inline constexpr float kFontBodyPx = 13.0f;
inline constexpr float kFontSmallPx = 12.0f;
} // namespace contort::ui::theme
