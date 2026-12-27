// SPDX-License-Identifier: AGPL-3.0-only
#include "PresetFile.h"

#include "Parameters.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace contort
{
namespace json
{
namespace
{
bool isDigit (char c) noexcept { return c >= '0' && c <= '9'; }

// true, false, null or a JSON number whose integer part fits the integer the parser accumulates.
bool isLiteral (std::string_view t) noexcept
{
    if (t == "true" || t == "false" || t == "null")
        return true;
    std::size_t i = 0;
    const auto digits = [&]
    {
        const auto first = i;
        while (i < t.size() && isDigit (t[i]))
            ++i;
        return i - first;
    };
    if (i < t.size() && t[i] == '-')
        ++i;
    const auto integer = digits();
    if (integer == 0 || integer > 18)
        return false;
    if (i < t.size() && t[i] == '.')
    {
        ++i;
        if (digits() == 0)
            return false;
    }
    if (i < t.size() && (t[i] == 'e' || t[i] == 'E'))
    {
        ++i;
        if (i < t.size() && (t[i] == '+' || t[i] == '-'))
            ++i;
        const auto exponent = digits();
        if (exponent == 0 || exponent > 4)
            return false;
    }
    return i == t.size();
}

// Checked before juce::JSON sees an untrusted text: it recurses, accepts single quotes, stops at the end
// of the first value and overflows on long integers. One object, balanced, nothing after it.
bool isSafeToParse (std::string_view text) noexcept
{
    char closers[kMaxDepth] {};
    int depth = 0;
    bool started = false;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            continue;
        if (depth == 0 && (started || c != '{'))
            return false;
        if (c == '{' || c == '[')
        {
            if (depth == kMaxDepth)
                return false;
            closers[depth++] = c == '{' ? '}' : ']';
            started = true;
        }
        else if (c == '}' || c == ']')
        {
            if (closers[--depth] != c)
                return false;
        }
        else if (c == '"')
        {
            for (++i; i < text.size() && text[i] != '"'; ++i)
                if (text[i] == '\\')
                    ++i;
            if (i >= text.size())
                return false;
        }
        else if (c != ',' && c != ':')
        {
            const auto first = i;
            while (i + 1 < text.size() && std::string_view (" \t\r\n,:{}[]\"").find (text[i + 1]) == std::string_view::npos)
                ++i;
            if (! isLiteral (text.substr (first, i + 1 - first)))
                return false;
        }
    }
    return started && depth == 0;
}
} // namespace

std::optional<juce::var> parse (const juce::String& text, int maxBytes, const juce::String& kind)
{
    const auto bytes = text.getNumBytesAsUTF8();
    if (bytes > static_cast<std::size_t> (maxBytes) || ! isSafeToParse ({ text.toRawUTF8(), bytes }))
        return std::nullopt;
    juce::var document;
    if (juce::JSON::parse (text, document).failed() || document.getDynamicObject() == nullptr)
        return std::nullopt;
    const auto product = document["product"], schema = document["schema"], written = document["kind"];
    if (! product.isString() || product.toString() != kProduct
        || ! schema.isInt() || static_cast<int> (schema) != kSchema
        || ! written.isString() || written.toString() != kind)
        return std::nullopt;
    return document;
}

juce::DynamicObject::Ptr makeDocument (const juce::String& kind)
{
    juce::DynamicObject::Ptr document = new juce::DynamicObject();
    document->setProperty ("product", kProduct);
    document->setProperty ("schema", kSchema);
    document->setProperty ("kind", kind);
    return document;
}

juce::String toText (const juce::var& document)
{
    return juce::JSON::toString (document, juce::JSON::FormatOptions().withEncoding (juce::JSON::Encoding::utf8));
}

juce::var writeValues (const ParameterValues& values, Holds holds)
{
    juce::DynamicObject::Ptr object = new juce::DynamicObject();
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (holds (i))
            object->setProperty (juce::Identifier (toJuce (params::kAll[i].id)), params::sanitise (params::kAll[i], values[i]));
    return juce::var (object.get());
}

std::optional<ParameterValues> readValues (const juce::var& object, Holds holds)
{
    const auto* map = object.getDynamicObject();
    if (map == nullptr)
        return std::nullopt;
    auto values = params::defaults();
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const juce::Identifier id (toJuce (params::kAll[i].id));
        if (! holds (i) || ! map->hasProperty (id))
            continue;
        const auto& value = map->getProperty (id);
        if (! (value.isInt() || value.isInt64() || value.isDouble()))
            return std::nullopt;
        const auto number = static_cast<double> (value);
        if (! std::isfinite (number))
            return std::nullopt;
        values[i] = params::sanitise (params::kAll[i], number);
    }
    return values;
}
} // namespace json

namespace presetfile
{
namespace
{
constexpr juce::juce_wchar kFirstPrintable = 0x20, kDelete = 0x7f;
} // namespace

bool holds (std::size_t i)
{
    const bool isSolo = i < params::splitLow && static_cast<params::BandField> (i % params::kBandFields) == params::BandField::solo;
    return i != params::bypass && ! isSolo;
}

juce::String cleanName (const juce::String& name)
{
    juce::String clean;
    for (auto c = name.getCharPointer(); ! c.isEmpty(); ++c)
        if (*c >= kFirstPrintable && *c != kDelete)
            clean += juce::String::charToString (*c);
    return clean.trim();
}

bool isValidName (const juce::String& written)
{
    const auto name = cleanName (written);
    return name.isNotEmpty() && name == written.trim() && name.length() <= kMaxNameLength;
}

juce::String toText (const Preset& preset)
{
    const auto document = json::makeDocument (kKind);
    document->setProperty ("name", preset.name);
    document->setProperty ("values", json::writeValues (preset.values, holds));
    return json::toText (juce::var (document.get()));
}

std::optional<Preset> fromText (const juce::String& text)
{
    const auto document = json::parse (text, kMaxFileBytes, kKind);
    if (! document)
        return std::nullopt;
    const auto name = (*document)["name"];
    const auto values = json::readValues ((*document)["values"], holds);
    if (! name.isString() || ! isValidName (name.toString()) || ! values)
        return std::nullopt;
    return Preset { cleanName (name.toString()), *values };
}

std::optional<Preset> fromFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return std::nullopt;
    const auto size = file.getSize(); // 0 for a pipe or a device: never opened
    if (size <= 0 || size > kMaxFileBytes)
        return std::nullopt;

    juce::FileInputStream input (file);
    if (! input.openedOk())
        return std::nullopt;
    juce::MemoryBlock bytes;
    input.readIntoMemoryBlock (bytes, kMaxFileBytes + 1); // the file may have grown since getSize()
    const auto* data = static_cast<const char*> (bytes.getData());
    const auto length = static_cast<int> (bytes.getSize());
    if (length > kMaxFileBytes || std::find (data, data + length, '\0') != data + length
        || ! juce::CharPointer_UTF8::isValidString (data, length))
        return std::nullopt;
    return fromText (juce::String::fromUTF8 (data, length));
}
} // namespace presetfile

} // namespace contort
