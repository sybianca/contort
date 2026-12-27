// SPDX-License-Identifier: AGPL-3.0-only
// Explicit C09 listening renders only. Run tools/factory.py to prepare the inputs.
#include "PluginProcessor.h"
#include "../../tools/Wav.h"
#include <catch_amalgamated.hpp>
#include <cstdlib>

TEST_CASE ("render the factory listening pairs", "[.factory-render]")
{
    const auto* root = std::getenv ("CONTORT_FACTORY_DIR");
    REQUIRE (root != nullptr);
    const auto folder = juce::File (juce::String::fromUTF8 (root));
    int index = 2;
    for (const auto* name : { "voice", "drums", "bus", "mix" })
    {
        const auto base = folder.getChildFile (name);
        const auto input = wav::read (base.getChildFile ("input.wav").getFullPathName().toRawUTF8());
        ContortProcessor processor (folder.getChildFile ("presets"));
        processor.getPresets().load (index++);
        processor.prepareToPlay (wav::rate, 128);
        const auto delay = static_cast<std::size_t> (processor.getLatencySamples());
        REQUIRE (delay == 84);
        wav::Audio output (input.size());
        juce::AudioBuffer<float> audio (2, 128);
        juce::MidiBuffer midi;
        for (std::size_t start = 0; start < input.size() + delay; start += 128)
        {
            audio.clear();
            for (int i = 0; i < 128; ++i)
            {
                const auto n = start + static_cast<std::size_t> (i);
                if (n < input.size())
                    for (int c = 0; c < 2; ++c)
                        audio.setSample (c, i, static_cast<float> (input[n][static_cast<std::size_t> (c)]));
            }
            processor.processBlock (audio, midi);
            for (int i = 0; i < 128; ++i)
            {
                const auto n = start + static_cast<std::size_t> (i);
                if (n >= delay && n - delay < output.size())
                    output[n - delay] = { audio.getSample (0, i), audio.getSample (1, i) };
            }
        }
        wav::write (base.getChildFile ("preset.wav").getFullPathName().toRawUTF8(), output);
    }
}
