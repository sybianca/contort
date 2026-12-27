// SPDX-License-Identifier: AGPL-3.0-only
// Pure arithmetic of the two graphs: no JUCE, no state.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace contort::ui::graph
{

inline constexpr double kAxisLowHz = 20.0, kAxisHighHz = 20000.0;
inline constexpr float kSpectrumFloorDb = -96.0f;

// Position from 0 to 1 on the logarithmic 20 Hz to 20 kHz axis, and back.
inline double positionOfHz (double hz) noexcept
{
    return std::log (hz / kAxisLowHz) / std::log (kAxisHighHz / kAxisLowHz);
}

inline double hzAtPosition (double position) noexcept
{
    return kAxisLowHz * std::pow (kAxisHighHz / kAxisLowHz, position);
}

// The low cutoff the engine really uses when automation brings the two requests within an octave.
inline double effectiveLowHz (double low, double high) noexcept { return std::min (low, high * 0.5); }

// A keyboard step: exactly 1 Hz when fine, else a quarter tone rounded to a whole hertz.
inline double nudgedHz (double hz, int direction, bool fine) noexcept
{
    const double from = std::round (hz);
    if (fine)
        return from + direction;
    const double to = std::round (from * std::pow (2.0, direction / 24.0));
    return direction > 0 ? std::max (to, from + 1.0) : std::min (to, from - 1.0);
}

// Level of the part of a magnitude spectrum between two fractional bins: the strongest bin inside, or an
// interpolation where the display is finer than the transform.
inline float magnitudeBetween (const float* bins, std::size_t count, double first, double last) noexcept
{
    const double top = static_cast<double> (count - 1);
    first = std::clamp (first, 0.0, top);
    last = std::clamp (last, 0.0, top);
    if (last - first < 1.0)
    {
        const double centre = 0.5 * (first + last);
        const auto index = std::min (static_cast<std::size_t> (centre), count - 2);
        const auto t = static_cast<float> (centre - static_cast<double> (index));
        return bins[index] + t * (bins[index + 1] - bins[index]);
    }
    float strongest = 0.0f;
    const auto end = static_cast<std::size_t> (std::floor (last));
    for (auto i = static_cast<std::size_t> (std::ceil (first)); i <= end; ++i)
        strongest = std::max (strongest, bins[i]);
    return strongest;
}

} // namespace contort::ui::graph
