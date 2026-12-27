// SPDX-License-Identifier: AGPL-3.0-only
#include "ParameterSet.h"

#include "Parameters.h"

#include <algorithm>
#include <cmath>

namespace contort
{

ParameterSet::ParameterSet (juce::AudioProcessorValueTreeState& state)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto id = toJuce (params::kAll[i].id);
        parameters_[i] = state.getParameter (id);
        raw_[i] = state.getRawParameterValue (id);
        jassert (parameters_[i] != nullptr && raw_[i] != nullptr);
    }
}

double ParameterSet::get (std::size_t i) const noexcept { return static_cast<double> (raw_[i]->load()); }

ParameterValues ParameterSet::read() const noexcept
{
    ParameterValues values {};
    for (std::size_t i = 0; i < kNumParams; ++i)
        values[i] = get (i);
    return values;
}

ParameterValues ParameterSet::snapshotForSave() const noexcept
{
    const juce::ScopedLock lock (snapshotLock_);
    return snapshotDepth_ != 0 ? snapshot_ : read();
}

void ParameterSet::invalidateSaveSnapshot() noexcept
{
    const juce::ScopedLock lock (snapshotLock_);
    ++snapshotGeneration_;
    snapshotDepth_ = 0;
}

std::uint64_t ParameterSet::beginSnapshot()
{
    const juce::ScopedLock lock (snapshotLock_);
    if (snapshotDepth_++ == 0)
        snapshot_ = read();
    return snapshotGeneration_;
}

void ParameterSet::endSnapshot (std::uint64_t generation) noexcept
{
    const juce::ScopedLock lock (snapshotLock_);
    if (generation != snapshotGeneration_ || snapshotDepth_ == 0)
        return;
    --snapshotDepth_;
}

juce::RangedAudioParameter& ParameterSet::parameter (std::size_t i) const noexcept { return *parameters_[i]; }

void ParameterSet::store (std::size_t i, double value)
{
    auto& p = *parameters_[i];
    const auto normalised = p.convertTo0to1 (static_cast<float> (params::sanitise (params::kAll[i], value)));
    if (! juce::exactlyEqual (normalised, p.getValue()))
        p.setValueNotifyingHost (normalised);
}

void ParameterSet::openAction()
{
    if (openActions_++ == 0)
    {
        before_ = read();
        written_.fill (false);
        if (listener_ != nullptr)
            listener_->gestureBegan (before_);
    }
}

ParameterValues ParameterSet::actionResult() const noexcept
{
    // Only what this action wrote: values moved by host automation meanwhile stay out of the history.
    auto after = before_;
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (written_[i])
            after[i] = get (i);
    return after;
}

void ParameterSet::closeAction()
{
    jassert (openActions_ > 0);
    if (--openActions_ == 0 && listener_ != nullptr)
        listener_->gestureEnded (actionResult());
}

void ParameterSet::beginGesture (std::size_t i)
{
    auto& g = gestures_[i];
    jassert (! g.open);
    g = {};
    g.open = true;
    openAction();

    const bool grouped = params::isLinkable (i) && isLinked (i / params::kBandFields);
    for (std::size_t band = 0; band < params::kBands; ++band)
    {
        const std::size_t member = grouped ? band * params::kBandFields + i % params::kBandFields : i;
        g.member[band] = grouped ? isLinked (band) : band == 0;
        if (! g.member[band])
            continue;
        g.index[band] = member;
        g.start[band] = g.written[band] = get (member);
        if (member == i)
            g.leader = band;
        parameters_[member]->beginChangeGesture();
    }
}

void ParameterSet::set (std::size_t i, double value)
{
    auto& g = gestures_[i];
    jassert (g.open);
    if (! g.open || g.abandoned || ! std::isfinite (value))
        return;

    // A Link group ends when the host takes a member back. A lone control stays in the user's hand:
    // a host echoing or reasserting its value must not freeze the drag.
    if (std::count (g.member.begin(), g.member.end(), true) > 1)
        for (std::size_t band = 0; band < params::kBands; ++band)
            if (g.member[band] && ! juce::exactlyEqual (get (g.index[band]), g.written[band]))
            {
                g.abandoned = true;
                return;
            }

    const auto& info = params::kAll[i];
    value = params::sanitise (info, value);

    // Local edits keep the two cutoffs one octave apart; host automation is left to the engine.
    if (i == params::splitLow)
        value = std::max (info.min, std::min (value, get (params::splitHigh) * 0.5));
    else if (i == params::splitHigh)
        value = std::max (value, std::min (get (params::splitLow), get (params::splitHigh) * 0.5) * 2.0);

    double delta = value - g.start[g.leader];
    double lowest = info.min - g.start[g.leader], highest = info.max - g.start[g.leader];
    for (std::size_t band = 0; band < params::kBands; ++band)
        if (g.member[band])
        {
            lowest = std::max (lowest, info.min - g.start[band]);
            highest = std::min (highest, info.max - g.start[band]);
        }
    delta = std::clamp (delta, lowest, highest);

    const SnapshotAction snapshot (*this);
    for (std::size_t band = 0; band < params::kBands; ++band)
    {
        if (! g.member[band])
            continue;
        const auto member = g.index[band];
        store (member, g.start[band] + delta);
        if (! snapshot.isCurrent())
        {
            g.abandoned = true;
            return;
        }
        g.written[band] = get (member);
        written_[member] = true;
    }
}

void ParameterSet::endGesture (std::size_t i)
{
    auto& g = gestures_[i];
    jassert (g.open);
    if (! g.open)
        return;
    g.open = false;
    for (std::size_t band = 0; band < params::kBands; ++band)
        if (g.member[band])
            parameters_[g.index[band]]->endChangeGesture();
    closeAction();
}

void ParameterSet::write (std::size_t i, double value)
{
    beginGesture (i);
    set (i, value);
    endGesture (i);
}

void ParameterSet::writeRaw (std::size_t i, double value)
{
    const ScopedAction action (*this);
    parameters_[i]->beginChangeGesture();
    store (i, value);
    written_[i] = true;
    parameters_[i]->endChangeGesture();
}

void ParameterSet::restore (const ParameterValues& values, const std::function<bool()>& keepGoing)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        if (i == params::bypass)
            continue;
        if (keepGoing && ! keepGoing())
            return;
        if (juce::exactlyEqual (static_cast<float> (values[i]), static_cast<float> (get (i))))
            continue;
        parameters_[i]->beginChangeGesture();
        store (i, values[i]);
        parameters_[i]->endChangeGesture();
    }
}

} // namespace contort
