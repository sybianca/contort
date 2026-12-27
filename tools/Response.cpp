// SPDX-License-Identifier: AGPL-3.0-only
#include "Splitter.h"
#include <complex>
#include <iostream>
#include <numbers>
#include <vector>

// Measure the actual impulse response, including the phase rotation at
// each crossover. Fixed host latency is excluded from all columns.
int main() {
    std::cout << "low_hz,high_hz,frequency_hz,low_db,mid_db,high_db,sum_db,phase_deg,bypass_midpoint_db\n";
    for (auto pair : {std::array{40.,400.}, std::array{200.,4000.},
                      std::array{2000.,4000.}, std::array{2000.,16000.},
                      std::array{40.,16000.}}) {
        contort::Splitter split;
        split.prepare(48000, pair[0], pair[1]);
        std::vector<contort::Bands> ir(12000);
        for (auto& sample : ir) sample=split.process({&sample==ir.data()?1.:0.,0.});
        for (int i=0; i<=300; ++i) {
            const double hz = 20*std::pow(10.,i*.01);
            const auto step = std::polar(1.,-2*std::numbers::pi*hz/48000);
            std::complex<double> phasor=1;
            std::array<std::complex<double>,3> y{};
            for (const auto& frame:ir) {
                for (int b=0;b<3;++b) y[b]+=frame[b][0]*phasor;
                phasor*=step;
            }
            const auto sum=y[0]+y[1]+y[2];
            auto db=[](auto value){return 20*std::log10(std::max(std::abs(value),1.e-16));};
            std::cout<<pair[0]<<','<<pair[1]<<','<<hz<<','<<db(y[0])<<','<<db(y[1])
                     <<','<<db(y[2])<<','<<db(sum)<<','<<std::arg(sum)*180/std::numbers::pi
                     <<','<<db((1.+sum)*.5)<<'\n';
            if (!std::isfinite(db(sum)) || std::abs(db(sum))>.05) return 1;
        }
    }
}
