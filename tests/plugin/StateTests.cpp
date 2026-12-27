// SPDX-License-Identifier: AGPL-3.0-only
// Presets, A/B, Undo and session of the plug-in (docs/SPEC.md, R8). JUCE is initialised by Main.cpp.
#include "CompareSlots.h"
#include "FactoryPresets.h"
#include "Parameters.h"
#include "PresetStore.h"
#include "SessionState.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <string>

using namespace contort;
using params::BandField;

namespace
{
class StateHost final : public juce::AudioProcessor
{
public:
    StateHost() : state (*this, nullptr, "STATE", createParameterLayout()) {}
    const juce::String getName() const override { return "StateHost"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using juce::AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    juce::AudioProcessorValueTreeState state;
};

struct TempDir
{
    juce::File dir = juce::File::createTempFile ("contort-state");
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};

struct Rig
{
    TempDir temp;
    StateHost host;
    ParameterSet parameters { host.state };
    CompareSlots compare { parameters };
    PresetStore store { temp.dir };
    PresetSession presets { store, parameters };
    ViewState view;

    Rig()
    {
        compare.onSwitched = [this] (int slot) { presets.showSlot (slot); };
    }
    AutoGainMemory autoGain;
    SessionParts parts() { return { parameters, compare, presets, view, autoGain }; }
    // As host automation would: no gesture.
    void automate (std::size_t i, double value)
    {
        auto& p = parameters.parameter (i);
        p.setValueNotifyingHost (p.convertTo0to1 (static_cast<float> (value)));
    }
    double norm (std::size_t i) const { return params::toNormalised (params::kAll[i], parameters.get (i)); }
};

// A value of each parameter away from its default, different for each seed.
ParameterValues scrambled (int seed)
{
    ParameterValues v {};
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto u = std::fmod (0.137 + 0.618 * static_cast<double> (static_cast<int> (i) * 7 + seed), 1.0);
        v[i] = params::fromNormalised (params::kAll[i], u);
    }
    return v;
}

void automateAll (Rig& rig, const ParameterValues& v)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        rig.automate (i, v[i]);
}

void requireSame (const Rig& rig, const ParameterValues& expected)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        INFO (std::string (params::kAll[i].id));
        if (params::kAll[i].kind == params::Kind::Float)
            REQUIRE (std::abs (rig.norm (i) - params::toNormalised (params::kAll[i], expected[i])) <= 1.0e-6);
        else
            REQUIRE (std::round (rig.parameters.get (i)) == std::round (expected[i]));
    }
}

const std::size_t lowDrive = params::bandIndex (0, BandField::drive);
const std::size_t midDrive = params::bandIndex (1, BandField::drive);
const std::size_t highDrive = params::bandIndex (2, BandField::drive);
const std::size_t lowSolo = params::bandIndex (0, BandField::solo);

juce::String sessionWith (const juce::String& rest)
{
    return "{\"product\":\"org.confine.contort\",\"schema\":1,\"kind\":\"session\"" + rest + "}";
}
} // namespace

TEST_CASE ("factory presets", "[state]")
{
    const auto& list = factoryPresets();
    REQUIRE (list.size() == 10);
    const juce::String expectedNames[] { "Init", "Under the Kick", "Vocal Presence", "Drum Punch", "Bus Glue", "Mix Polish",
                                        "Sub Growl", "Room Crush", "Pocket Radio", "Velvet Fuzz" };
    for (std::size_t i = 0; i < list.size(); ++i)
        REQUIRE (list[i].name == expectedNames[i]);
    REQUIRE (list[0].values == params::defaults());
    const auto& v = list[1].values;
    REQUIRE (v[params::duckDepth] == 12);
    REQUIRE (v[params::duckSource] == 1);
    REQUIRE (v[params::duckTarget] == 0);
    const double expected[3][4] { { 0, 6, 35, 90 }, { 1, 16, 65, 80 }, { 3, 10, 28, 40 } };
    for (std::size_t b = 0; b < 3; ++b)
    {
        REQUIRE (v[params::bandIndex (b, BandField::type)] == expected[b][0]);
        REQUIRE (v[params::bandIndex (b, BandField::drive)] == expected[b][1]);
        REQUIRE (v[params::bandIndex (b, BandField::character)] == expected[b][2]);
        REQUIRE (v[params::bandIndex (b, BandField::mix)] == expected[b][3]);
    }
    for (const auto& preset : list)
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            INFO (preset.name.toStdString() + ": " + std::string (params::kAll[i].id));
            REQUIRE (std::isfinite (preset.values[i]));
            REQUIRE (params::sanitise (params::kAll[i], preset.values[i]) == preset.values[i]);
        }
}

