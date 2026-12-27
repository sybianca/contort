// SPDX-License-Identifier: AGPL-3.0-only
// The one way the interface reads and writes parameters (adapted from Confine). Values are physical, in
// the order of params::kAll. Reads take the atomics of the APVTS. Writes are host gestures, reported to
// one listener so that history needs no help from the controls. Link groups and the crossover spacing of
// local gestures live here, never in host automation, preset recall, A/B or undo.
// Message thread only, except read(), get() and the link flags.
#pragma once

#include "ParamTable.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>

#include <juce_audio_processors/juce_audio_processors.h>

namespace contort
{

inline constexpr std::size_t kNumParams = params::kCount;
using ParameterValues = params::Values;

class ParameterSet
{
public:
    // Told once per user action, however many parameters or nested gestures it holds.
    struct GestureListener
    {
        virtual ~GestureListener() = default;
        virtual void gestureBegan (const ParameterValues& before) = 0;
        virtual void gestureEnded (const ParameterValues& after) = 0;
    };

    // Groups several writes into one user action.
    class ScopedAction
    {
    public:
        explicit ScopedAction (ParameterSet& s) : set_ (s) { set_.openAction(); }
        ~ScopedAction() { set_.closeAction(); }

    private:
        ParameterSet& set_;
        JUCE_DECLARE_NON_COPYABLE (ScopedAction)
    };

    // Publishes one coherent pre-write value set while a multi-parameter write
    // calls into the host. Nested snapshots share the outer transaction.
    class SnapshotAction
    {
    public:
        explicit SnapshotAction (ParameterSet& s) : set_ (s), generation_ (set_.beginSnapshot()) {}
        bool isCurrent() const
        {
            const juce::ScopedLock lock (set_.snapshotLock_);
            return generation_ == set_.snapshotGeneration_;
        }
        ~SnapshotAction() { set_.endSnapshot (generation_); }

    private:
        ParameterSet& set_;
        std::uint64_t generation_;
        JUCE_DECLARE_NON_COPYABLE (SnapshotAction)
    };

    explicit ParameterSet (juce::AudioProcessorValueTreeState&);

    double get (std::size_t index) const noexcept;
    ParameterValues read() const noexcept;
    // A save sees the complete state before an in-flight grouped write, never its partial writes.
    ParameterValues snapshotForSave() const noexcept;
    // A reentrant session restore supersedes every older write transaction.
    void invalidateSaveSnapshot() noexcept;
    juce::RangedAudioParameter& parameter (std::size_t index) const noexcept;

    void setListener (GestureListener* l) noexcept { listener_ = l; }

    bool isLinked (std::size_t band) const noexcept { return linked_[band].load(); }
    void setLinked (std::size_t band, bool linked) noexcept { linked_[band].store (linked); }

    // A drag or a wheel run: begin, set any number of times, end. Calls must pair. On a linkable
    // control of a linked band the same difference moves every linked band, bounded so that all of
    // them stay in range. If the host moves a member during the gesture, the group stops writing.
    void beginGesture (std::size_t index);
    void set (std::size_t index, double value);
    void endGesture (std::size_t index);

    // Also used when undo or a slot switch ends a still-open gesture.
    ParameterValues actionResult() const noexcept;

    // A whole gesture: double-click, typed value, button.
    void write (std::size_t index, double value);
    // Plain write inside an action: no Link, no spacing. For preset recall.
    void writeRaw (std::size_t index, double value);

    // Undo, redo and A/B: writes what differs without telling the listener. Bypass is never restored.
    // Stops as soon as `keepGoing` says no: a callback of the host may have replaced the session.
    void restore (const ParameterValues&, const std::function<bool()>& keepGoing = {});

private:
    struct Gesture
    {
        bool open = false, abandoned = false;
        std::array<bool, params::kBands> member {};
        std::array<std::size_t, params::kBands> index {};
        std::array<double, params::kBands> start {}, written {};
        std::size_t leader = 0; // position of the handled control among the members
    };

    void openAction();
    void closeAction();
    std::uint64_t beginSnapshot();
    void endSnapshot (std::uint64_t generation) noexcept;
    void store (std::size_t index, double value); // host notification, no bookkeeping

    std::array<juce::RangedAudioParameter*, kNumParams> parameters_ {};
    std::array<std::atomic<float>*, kNumParams> raw_ {};
    std::array<std::atomic<bool>, params::kBands> linked_ {};
    std::array<Gesture, kNumParams> gestures_ {};
    GestureListener* listener_ = nullptr;
    int openActions_ = 0;
    ParameterValues before_ {};
    std::array<bool, kNumParams> written_ {};
    mutable juce::CriticalSection snapshotLock_;
    ParameterValues snapshot_ {};
    std::size_t snapshotDepth_ = 0;
    std::uint64_t snapshotGeneration_ = 0;

    JUCE_DECLARE_NON_COPYABLE (ParameterSet)
};

} // namespace contort
