// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>

namespace contort {
enum class Type { Saturation, Overdrive, Distortion, Fuzz };

// Static kernel shared by the graph and offline probes. The caller supplies
// the instantaneous filter contribution and the linked stereo gate.
struct Transfer {
    Type type;
    double drive, character, bias, offset, exponent;

    Transfer(Type mode, double driveDb, double characterPercent) noexcept
        : type(mode),
          drive(std::pow(10.0, std::clamp(driveDb, -36.0, 60.0) / 20.0)),
          character(std::clamp(characterPercent * .01, 0.0, 1.0)),
          bias(character * (type == Type::Fuzz ? 1.2 : .45)),
          offset(std::tanh(bias)), exponent(2.0 + 30.0 * character) {}

    double operator()(double input, double bandPass = 0, double gate = 1) const noexcept {
        if (!std::isfinite(input)) return 0;
        const double x = std::clamp(input * drive, -64.0, 64.0);
        switch (type) {
            case Type::Saturation: return std::tanh(x + bias) - offset;
            case Type::Overdrive: {
                const double z = x + 1.5 * character * bandPass;
                return std::lerp(std::atan(2 * z) / std::atan(2.0), std::tanh(3 * z), character);
            }
            case Type::Distortion: {
                // Exact soft knee at the lower end of Character. Avoid two
                // general powers per channel on the oversampled path.
                if (exponent == 2.) return x / std::sqrt(1. + x*x);
                const double a = std::abs(x);
                const double u = a > 1 ? 1 / a : a;
                return std::clamp(x, -1.0, 1.0) / std::pow(1 + std::pow(u, exponent), 1 / exponent);
            }
            case Type::Fuzz: {
                if (gate == 0.) return 0.;
                const double u=12*x+bias;
                // tanh(20) differs from 1 by less than half a double ULP.
                const double clipped=std::abs(u)>=20 ? std::copysign(1.,u) : std::tanh(u);
                return gate*(clipped-offset);
            }
        }
        return 0;
    }
};
}