TEST_CASE ("all factory presets recall independently in registry order", "[state][presets]")
{
    Rig rig;
    const auto& factory = factoryPresets();
    for (std::size_t band = 0; band < params::kBands; ++band)
        rig.parameters.setLinked (band, true);

    for (std::size_t index = 0; index < factory.size(); ++index)
    {
        CAPTURE (index, factory[index].name.toStdString());
        automateAll (rig, scrambled (static_cast<int> (30 + index)));
        const double bypass = static_cast<double> (index % 2);
        rig.automate (params::bypass, bypass);
        rig.presets.setMixLocked (false);
        rig.presets.load (static_cast<int> (index));

        auto expected = factory[index].values;
        expected[params::bypass] = bypass;
        for (std::size_t band = 0; band < params::kBands; ++band)
            expected[params::bandIndex (band, BandField::solo)] = 0.0;
        requireSame (rig, expected);
        REQUIRE (rig.presets.currentName() == factory[index].name);
        REQUIRE_FALSE (rig.presets.isModified());

        Rig restored;
        REQUIRE (session::load (restored.parts(), session::save (rig.parts())));
        REQUIRE (restored.presets.currentName() == factory[index].name);
        requireSame (restored, expected);
    }
}

TEST_CASE ("preset round trip of every parameter", "[state]")
{
    Rig rig;
    for (int seed = 0; seed < 100; ++seed)
    {
        const Preset preset { juce::String::fromUTF8 ("Caf\xc3\xa9 \"x\" \\ \xf0\x9f\x94\x8a ") + juce::String (seed), scrambled (seed) };
        const auto read = presetfile::fromText (presetfile::toText (preset));
        REQUIRE (read);
        REQUIRE (read->name == preset.name);
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            INFO (std::string (params::kAll[i].id));
            const auto want = presetfile::holds (i) ? preset.values[i] : params::kAll[i].def;
            REQUIRE (std::abs (params::toNormalised (params::kAll[i], read->values[i])
                               - params::toNormalised (params::kAll[i], want)) <= 1.0e-6);
        }
    }

    automateAll (rig, scrambled (3));
    const auto saved = rig.parameters.read();
    REQUIRE (rig.store.saveUser ("All", saved, false) == PresetStore::Error::none);
    automateAll (rig, scrambled (4));
    rig.automate (params::bypass, 1);
    rig.presets.load (rig.store.indexOfName ("All"));
    auto expected = saved;
    expected[params::bypass] = 1; // untouched
    for (std::size_t b = 0; b < 3; ++b)
        expected[params::bandIndex (b, BandField::solo)] = 0;
    requireSame (rig, expected);
    REQUIRE (rig.presets.currentName() == "All");
    REQUIRE_FALSE (rig.presets.isModified());
    rig.automate (lowSolo, 1);
    rig.automate (params::bypass, 0);
    REQUIRE_FALSE (rig.presets.isModified());
    rig.automate (lowDrive, rig.parameters.get (lowDrive) > 0 ? -3 : 3);
    REQUIRE (rig.presets.isModified());
}

TEST_CASE ("recall leaves Link unpropagated, keeps a locked Mix and is one undo step", "[state]")
{
    Rig rig;
    for (std::size_t b = 0; b < 3; ++b)
        rig.parameters.setLinked (b, true);
    rig.automate (params::globalMix, 33);
    rig.automate (lowSolo, 1);
    rig.presets.setMixLocked (true);
    const auto before = rig.parameters.read();

    rig.presets.load (1); // Under the Kick
    REQUIRE (rig.parameters.get (params::globalMix) == Catch::Approx (33));
    const auto& kick = factoryPresets()[1].values;
    REQUIRE (rig.parameters.get (lowDrive) == Catch::Approx (kick[lowDrive]));
    REQUIRE (rig.parameters.get (midDrive) == Catch::Approx (kick[midDrive]));
    REQUIRE (rig.parameters.get (highDrive) == Catch::Approx (kick[highDrive]));
    REQUIRE (rig.parameters.get (lowSolo) == 0);
    REQUIRE_FALSE (rig.presets.isModified());

    rig.compare.undo();
    requireSame (rig, before);
    REQUIRE_FALSE (rig.compare.canUndo());

    // The lock never applies to A/B.
    rig.compare.select (CompareSlots::Slot::b);
    rig.automate (params::globalMix, 80);
    rig.compare.select (CompareSlots::Slot::a);
    REQUIRE (rig.parameters.get (params::globalMix) == Catch::Approx (33));

    rig.presets.setMixLocked (false);
    rig.presets.load (0);
    REQUIRE (rig.parameters.get (params::globalMix) == Catch::Approx (100));
}

