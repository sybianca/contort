// SPDX-License-Identifier: AGPL-3.0-only
#include "FactoryPresets.h"

namespace contort
{
namespace
{
Preset underTheKick()
{
    using params::BandField;
    Preset preset { "Under the Kick", params::defaults() };
    auto& v = preset.values;
    const auto band = [&v] (std::size_t b, Type type, double drive, double character, double mix)
    {
        v[params::bandIndex (b, BandField::type)] = static_cast<double> (type);
        v[params::bandIndex (b, BandField::drive)] = drive;
        v[params::bandIndex (b, BandField::character)] = character;
        v[params::bandIndex (b, BandField::mix)] = mix;
    };
    band (0, static_cast<Type> (0), 6.0, 35.0, 90.0);  // Saturation
    band (1, static_cast<Type> (1), 16.0, 65.0, 80.0); // Overdrive
    band (2, static_cast<Type> (3), 10.0, 28.0, 40.0); // Fuzz
    v[params::duckDepth] = 12.0;
    v[params::duckSource] = 1.0; // Sidechain
    v[params::duckTarget] = 0.0; // Low
    return preset;
}
} // namespace

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets { Preset { "Init", params::defaults() }, underTheKick() };
    return presets;
}

} // namespace contort
