// SPDX-License-Identifier: AGPL-3.0-only
// One preset, its file format, and the JSON rules it shares with the session (docs/SPEC.md): product
// "org.confine.contort", a schema number and a kind; physical values keyed by parameter id. An unknown id
// is ignored, a missing one is the default, a value out of range is clamped, a value of a known id that
// is not a finite number makes the whole document invalid.
#pragma once

#include "ParameterSet.h"

#include <optional>

#include <juce_core/juce_core.h>

namespace contort
{

struct Preset
{
    juce::String name;
    ParameterValues values = params::defaults();
};

namespace json
{
inline constexpr const char* kProduct = "org.confine.contort";
inline constexpr int kSchema = 1;
inline constexpr int kMaxDepth = 8; // bounds the recursion of the parser

using Holds = bool (*) (std::size_t); // which parameters a map holds

// The document, if it is at most `maxBytes` of strict JSON, nested no deeper than kMaxDepth, and is an
// object of this product, this schema and `kind`.
std::optional<juce::var> parse (const juce::String& text, int maxBytes, const juce::String& kind);
// An object with the three header properties.
juce::DynamicObject::Ptr makeDocument (const juce::String& kind);
juce::String toText (const juce::var&);

juce::var writeValues (const ParameterValues&, Holds);
// Nullopt if `object` is not an object or holds an invalid value. What is not held stays the default.
std::optional<ParameterValues> readValues (const juce::var& object, Holds);
} // namespace json

namespace presetfile
{
inline constexpr const char* kExtension = ".contort";
inline constexpr const char* kKind = "preset";
inline constexpr int kMaxFileBytes = 64 * 1024;
inline constexpr int kMaxNameLength = 64;

// Everything but the global Bypass and the three Solo.
bool holds (std::size_t index);

// Spaces at the ends and control characters removed: what a preset may be called, length aside.
juce::String cleanName (const juce::String&);
// Not empty, not too long, and nothing cleanName would remove except outer spaces.
bool isValidName (const juce::String& written);

juce::String toText (const Preset&);

// Nullopt for anything that is not a preset of this product and a known schema.
std::optional<Preset> fromText (const juce::String&);
std::optional<Preset> fromFile (const juce::File&);
} // namespace presetfile

} // namespace contort
