// SPDX-License-Identifier: AGPL-3.0-only
#include "LookAndFeel.h"

#include <cmath>

namespace contort::ui
{
namespace
{
constexpr float kCorner = 4.0f;
constexpr float kArcThickness = 3.0f;
constexpr float kPointerLength = 11.0f;
constexpr float kPointerWidth = 2.0f;
} // namespace

LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, theme::kBackground);
    setColour (juce::TextButton::buttonColourId, theme::kButtonFill);
    setColour (juce::TextButton::textColourOffId, theme::kText);
    setColour (juce::TextButton::textColourOnId, theme::kButtonOnText);
    setColour (juce::ComboBox::backgroundColourId, theme::kButtonFill);
    setColour (juce::ComboBox::textColourId, theme::kText);
    setColour (juce::ComboBox::outlineColourId, theme::kOutline);
    setColour (juce::ComboBox::arrowColourId, theme::kTextMuted);
    setColour (juce::PopupMenu::backgroundColourId, theme::kFooterBackground);
    setColour (juce::PopupMenu::textColourId, theme::kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::kKnobFace);
    setColour (juce::PopupMenu::highlightedTextColourId, theme::kText);
    setColour (juce::PopupMenu::headerTextColourId, theme::kTextSecondary);
    setColour (juce::Label::textColourId, theme::kText);
    setColour (juce::Slider::textBoxTextColourId, theme::kTextMuted);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, theme::kKnobTrack);
    setColour (juce::TextEditor::backgroundColourId, theme::kButtonFill);
    setColour (juce::TextEditor::textColourId, theme::kText);
    setColour (juce::TextEditor::highlightColourId, theme::kKnobTrack);
    setColour (juce::CaretComponent::caretColourId, theme::kText);
    setColour (juce::AlertWindow::backgroundColourId, theme::kBackground);
    setColour (juce::AlertWindow::textColourId, theme::kText);
    setColour (juce::AlertWindow::outlineColourId, theme::kOutline);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int) { return fonts_->regular (theme::kFontBodyPx); }
juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&) { return fonts_->regular (theme::kFontBodyPx); }
juce::Font LookAndFeel::getPopupMenuFont() { return fonts_->regular (theme::kFontBodyPx); }
juce::Font LookAndFeel::getAlertWindowTitleFont() { return fonts_->semiBold (theme::kFontTitlePx); }
juce::Font LookAndFeel::getAlertWindowMessageFont() { return fonts_->regular (theme::kFontBodyPx); }
juce::Font LookAndFeel::getAlertWindowFont() { return fonts_->regular (theme::kFontBodyPx); }

juce::Font LookAndFeel::getLabelFont (juce::Label& label)
{
    return fonts_->regular (label.getFont().getHeight() < 14.0f ? theme::kFontSmallPx : theme::kFontBodyPx);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                        bool highlighted, bool)
{
    const auto area = button.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour ((button.getToggleState() ? theme::kButtonOn : theme::kButtonFill)
                     .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle (area, kCorner);
    const bool focus = button.hasKeyboardFocus (false);
    g.setColour (highlighted || focus ? theme::kFocusRing : theme::kOutline);
    g.drawRoundedRectangle (area, kCorner, focus ? 2.0f : 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    g.setFont (button.getToggleState() ? fonts_->semiBold (theme::kFontBodyPx) : fonts_->regular (theme::kFontBodyPx));
    g.setColour ((button.getToggleState() ? theme::kButtonOnText : theme::kText)
                     .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.4f));
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.9f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<int> (width, height).toFloat().reduced (0.5f);
    g.setColour (theme::kButtonFill);
    g.fillRoundedRectangle (area, kCorner);
    const bool focus = box.hasKeyboardFocus (true);
    g.setColour (focus || box.isMouseOver (true) ? theme::kFocusRing : theme::kOutline);
    g.drawRoundedRectangle (area, kCorner, focus ? 2.0f : 1.0f);
    juce::Path arrow;
    const float x = static_cast<float> (width) - 12.0f, y = static_cast<float> (height) * 0.5f;
    arrow.addTriangle (x - 4.0f, y - 2.0f, x + 4.0f, y - 2.0f, x, y + 3.0f);
    g.setColour (theme::kTextMuted);
    g.fillPath (arrow);
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (2, 0, box.getWidth() - 20, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                                    float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float radius = std::min (area.getWidth(), area.getHeight()) * 0.5f - 1.0f;
    const auto centre = area.getCentre();
    const float angle = startAngle + position * (endAngle - startAngle);
    const float arcRadius = radius - kArcThickness * 0.5f;

    const auto arc = [&] (float from, float to, juce::Colour colour)
    {
        juce::Path p;
        p.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, from, to, true);
        g.setColour (colour.withMultipliedAlpha (slider.isEnabled() ? 1.0f : 0.4f));
        g.strokePath (p, juce::PathStrokeType (kArcThickness));
    };
    arc (startAngle, endAngle, theme::kKnobTrack);
    arc (startAngle, angle, theme::kEffect);

    const float face = radius - kArcThickness - 2.0f;
    g.setColour (slider.isMouseOverOrDragging() ? theme::kKnobTrack : theme::kKnobFace);
    g.fillEllipse (centre.x - face, centre.y - face, face * 2.0f, face * 2.0f);

    juce::Path pointer;
    pointer.addRectangle (-kPointerWidth * 0.5f, -face + 1.0f, kPointerWidth, kPointerLength);
    g.setColour (theme::kText);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));

    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (theme::kFocusRing);
        g.drawEllipse (centre.x - radius - 1.0f, centre.y - radius - 1.0f, radius * 2.0f + 2.0f, radius * 2.0f + 2.0f, 1.5f);
    }
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setFont (fonts_->regular (theme::kFontSmallPx));
    label->setMinimumHorizontalScale (0.8f);
    label->setBorderSize ({ 0, 0, 0, 0 });
    // The base class forces an opaque outline on rotary sliders; the Studio values have none.
    label->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return label;
}

} // namespace contort::ui
