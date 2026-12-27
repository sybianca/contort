// SPDX-License-Identifier: AGPL-3.0-only
// The A and B settings of one instance (adapted from Confine), each with its own history. The live
// parameters are the active slot; the other one is stored here. B starts as a copy of A the first time
// it is chosen. Switching is not a history step. The global Bypass is common to both and never touched
// by a switch, undo or redo. Registers itself as the gesture listener of the ParameterSet. state() and
// restore() may run on any host thread while the editor is open: every method takes lock_, which is
// never held while a parameter is written. Never used on the audio thread.
#pragma once

#include "EditHistory.h"

#include <array>
#include <functional>
#include <optional>

#include <juce_core/juce_core.h>

namespace contort
{

class CompareSlots final : public ParameterSet::GestureListener
{
public:
    enum class Slot { a, b };

    // What a session remembers: not the histories. The active slot always has values; the other one
    // has none until it has been visited.
    struct State
    {
        Slot active = Slot::a;
        std::array<std::optional<ParameterValues>, 2> slots;
    };

    explicit CompareSlots (ParameterSet&);
    ~CompareSlots() override;

    // Set once by the owner; both are called on the message thread. `onSwitched` runs under lock_, so
    // that what follows the slot changes with it: it must not call the host. `onChanged` runs after a
    // switch, undo or redo, with no lock held.
    std::function<void (int slotIndex)> onSwitched;
    std::function<void()> onChanged;

    // What the parameters are being set to, while a switch, undo, redo or restore writes them one by one.
    std::optional<ParameterValues> pending() const;

    Slot active() const;
    void select (Slot);

    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();

    State state() const;
    // Replaces both slots, clears the histories and writes every parameter from the active slot (global
    // Bypass included; defaults if that slot has no values). No gesture, no callback.
    void restore (const State&);

    void gestureBegan (const ParameterValues& before) override;
    void gestureEnded (const ParameterValues& after) override;

private:
    void step (std::optional<ParameterValues> (EditHistory::*) (const ParameterValues&)); // undo or redo
    void write (const ParameterValues&, unsigned revision);                             // with no lock held
    bool isCurrent (unsigned revision) const;
    void finished (unsigned revision);

    ParameterSet& parameters_;
    mutable juce::CriticalSection lock_;
    Slot active_ = Slot::a;
    std::array<std::optional<ParameterValues>, 2> stored_;
    std::array<EditHistory, 2> histories_;
    std::optional<ParameterValues> pending_;
    unsigned revision_ = 0; // of the last operation that writes: an older one stops writing

    JUCE_DECLARE_NON_COPYABLE (CompareSlots)
};

} // namespace contort
