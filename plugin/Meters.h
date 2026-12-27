// SPDX-License-Identifier: AGPL-3.0-only
// What the audio thread tells the editor. Lock-free and bounded: a blocked or closed editor only loses
// data, it never makes the audio thread wait.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace contort
{

// Single producer (audio), single consumer (message thread).
class AnalysisFifo
{
public:
    static constexpr std::size_t kPackets = 32, kFrames = 256;

    struct Packet
    {
        std::array<float, kFrames> input {}, output {}; // mono sum of each side
        unsigned sequence = 0;                          // a gap means lost packets
    };

    void push (float input, float output) noexcept
    {
        auto& packet = packets_[write_.load (std::memory_order_relaxed) % kPackets];
        const auto used = write_.load (std::memory_order_relaxed) - read_.load (std::memory_order_acquire);
        if (fill_ == 0)
            skipping_ = used >= kPackets; // full: drop this whole packet
        if (! skipping_)
        {
            packet.input[fill_] = input;
            packet.output[fill_] = output;
        }
        if (++fill_ < kFrames)
            return;
        fill_ = 0;
        ++sequence_;
        if (! skipping_)
        {
            packet.sequence = sequence_;
            write_.store (write_.load (std::memory_order_relaxed) + 1, std::memory_order_release);
        }
    }

    bool pop (Packet& out) noexcept
    {
        const auto read = read_.load (std::memory_order_relaxed);
        if (read == write_.load (std::memory_order_acquire))
            return false;
        out = packets_[read % kPackets];
        read_.store (read + 1, std::memory_order_release);
        return true;
    }

private:
    std::array<Packet, kPackets> packets_ {};
    std::atomic<std::size_t> write_ { 0 }, read_ { 0 };
    static_assert (std::atomic<std::size_t>::is_always_lock_free);
    std::size_t fill_ = 0; // producer only
    unsigned sequence_ = 0;
    bool skipping_ = false;
};

struct Meters
{
    static_assert (std::atomic<float>::is_always_lock_free);
    static_assert (std::atomic<int>::is_always_lock_free);

    std::atomic<float> reductionDb { 0.0f }; // deepest since the editor last took it
    std::atomic<int> duckStatus { 0 };       // contort::DuckStatus
    std::array<std::atomic<float>, 3> pointIn {}, pointOut {}; // per band, see Band::tapInput
    std::atomic<bool> analyse { false };     // the editor is open and shows spectra
    std::atomic<double> sampleRate { 48000.0 };
    AnalysisFifo fifo;
};

} // namespace contort
