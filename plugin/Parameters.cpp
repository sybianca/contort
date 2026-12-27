// SPDX-License-Identifier: AGPL-3.0-only
#include "Parameters.h"

#include <cmath>

namespace contort
{
namespace
{
// The pinned clap-juce-extensions reads the host's UTF-8 bytes as Latin-1. Undo that when the bytes
// form valid UTF-8, so that "×4" parses back (clap-validator param-conversions).
juce::String repairUtf8 (const juce::String& t)
{
    std::string bytes;
    bool anyHigh = false;
    for (auto c : t)
    {
        if (static_cast<juce::juce_wchar> (c) > 0xFF)
            return t;
        anyHigh = anyHigh || c >= 0x80;
        bytes.push_back (static_cast<char> (c));
    }
    if (anyHigh && juce::CharPointer_UTF8::isValidString (bytes.c_str(), static_cast<int> (bytes.size())))
        return juce::String::fromUTF8 (bytes.c_str(), static_cast<int> (bytes.size()));
    return t;
}
} // namespace

juce::String toJuce (std::string_view s) { return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size())); }

juce::String parameterText (const params::Info& info, double value)
{
    value = params::sanitise (info, value);
    if (info.kind == params::Kind::Toggle)
        return value >= 0.5 ? "On" : "Off";
    if (info.kind == params::Kind::Choice)
        return toJuce (params::choiceName (info.choices, static_cast<std::size_t> (value)));

    // No "-0.0". Zero decimals means "at most two, none when whole": JUCE reads 0 as full precision.
    const auto number = [] (double v, int decimals)
    {
        const int places = decimals > 0 ? decimals : 2;
        auto s = juce::String (std::abs (v) < 0.5 * std::pow (10.0, -places) ? 0.0 : v, places);
        if (decimals == 0)
            s = s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        return s;
    };
    switch (info.unit)
    {
        case params::Unit::Db:      return number (value, 1) + " dB";
        case params::Unit::Percent: return number (value, 0) + " %";
        case params::Unit::Hz:      return value < 1000.0 ? number (value, 0) + " Hz" : number (value / 1000.0, 2) + " kHz";
        case params::Unit::Ms:      return number (value, value < 10.0 ? 2 : value < 100.0 ? 1 : 0) + " ms";
        case params::Unit::None:    break;
    }
    return number (value, 2);
}

double parameterValue (const params::Info& info, const juce::String& text)
{
    const auto t = repairUtf8 (text).trim();
    if (info.kind == params::Kind::Toggle)
    {
        if (t.equalsIgnoreCase ("on") || t.equalsIgnoreCase ("yes") || t.equalsIgnoreCase ("true")) return 1.0;
        if (t.equalsIgnoreCase ("off") || t.equalsIgnoreCase ("no") || t.equalsIgnoreCase ("false")) return 0.0;
        return params::sanitise (info, t.containsOnly ("0123456789.") && t.isNotEmpty() ? t.getDoubleValue() : info.def);
    }
    if (info.kind == params::Kind::Choice)
    {
        for (std::size_t i = 0; i < params::choiceCount (info.choices); ++i)
        {
            const auto name = toJuce (params::choiceName (info.choices, i));
            if (t.equalsIgnoreCase (name)
                || (info.choices == params::Choices::Quality && t.equalsIgnoreCase ("x" + name.substring (1))))
                return static_cast<double> (i);
        }
        return info.def;
    }
    if (! t.containsAnyOf ("0123456789"))
        return info.def;
    double v = t.getDoubleValue(); // stops at the unit
    if (info.unit == params::Unit::Hz && t.containsIgnoreCase ("k"))
        v *= 1000.0;
    return params::sanitise (info, v);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& info : params::kAll) // entries of the constexpr table live for the whole program
    {
        const juce::ParameterID id { toJuce (info.id), 1 };
        const auto* p = &info;
        if (info.kind == params::Kind::Toggle)
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (
                id, toJuce (info.name), info.def >= 0.5,
                juce::AudioParameterBoolAttributes()
                    .withStringFromValueFunction ([p] (bool v, int) { return parameterText (*p, v ? 1.0 : 0.0); })
                    .withValueFromStringFunction ([p] (const juce::String& t) { return parameterValue (*p, t) >= 0.5; })));
        }
        else if (info.kind == params::Kind::Choice)
        {
            juce::StringArray names;
            for (std::size_t i = 0; i < params::choiceCount (info.choices); ++i)
                names.add (toJuce (params::choiceName (info.choices, i)));
            layout.add (std::make_unique<juce::AudioParameterChoice> (
                id, toJuce (info.name), names, static_cast<int> (info.def),
                juce::AudioParameterChoiceAttributes()
                    .withValueFromStringFunction ([p] (const juce::String& t)
                                                  { return static_cast<int> (parameterValue (*p, t)); })));
        }
        else
        {
            const auto min = static_cast<float> (info.min);
            const auto max = static_cast<float> (info.max);
            juce::NormalisableRange<float> range (
                min, max,
                [p] (float, float, float n) { return static_cast<float> (params::fromNormalised (*p, static_cast<double> (n))); },
                [p, min, max] (float, float, float v)
                {
                    // The range ends are stored as floats; snap them so that they map exactly to 0 and 1.
                    if (v <= min) return 0.0f;
                    if (v >= max) return 1.0f;
                    return static_cast<float> (params::toNormalised (*p, static_cast<double> (v)));
                });
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                id, toJuce (info.name), range, static_cast<float> (info.def),
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([p] (float v, int) { return parameterText (*p, static_cast<double> (v)); })
                    .withValueFromStringFunction ([p] (const juce::String& t)
                                                  { return static_cast<float> (parameterValue (*p, t)); })));
        }
    }
    return layout;
}
} // namespace contort
