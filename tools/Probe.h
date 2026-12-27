// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Mixer.h"
#include "Oversampler.h"
#include "Splitter.h"
#include "Transfer.h"
#include <numbers>

namespace contort {
inline Stereo stimulus(int n, int fs) {
    const double t = 2 * std::numbers::pi * n / fs;
    return {.16*std::sin(90*t)+.06*std::sin(901*t)+.02*std::sin(7001*t),
            .16*std::sin(90*t)+.06*std::sin(973*t)+.02*std::sin(7103*t)};
}

// Offline integration fixture, with fixed controls and static transfers.
struct Probe {
    Splitter splitter;
    Mixer mixer;
    std::array<std::array<Oversampler, 2>, 3> paths;
    std::array<Transfer,3> shapes{{{Type::Saturation,6,35},
                                  {Type::Overdrive,16,65},
                                  {Type::Fuzz,10,28}}};
    explicit Probe(int factor, int fs = 48000) : mixer(fs) {
        splitter.prepare(fs);
        for (auto& pair : paths)
            for (auto& os : pair) os.prepare(factor);
    }
    Stereo process(Stereo x) {
        const auto dry = splitter.process(x);
        Bands wet{};
        for (int band=0; band<3; ++band)
            for (int ch=0; ch<2; ++ch)
                wet[band][ch] = paths[band][ch].process(dry[band][ch], shapes[band]);
        return mixer.process(x, dry, wet);
    }
};
}
