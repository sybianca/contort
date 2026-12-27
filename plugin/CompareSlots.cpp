// SPDX-License-Identifier: AGPL-3.0-only
#include "CompareSlots.h"

namespace contort
{
namespace
{
constexpr std::size_t indexOfSlot (CompareSlots::Slot s) noexcept { return static_cast<std::size_t> (s); }
} // namespace

CompareSlots::CompareSlots (ParameterSet& p) : parameters_ (p) { parameters_.setListener (this); }
CompareSlots::~CompareSlots() { parameters_.setListener (nullptr); }

CompareSlots::Slot CompareSlots::active() const
{
    const juce::ScopedLock lock (lock_);
    return active_;
}

// The actions decide under the lock and write after it: the host is called back while we write, and may
// wait there for a thread that is asking for the state.
void CompareSlots::select (Slot slot)
{
    std::optional<ParameterValues> values;
    unsigned revision = 0;
    {
        const juce::ScopedLock lock (lock_);
        if (slot == active_)
            return;
        const auto live = pending_.value_or (parameters_.read());
        histories_[indexOfSlot (active_)].end (parameters_.actionResult()); // a gesture still open belongs to the slot left
        stored_[indexOfSlot (active_)] = live;
        active_ = slot;
        values = stored_[indexOfSlot (slot)]; // a slot not made yet is a copy of the live values
        pending_ = values;
        revision = ++revision_;
        if (onSwitched)
            onSwitched (static_cast<int> (indexOfSlot (slot)));
    }
    if (values)
        write (*values, revision);
    if (onChanged)
        onChanged();
}

bool CompareSlots::isCurrent (unsigned revision) const
{
    const juce::ScopedLock lock (lock_);
    return revision == revision_;
}

void CompareSlots::finished (unsigned revision)
{
    const juce::ScopedLock lock (lock_);
    if (revision == revision_)
        pending_.reset();
}

void CompareSlots::write (const ParameterValues& values, unsigned revision)
{
    parameters_.restore (values, [this, revision] { return isCurrent (revision); });
    finished (revision);
}

std::optional<ParameterValues> CompareSlots::pending() const
{
    const juce::ScopedLock lock (lock_);
    return pending_;
}

bool CompareSlots::canUndo() const
{
    const juce::ScopedLock lock (lock_);
    return histories_[indexOfSlot (active_)].canUndo();
}

bool CompareSlots::canRedo() const
{
    const juce::ScopedLock lock (lock_);
    return histories_[indexOfSlot (active_)].canRedo();
}

void CompareSlots::undo() { step (&EditHistory::undo); }

void CompareSlots::redo() { step (&EditHistory::redo); }

void CompareSlots::step (std::optional<ParameterValues> (EditHistory::*take) (const ParameterValues&))
{
    std::optional<ParameterValues> values;
    unsigned revision = 0;
    {
        const juce::ScopedLock lock (lock_);
        auto& history = histories_[indexOfSlot (active_)];
        const auto live = pending_.value_or (parameters_.read());
        history.end (parameters_.actionResult()); // a gesture still open (wheel run) is the step to undo
        values = (history.*take) (live);
        if (! values)
            return;
        pending_ = values;
        revision = ++revision_;
    }
    write (*values, revision);
    if (onChanged)
        onChanged();
}

CompareSlots::State CompareSlots::state() const
{
    const juce::ScopedLock lock (lock_);
    State result { active_, stored_ };
    result.slots[indexOfSlot (active_)] = pending_ ? *pending_ : parameters_.snapshotForSave();
    return result;
}

void CompareSlots::restore (const State& state)
{
    const auto values = state.slots[indexOfSlot (state.active)].value_or (params::defaults());
    unsigned revision = 0;
    {
        const juce::ScopedLock lock (lock_);
        parameters_.invalidateSaveSnapshot();
        active_ = state.active;
        stored_ = state.slots;
        stored_[indexOfSlot (active_)].reset();
        for (auto& history : histories_)
            history.clear();
        pending_ = values;
        revision = ++revision_;
    }
    for (std::size_t i = 0; i < kNumParams && isCurrent (revision); ++i)
    {
        auto& parameter = parameters_.parameter (i);
        const auto normalised = parameter.convertTo0to1 (static_cast<float> (params::sanitise (params::kAll[i], values[i])));
        if (! juce::exactlyEqual (normalised, parameter.getValue()))
            parameter.setValueNotifyingHost (normalised);
    }
    finished (revision);
}

void CompareSlots::gestureBegan (const ParameterValues& before)
{
    const juce::ScopedLock lock (lock_);
    histories_[indexOfSlot (active_)].begin (before);
}

void CompareSlots::gestureEnded (const ParameterValues& after)
{
    const juce::ScopedLock lock (lock_);
    histories_[indexOfSlot (active_)].end (after);
}

} // namespace contort