TEST_CASE ("A/B: B copies A on first visit, histories are independent, bypass is common", "[state]")
{
    Rig rig;
    rig.presets.load (1);
    rig.parameters.write (lowDrive, 20);
    const auto a = rig.parameters.read();
    rig.compare.select (CompareSlots::Slot::b);
    requireSame (rig, a);
    REQUIRE (rig.presets.currentName() == "Under the Kick");
    REQUIRE_FALSE (rig.compare.canUndo());

    rig.parameters.write (midDrive, -6);
    rig.presets.load (0);
    rig.compare.undo(); // the preset
    rig.compare.undo(); // the drive
    requireSame (rig, a);
    rig.compare.redo();
    REQUIRE (rig.parameters.get (midDrive) == Catch::Approx (-6));

    rig.parameters.write (params::bypass, 1);
    rig.compare.select (CompareSlots::Slot::a);
    REQUIRE (rig.parameters.get (params::bypass) == 1);
    REQUIRE (rig.parameters.get (midDrive) == Catch::Approx (factoryPresets()[1].values[midDrive]));
    REQUIRE (rig.compare.canUndo());
    rig.compare.undo();
    REQUIRE (rig.parameters.get (lowDrive) == Catch::Approx (factoryPresets()[1].values[lowDrive]));
    REQUIRE (rig.parameters.get (params::bypass) == 1);
    rig.compare.select (CompareSlots::Slot::b);
    REQUIRE (rig.parameters.get (midDrive) == Catch::Approx (-6));
    REQUIRE (rig.compare.canRedo());
}

TEST_CASE ("R8: a linked gesture is bounded and is one undo step", "[state]")
{
    Rig rig;
    rig.automate (lowDrive, 10);
    rig.automate (midDrive, 34);
    rig.automate (highDrive, 0);
    for (std::size_t b = 0; b < 3; ++b)
        rig.parameters.setLinked (b, true);

    rig.parameters.beginGesture (lowDrive);
    rig.parameters.set (lowDrive, 13);
    rig.parameters.set (lowDrive, 16);
    rig.parameters.endGesture (lowDrive);
    REQUIRE (rig.parameters.get (lowDrive) == Catch::Approx (12));
    REQUIRE (rig.parameters.get (midDrive) == Catch::Approx (36));
    REQUIRE (rig.parameters.get (highDrive) == Catch::Approx (2));

    rig.compare.undo();
    REQUIRE (rig.parameters.get (lowDrive) == Catch::Approx (10));
    REQUIRE (rig.parameters.get (midDrive) == Catch::Approx (34));
    REQUIRE (rig.parameters.get (highDrive) == Catch::Approx (0).margin (1e-5));
    REQUIRE_FALSE (rig.compare.canUndo());
    rig.compare.redo();
    REQUIRE (rig.parameters.get (midDrive) == Catch::Approx (36));
}

TEST_CASE ("a local crossover gesture stays one octave apart", "[state]")
{
    Rig rig;
    rig.automate (params::splitHigh, 1000);
    rig.parameters.write (params::splitLow, 1800);
    REQUIRE (rig.parameters.get (params::splitLow) == Catch::Approx (500));
    rig.parameters.write (params::splitHigh, 400);
    REQUIRE (rig.parameters.get (params::splitHigh) == Catch::Approx (1000));
    rig.compare.undo(); // the only step that changed something
    REQUIRE (rig.parameters.get (params::splitLow) == Catch::Approx (200));
    // Automation and recall may cross: the engine resolves it.
    auto crossed = params::defaults();
    crossed[params::splitLow] = 2000;
    crossed[params::splitHigh] = 400;
    REQUIRE (rig.store.saveUser ("Crossed", crossed, false) == PresetStore::Error::none);
    rig.presets.load (rig.store.indexOfName ("Crossed"));
    requireSame (rig, crossed);
}

