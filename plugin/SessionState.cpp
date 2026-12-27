// SPDX-License-Identifier: AGPL-3.0-only
// {"product", "schema", "kind": "session", "active": "a"|"b", "bypass": bool,
//  "slots": {"a": {id: value}, "b": {...}}, "links": [bool, bool, bool], "mixLocked": bool,
//  "presets": {"a": {"name": "...", "values": {...}}, "b": {}},
//  "view": {"selectedBand": 0, "spectrum": true, "scalePercent": 0},
//  "autoGainDb": [low, mid, high]}
// An absent property is its default; a property of the wrong type rejects the whole document.
#include "SessionState.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace contort::session
{
namespace
{
constexpr const char* kKind = "session";
constexpr std::array<const char*, 2> kSlotIds { "a", "b" };
constexpr int kMinScale = 75, kMaxScale = 200;

// The global Bypass is common to both slots and written beside them.
bool inSlot (std::size_t i) { return i != params::bypass; }

struct Session
{
    CompareSlots::State compare;
    PresetSession::State presets;
    std::array<bool, params::kBands> links {};
    int selectedBand = 0;
    bool spectrum = true;
    int scalePercent = 0;
    std::array<float, params::kBands> autoGainDb {};
};

// The readers leave `out` alone when the property is absent and say false when it has the wrong type.
bool readBool (const juce::var& object, const char* name, bool& out)
{
    if (! object.getDynamicObject()->hasProperty (name))
        return true;
    const auto value = object[name];
    if (! value.isBool())
        return false;
    out = static_cast<bool> (value);
    return true;
}

bool readInt (const juce::var& object, const char* name, int& out)
{
    if (! object.getDynamicObject()->hasProperty (name))
        return true;
    const auto value = object[name];
    if (! (value.isInt() || value.isInt64() || value.isDouble()) || ! std::isfinite (static_cast<double> (value)))
        return false;
    out = static_cast<int> (std::clamp (static_cast<double> (value), -1.0e6, 1.0e6));
    return true;
}

bool readObject (const juce::var& object, const char* name, juce::var& out)
{
    if (! object.getDynamicObject()->hasProperty (name))
        return true;
    out = object[name];
    return out.getDynamicObject() != nullptr;
}

std::optional<PresetSession::Choice> readChoice (const juce::var& object)
{
    PresetSession::Choice choice;
    if (object.getDynamicObject()->hasProperty ("name"))
    {
        const auto name = object["name"];
        if (! name.isString() || ! presetfile::isValidName (name.toString()))
            return std::nullopt;
        choice.name = presetfile::cleanName (name.toString());
    }
    if (object.getDynamicObject()->hasProperty ("values"))
    {
        const auto values = json::readValues (object["values"], inSlot);
        if (! values)
            return std::nullopt;
        choice.loaded = *values;
    }
    return choice;
}

std::optional<Session> read (const juce::String& text)
{
    const auto document = json::parse (text, kMaxBytes, kKind);
    if (! document)
        return std::nullopt;

    Session session;
    juce::var slots (new juce::DynamicObject()), presets (new juce::DynamicObject()), view (new juce::DynamicObject());
    bool bypass = false;
    if (! readObject (*document, "slots", slots) || ! readObject (*document, "presets", presets)
        || ! readObject (*document, "view", view) || ! readBool (*document, "bypass", bypass)
        || ! readBool (*document, "mixLocked", session.presets.mixLocked)
        || ! readInt (view, "selectedBand", session.selectedBand) || ! readBool (view, "spectrum", session.spectrum)
        || ! readInt (view, "scalePercent", session.scalePercent))
        return std::nullopt;

    if (document->getDynamicObject()->hasProperty ("active"))
    {
        const auto active = (*document)["active"];
        if (! active.isString() || (active.toString() != kSlotIds[0] && active.toString() != kSlotIds[1]))
            return std::nullopt;
        if (active.toString() == kSlotIds[1])
            session.compare.active = CompareSlots::Slot::b;
    }

    for (std::size_t s = 0; s < kSlotIds.size(); ++s)
    {
        if (slots.getDynamicObject()->hasProperty (kSlotIds[s]))
        {
            session.compare.slots[s] = json::readValues (slots[kSlotIds[s]], inSlot);
            if (! session.compare.slots[s])
                return std::nullopt;
        }
        if (presets.getDynamicObject()->hasProperty (kSlotIds[s]))
        {
            const auto choice = presets[kSlotIds[s]];
            if (choice.getDynamicObject() == nullptr)
                return std::nullopt;
            session.presets.slots[s] = readChoice (choice);
            if (! session.presets.slots[s])
                return std::nullopt;
        }
    }

    auto& live = session.compare.slots[static_cast<std::size_t> (session.compare.active)];
    if (! live)
        live = params::defaults();
    (*live)[params::bypass] = bypass ? 1.0 : 0.0;

    if (document->getDynamicObject()->hasProperty ("links"))
    {
        const auto links = (*document)["links"];
        const auto* array = links.getArray();
        if (array == nullptr || array->size() > static_cast<int> (params::kBands))
            return std::nullopt;
        for (int i = 0; i < array->size(); ++i)
        {
            if (! array->getReference (i).isBool())
                return std::nullopt;
            session.links[static_cast<std::size_t> (i)] = static_cast<bool> (array->getReference (i));
        }
    }
    if (document->getDynamicObject()->hasProperty ("autoGainDb"))
    {
        const auto gains = (*document)["autoGainDb"];
        const auto* array = gains.getArray();
        if (array == nullptr || array->size() > static_cast<int> (params::kBands))
            return std::nullopt;
        for (int i = 0; i < array->size(); ++i)
        {
            const auto& value = array->getReference (i);
            if (! (value.isInt() || value.isInt64() || value.isDouble()) || ! std::isfinite (static_cast<double> (value)))
                return std::nullopt;
            session.autoGainDb[static_cast<std::size_t> (i)] =
                static_cast<float> (std::clamp (static_cast<double> (value), -12.0, 12.0));
        }
    }
    return session;
}
} // namespace

juce::String save (const SessionParts& parts)
{
    const auto compare = parts.compare.state();
    const auto presets = parts.presets.state();
    const auto active = static_cast<std::size_t> (compare.active);

    juce::DynamicObject::Ptr slots = new juce::DynamicObject(), choices = new juce::DynamicObject(),
                             view = new juce::DynamicObject();
    for (std::size_t s = 0; s < kSlotIds.size(); ++s)
    {
        if (compare.slots[s])
            slots->setProperty (kSlotIds[s], json::writeValues (*compare.slots[s], inSlot));
        if (presets.slots[s])
        {
            juce::DynamicObject::Ptr choice = new juce::DynamicObject();
            if (presets.slots[s]->name.isNotEmpty())
            {
                choice->setProperty ("name", presets.slots[s]->name);
                choice->setProperty ("values", json::writeValues (presets.slots[s]->loaded, inSlot));
            }
            choices->setProperty (kSlotIds[s], juce::var (choice.get()));
        }
    }

    view->setProperty ("selectedBand", parts.view.selectedBand.load());
    view->setProperty ("spectrum", parts.view.spectrum.load());
    view->setProperty ("scalePercent", parts.view.scalePercent.load());

    juce::Array<juce::var> links;
    for (std::size_t band = 0; band < params::kBands; ++band)
        links.add (parts.parameters.isLinked (band));

    juce::Array<juce::var> gains;
    for (const auto& gain : parts.autoGain.current)
        gains.add (static_cast<double> (gain.load()));

    const auto document = json::makeDocument (kKind);
    document->setProperty ("autoGainDb", gains);
    document->setProperty ("active", kSlotIds[active]);
    document->setProperty ("bypass", compare.slots[active].value_or (params::defaults())[params::bypass] >= 0.5);
    document->setProperty ("slots", juce::var (slots.get()));
    document->setProperty ("links", links);
    document->setProperty ("mixLocked", presets.mixLocked);
    document->setProperty ("presets", juce::var (choices.get()));
    document->setProperty ("view", juce::var (view.get()));
    return json::toText (juce::var (document.get()));
}

bool load (const SessionParts& parts, const juce::String& text)
{
    const auto session = read (text); // everything is checked before anything changes
    if (! session)
        return false;

    for (std::size_t band = 0; band < params::kBands; ++band)
        parts.parameters.setLinked (band, session->links[band]);
    parts.view.selectedBand.store (std::clamp (session->selectedBand, 0, static_cast<int> (params::kBands) - 1));
    parts.view.spectrum.store (session->spectrum);
    parts.view.scalePercent.store (session->scalePercent <= 0 ? 0 : std::clamp (session->scalePercent, kMinScale, kMaxScale));
    parts.presets.restore (session->presets, session->compare.active == CompareSlots::Slot::b ? 1 : 0);
    const auto generation = parts.presets.generation();
    parts.compare.restore (session->compare); // last: it writes the parameters
    if (parts.presets.generation() != generation)
        return true; // a reentrant, newer session owns the remaining state
    for (std::size_t band = 0; band < params::kBands; ++band)
    {
        parts.autoGain.restored[band].store (session->autoGainDb[band]);
        parts.autoGain.current[band].store (session->autoGainDb[band]);
    }
    parts.autoGain.pending.store (true);
    return true;
}

} // namespace contort::session
