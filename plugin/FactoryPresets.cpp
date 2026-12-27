// SPDX-License-Identifier: AGPL-3.0-only
#include "FactoryPresets.h"

namespace contort
{
namespace
{
void setBand (ParameterValues& v, std::size_t b, Type type, double drive, double character,
              double tone, double level, double mix)
{
    using params::BandField;
    v[params::bandIndex (b, BandField::type)] = static_cast<double> (type);
    v[params::bandIndex (b, BandField::drive)] = drive;
    v[params::bandIndex (b, BandField::character)] = character;
    v[params::bandIndex (b, BandField::tone)] = tone;
    v[params::bandIndex (b, BandField::level)] = level;
    v[params::bandIndex (b, BandField::mix)] = mix;
}

Preset underTheKick()
{
    Preset preset { "Under the Kick", params::defaults() };
    auto& v = preset.values;
    setBand (v, 0, Type::Saturation, 6.0, 35.0, 0.0, 0.0, 90.0);
    setBand (v, 1, Type::Overdrive, 16.0, 65.0, 0.0, 0.0, 80.0);
    setBand (v, 2, Type::Fuzz, 10.0, 28.0, 0.0, 0.0, 40.0);
    v[params::duckDepth] = 12.0;
    v[params::duckSource] = 1.0; // Sidechain
    v[params::duckTarget] = 0.0; // Low
    return preset;
}

Preset vocalPresence()
{
    Preset preset { "Vocal Presence", params::defaults() };
    auto& v = preset.values;
    setBand (v, 0, Type::Saturation, 3.0, 35.0, -5.0, 0.0, 65.0);
    setBand (v, 1, Type::Overdrive, 7.0, 42.0, 12.0, -1.0, 48.0);
    setBand (v, 2, Type::Saturation, 2.0, 28.0, 18.0, -1.0, 32.0);
    v[params::splitLow] = 180.0;
    v[params::splitHigh] = 5200.0;
    v[params::globalMix] = 72.0;
    v[params::output] = -7.4;
    return preset;
}

Preset drumPunch()
{
    Preset preset { "Drum Punch", params::defaults() };
    auto& v = preset.values;
    setBand (v, 0, Type::Distortion, 5.0, 32.0, -8.0, 0.0, 42.0);
    setBand (v, 1, Type::Overdrive, 9.0, 48.0, 5.0, 0.0, 50.0);
    setBand (v, 2, Type::Saturation, 5.0, 30.0, 8.0, 0.0, 35.0);
    v[params::splitLow] = 110.0;
    v[params::splitHigh] = 6200.0;
    v[params::globalMix] = 64.0;
    v[params::output] = -5.8;
    return preset;
}

Preset busGlue()
{
    Preset preset { "Bus Glue", params::defaults() };
    auto& v = preset.values;
    setBand (v, 0, Type::Saturation, 1.5, 28.0, 0.0, 0.0, 42.0);
    setBand (v, 1, Type::Saturation, 2.5, 36.0, 0.0, 0.0, 36.0);
    setBand (v, 2, Type::Saturation, 1.0, 24.0, 0.0, 0.0, 24.0);
    v[params::globalMix] = 58.0;
    v[params::output] = -0.4;
    return preset;
}

Preset mixPolish()
{
    Preset preset { "Mix Polish", params::defaults() };
    auto& v = preset.values;
    setBand (v, 0, Type::Saturation, 2.0, 30.0, -3.0, 0.0, 38.0);
    setBand (v, 1, Type::Overdrive, 4.0, 32.0, 4.0, 0.0, 32.0);
    setBand (v, 2, Type::Saturation, 2.0, 24.0, 10.0, 0.0, 22.0);
    v[params::globalMix] = 48.0;
    v[params::output] = -0.9;
    return preset;
}
} // namespace

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets {
        Preset { "Init", params::defaults() }, underTheKick(), vocalPresence(), drumPunch(), busGlue(), mixPolish()
    };
    return presets;
}

} // namespace contort