TEST_CASE ("session round trip", "[state]")
{
    Rig rig;
    rig.presets.load (1);
    automateAll (rig, scrambled (1));
    rig.compare.select (CompareSlots::Slot::b);
    rig.presets.load (0);
    automateAll (rig, scrambled (2));
    rig.automate (params::bypass, 1);
    rig.presets.setMixLocked (true);
    rig.parameters.setLinked (0, true);
    rig.parameters.setLinked (2, true);
    rig.view.selectedBand = 2;
    rig.view.spectrum = false;
    rig.view.scalePercent = 150;
    const auto bValues = rig.parameters.read();
    const auto text = session::save (rig.parts());

    Rig other;
    other.parameters.write (lowDrive, 5); // a history that the load must drop
    REQUIRE (session::load (other.parts(), text));
    requireSame (other, bValues);
    REQUIRE (other.compare.active() == CompareSlots::Slot::b);
    REQUIRE_FALSE (other.compare.canUndo());
    REQUIRE_FALSE (other.compare.pending());
    REQUIRE (other.presets.isMixLocked());
    REQUIRE (other.presets.currentName() == "Init");
    REQUIRE (other.presets.isModified());
    REQUIRE (other.parameters.isLinked (0));
    REQUIRE_FALSE (other.parameters.isLinked (1));
    REQUIRE (other.parameters.isLinked (2));
    REQUIRE (other.view.selectedBand == 2);
    REQUIRE_FALSE (other.view.spectrum);
    REQUIRE (other.view.scalePercent == 150);

    other.compare.select (CompareSlots::Slot::a);
    auto a = scrambled (1);
    a[params::bypass] = 1; // common
    requireSame (other, a);
    REQUIRE (other.presets.currentName() == "Under the Kick");

    // B never visited: absent from the session, then a copy of A.
    Rig fresh;
    fresh.presets.load (1);
    Rig third;
    third.compare.select (CompareSlots::Slot::b);
    REQUIRE (session::load (third.parts(), session::save (fresh.parts())));
    third.compare.select (CompareSlots::Slot::b);
    REQUIRE (third.parameters.get (lowDrive) == Catch::Approx (factoryPresets()[1].values[lowDrive]));
    REQUIRE (third.presets.currentName() == "Under the Kick");
    REQUIRE_FALSE (third.presets.isModified());
}

TEST_CASE ("a minimal session means defaults; unknown ids ignored, ranges clamped", "[state]")
{
    Rig rig;
    automateAll (rig, scrambled (5));
    REQUIRE (session::load (rig.parts(), sessionWith ("")));
    requireSame (rig, params::defaults());

    REQUIRE (session::load (rig.parts(), sessionWith (",\"slots\":{\"a\":{\"low.drive\":1000,\"nope\":\"text\","
                                                      "\"low.type\":2.4}},\"view\":{\"selectedBand\":99}")));
    REQUIRE (rig.parameters.get (lowDrive) == Catch::Approx (36));
    REQUIRE (rig.parameters.get (params::bandIndex (0, BandField::type)) == 2);
    REQUIRE (rig.view.selectedBand == 2);
}

TEST_CASE ("rejected documents change nothing", "[state]")
{
    Rig rig;
    rig.presets.load (1);
    rig.compare.select (CompareSlots::Slot::b);
    rig.parameters.write (lowDrive, 11);
    rig.parameters.setLinked (1, true);
    rig.presets.setMixLocked (true);
    rig.view.scalePercent = 125;
    const auto good = session::save (rig.parts());
    const auto live = rig.parameters.read();

    const juce::String value = "\"low.drive\": 11.0";
    REQUIRE (good.contains (value));
    REQUIRE (good.contains ("\"mixLocked\": true"));
    REQUIRE (good.contains ("\"schema\": 1"));
    REQUIRE (good.contains ("\"active\": \"b\""));

    juce::StringArray bad {
        "", " ", "{}", "[]", "null", "not json", "<ConfinePreset version=\"1\"/>",
        "<CONFINE><PARAM id=\"mix\" value=\"1\"/></CONFINE>",
        good.replace ("org.confine.contort", "org.confine.confine"),
        good.replace ("\"schema\": 1", "\"schema\": 2"),
        good.replace ("\"session\"", "\"preset\""),
        good + "x", good + "{}",
        good.replace ("\"mixLocked\": true", "\"mixLocked\": 1"),
        good.replace ("\"active\": \"b\"", "\"active\": \"c\""),
        sessionWith (",\"slots\":3"),
        sessionWith (",\"links\":[1]"),
        sessionWith (",\"x\":'\"',\"y\":[[[[[[[[[[[[1]]]]]]]]]]]]"),
        sessionWith (",\"x\":" + juce::String::repeatedString ("[", 100000) + juce::String::repeatedString ("]", 100000)),
        juce::String::repeatedString ("{\"a\":", 40000),
        juce::String::repeatedString ("[", 200000),
        sessionWith (",\"x\":\"" + juce::String::repeatedString ("a", session::kMaxBytes) + "\""),
    };
    for (const auto* wrong : { "\"11\"", "NaN", "Infinity", "1e999", "-", "99999999999999999999999999", "true", "null", "[1]" })
        bad.add (good.replace (value, "\"low.drive\": " + juce::String (wrong)));
    const auto trimmed = good.trimEnd();
    for (int length = 0; length < trimmed.length(); length += 7)
        bad.add (trimmed.substring (0, length));
    bad.add (trimmed.dropLastCharacters (1));

    for (const auto& text : bad)
    {
        INFO (text.substring (0, 300).toStdString());
        REQUIRE_FALSE (session::load (rig.parts(), text));
        REQUIRE_FALSE (presetfile::fromText (text));
    }
    requireSame (rig, live);
    REQUIRE (session::save (rig.parts()) == good);
    REQUIRE (rig.compare.canUndo());
    REQUIRE (session::load (rig.parts(), good));
}

TEST_CASE ("random corruption of a session: a refusal changes nothing", "[state]")
{
    Rig rig;
    rig.presets.load (1);
    const auto good = session::save (rig.parts()).toStdString();
    const std::string alphabet = "{}[]\",:0123456789.-+eE truefalsn\\'ux";
    juce::Random random (42);
    for (int n = 0; n < 3000; ++n)
    {
        auto text = good;
        for (int k = 0; k <= n % 5; ++k)
        {
            const auto at = static_cast<std::size_t> (random.nextInt (static_cast<int> (text.size())));
            text[at] = alphabet[static_cast<std::size_t> (random.nextInt (static_cast<int> (alphabet.size())))];
        }
        if (! juce::CharPointer_UTF8::isValidString (text.data(), static_cast<int> (text.size())))
            continue;
        const auto before = session::save (rig.parts());
        if (! session::load (rig.parts(), juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()))))
            REQUIRE (session::save (rig.parts()) == before);
    }
}

TEST_CASE ("preset store: factory read-only, user files, refused files", "[state]")
{
    Rig rig;
    auto& store = rig.store;
    using Error = PresetStore::Error;
    const auto values = scrambled (7);
    REQUIRE (store.saveUser ("init", values, true) == Error::readOnly);
    REQUIRE (store.rename (0, "x") == Error::readOnly);
    REQUIRE (store.remove (1) == Error::readOnly);
    REQUIRE (store.saveUser ("   ", values, false) == Error::emptyName);
    REQUIRE (store.saveUser (juce::String::repeatedString ("a", 65), values, false) == Error::nameTooLong);
    REQUIRE (store.saveUser ("Mine/../..", values, false) == Error::none);
    REQUIRE (store.saveUser ("mine/../..", values, false) == Error::nameTaken);
    REQUIRE (store.saveUser ("Mine/../..", values, true) == Error::none);
    REQUIRE (rig.temp.dir.getNumberOfChildFiles (juce::File::findFiles) == 1); // no temporary left

    rig.temp.dir.getChildFile ("confine.contort").replaceWithText ("<ConfinePreset version=\"1\" name=\"x\"/>");
    rig.temp.dir.getChildFile ("big.contort").replaceWithText (juce::String::repeatedString (" ", 70000));
    const unsigned char invalid[] { '{', 0xff, 0xfe, '}' };
    rig.temp.dir.getChildFile ("bytes.contort").replaceWithData (invalid, sizeof (invalid));
    store.rescan();
    REQUIRE (store.size() == static_cast<int> (factoryPresets().size()) + 1);
    REQUIRE (store.unreadableCount() == 3);

    const auto index = store.indexOfName ("Mine/../..");
    rig.presets.load (index);
    REQUIRE (store.rename (index, "Other") == Error::none);
    rig.presets.renameCurrent ("Mine/../..", "Other");
    REQUIRE (rig.presets.currentIndex() == store.indexOfName ("Other"));
    rig.presets.next();
    REQUIRE (rig.presets.currentName() == "Init");
    rig.presets.previous();
    REQUIRE (rig.presets.currentName() == "Other");
    REQUIRE (store.remove (store.indexOfName ("Other")) == Error::none);
    rig.presets.forget ("Other");
    REQUIRE (rig.presets.currentIndex() == -1);

    for (int cycle = 0; cycle < 100; ++cycle)
        rig.presets.next();
    const auto expectedIndex = static_cast<std::size_t> (99) % factoryPresets().size();
    REQUIRE (rig.presets.currentName() == factoryPresets()[expectedIndex].name);
    REQUIRE_FALSE (rig.presets.isModified());
}
