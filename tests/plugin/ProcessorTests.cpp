// SPDX-License-Identifier: AGPL-3.0-only
// The host side of C07: parameter table, latency, bypass, buses, side-chain, block sizes, state and the
// real-time contract of processBlock. operator new/delete are replaced for the whole test program; on
// macOS an interposing library also sees the C allocator and the system locks.
#include <catch_amalgamated.hpp>

#include "Parameters.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <new>
#include <random>
#include <set>
#include <vector>

#if CONTORT_RT_INTERPOSE
 #include "rt_interpose.h"
#endif

namespace
{
thread_local bool counting = false;
thread_local int newCalls = 0;

void* allocate (std::size_t size)
{
    if (counting)
        ++newCalls;
    if (void* p = std::malloc (size != 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}

void release (void* p) noexcept
{
    if (p != nullptr && counting)
        ++newCalls;
    std::free (p);
}

struct Calls
{
    int fromNew = 0, heap = 0, locks = 0;
    int total() const { return fromNew + heap + locks; }
};

// Nothing of Catch2 may run inside: it allocates.
template <typename F>
void watch (Calls& calls, F&& f)
{
    newCalls = 0;
#if CONTORT_RT_INTERPOSE
    contortRtArm();
#endif
    counting = true;
    f();
    counting = false;
#if CONTORT_RT_INTERPOSE
    contortRtDisarm();
    calls.heap += contortRtHeapCalls();
    calls.locks += contortRtLockCalls();
#endif
    calls.fromNew += newCalls;
}

namespace params = contort::params;
using Channels = std::vector<std::vector<float>>;

struct Temp
{
    juce::File dir = juce::File::createTempFile ("contort-presets");
    ~Temp() { dir.deleteRecursively(); }
};

void set (ContortProcessor& p, const char* id, double value)
{
    auto* r = p.getAPVTS().getParameter (id);
    REQUIRE (r != nullptr);
    r->setValueNotifyingHost (r->convertTo0to1 (static_cast<float> (value)));
}

Channels noise (int channels, int length, float level, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> sample (-level, level);
    Channels s (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (length)));
    for (auto& channel : s)
        for (auto& x : channel)
            x = sample (rng);
    return s;
}

void block (ContortProcessor& p, Channels& s, int start, int n, Calls* calls = nullptr, bool hostBypass = false)
{
    std::array<float*, 4> data {};
    for (std::size_t c = 0; c < s.size(); ++c)
        data[c] = s[c].data() + start;
    juce::AudioBuffer<float> buffer (data.data(), static_cast<int> (s.size()), n);
    juce::MidiBuffer midi;
    const auto run = [&]
    {
        if (hostBypass)
            p.processBlockBypassed (buffer, midi);
        else
            p.processBlock (buffer, midi);
    };
    if (calls != nullptr)
        watch (*calls, run);
    else
        run();
}

void render (ContortProcessor& p, Channels& s, int blockSize = 128)
{
    const int length = static_cast<int> (s[0].size());
    for (int start = 0; start < length; start += blockSize)
        block (p, s, start, std::min (blockSize, length - start));
}

void neutral (ContortProcessor& p) { set (p, "mix", 0.0); }

double peak (const std::vector<float>& v, int from)
{
    double m = 0;
    for (std::size_t i = static_cast<std::size_t> (from); i < v.size(); ++i)
        m = std::max (m, static_cast<double> (std::abs (v[i])));
    return m;
}
} // namespace

void* operator new (std::size_t n) { return allocate (n); }
void* operator new[] (std::size_t n) { return allocate (n); }
void operator delete (void* p) noexcept { release (p); }
void operator delete[] (void* p) noexcept { release (p); }
void operator delete (void* p, std::size_t) noexcept { release (p); }
void operator delete[] (void* p, std::size_t) noexcept { release (p); }

TEST_CASE ("the host sees the 39 parameters of the table", "[plugin][C07]")
{
    Temp temp;
    ContortProcessor p (temp.dir);
    const auto& list = p.getParameters();
    REQUIRE (list.size() == 39);
    std::set<std::string_view> ids;
    std::set<juce::String> names;
    for (std::size_t i = 0; i < params::kCount; ++i)
    {
        const auto& info = params::kAll[i];
        CAPTURE (std::string (info.id));
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (list[static_cast<int> (i)]);
        REQUIRE (r != nullptr);
        CHECK (r->getParameterID() == contort::toJuce (info.id));
        CHECK (r->getVersionHint() == 1);
        CHECK (r->isAutomatable());
        ids.insert (info.id);
        names.insert (r->getName (100));
        CHECK (static_cast<double> (r->convertFrom0to1 (r->getDefaultValue())) == Catch::Approx (info.def));
        CHECK (static_cast<double> (r->convertFrom0to1 (0.0f)) == Catch::Approx (info.min));
        CHECK (static_cast<double> (r->convertFrom0to1 (1.0f)) == Catch::Approx (info.max));
        for (const float u : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            const float v = r->convertFrom0to1 (u);
            CHECK (static_cast<double> (r->convertFrom0to1 (r->convertTo0to1 (v))) == Catch::Approx (static_cast<double> (v)).epsilon (1e-6));
            // Displayed text reads back to the same displayed text.
            const auto text = r->getText (r->convertTo0to1 (v), 64);
            CHECK (r->getText (r->getValueForText (text), 64) == text);
        }
        for (int k = 0; k <= 997; ++k) // never more than two decimals
        {
            const auto text = r->getText (static_cast<float> (k) / 997.0f, 64);
            CAPTURE (info.id, text.toStdString());
            CHECK (text.fromFirstOccurrenceOf (".", false, false).initialSectionContainingOnly ("0123456789").length() <= 2);
        }
    }
    CHECK (ids.size() == 39);
    CHECK (names.size() == 39);
    CHECK (std::string_view (params::kAll[0].id) == "low.type");
    CHECK (std::string_view (params::kAll[24].id) == "split.low");
    CHECK (std::string_view (params::kAll[38].id) == "duck.release");
    // Log laws: the middle of the travel is the geometric mean.
    auto* low = p.getAPVTS().getParameter ("split.low");
    CHECK (low->convertFrom0to1 (0.5f) == Catch::Approx (std::sqrt (40.0 * 2000.0)).epsilon (1e-5));
    CHECK (p.getBypassParameter() == p.getAPVTS().getParameter ("bypass"));
}

TEST_CASE ("the latency is 84 samples in every quality, bypassed or not", "[plugin][C07]")
{
    Temp temp;
    for (const int quality : { 0, 1, 2 })
        for (const int mode : { 0, 1, 2 }) // neutral wet-free, bypass parameter, host bypass
        {
            CAPTURE (quality, mode);
            ContortProcessor p (temp.dir);
            set (p, "quality", quality);
            if (mode == 0) neutral (p);
            if (mode == 1) set (p, "bypass", 1.0);
            p.prepareToPlay (48000.0, 512);
            CHECK (p.getLatencySamples() == 84);
            Channels s (2, std::vector<float> (512, 0.0f));
            // The host bypass fades in over 10 ms, D samples after it is asked for: let it settle.
            for (int warm = 0; mode == 2 && warm < 3; ++warm)
            {
                std::fill (s[0].begin(), s[0].end(), 0.0f);
                std::fill (s[1].begin(), s[1].end(), 0.0f);
                block (p, s, 0, 512, nullptr, true);
            }
            std::fill (s[0].begin(), s[0].end(), 0.0f);
            std::fill (s[1].begin(), s[1].end(), 0.0f);
            s[0][0] = s[1][0] = 0.5f;
            block (p, s, 0, 512, nullptr, mode == 2);
            // Nothing arrives early in any mode.
            CHECK (std::all_of (s[0].begin(), s[0].begin() + 84, [] (float v) { return v == 0.0f; }));
            CHECK (std::abs (s[0][84]) > 0.0f);
            if (mode != 0) // raw input, delayed, bit exact
            {
                CHECK (s[0][84] == 0.5f);
                CHECK (peak (s[0], 85) == 0.0);
            }
            // In the neutral setting the split is an all-pass: it spreads the impulse, so the
            // delay is read at its arrival, not at its largest sample.
        }
}

TEST_CASE ("only a stereo main bus with an optional mono or stereo side-chain", "[plugin][C07]")
{
    Temp temp;
    ContortProcessor p (temp.dir);
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo(),
               off = juce::AudioChannelSet::disabled();
    const auto layout = [] (juce::AudioChannelSet in, juce::AudioChannelSet side, juce::AudioChannelSet out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.inputBuses.add (side);
        l.outputBuses.add (out);
        return l;
    };
    CHECK (p.checkBusesLayoutSupported (layout (stereo, off, stereo)));
    CHECK (p.checkBusesLayoutSupported (layout (stereo, mono, stereo)));
    CHECK (p.checkBusesLayoutSupported (layout (stereo, stereo, stereo)));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (mono, off, stereo)));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (mono, off, mono)));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (stereo, juce::AudioChannelSet::quadraphonic(), stereo)));
}

TEST_CASE ("the side-chain ducks the low band, mono or stereo, and its loss releases", "[plugin][C07]")
{
    Temp temp;
    for (const int sideChannels : { 0, 1, 2 })
    {
        CAPTURE (sideChannels);
        ContortProcessor p (temp.dir);
        if (sideChannels > 0)
        {
            auto layout = p.getBusesLayout();
            layout.inputBuses.getReference (1) = sideChannels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
            REQUIRE (p.setBusesLayout (layout));
        }
        neutral (p);
        set (p, "duck.depth", 24.0);
        set (p, "duck.source", 1.0);
        set (p, "duck.attack", 0.1);
        p.prepareToPlay (48000.0, 128);

        Channels s (static_cast<std::size_t> (2 + sideChannels), std::vector<float> (48000, 0.0f));
        for (int c = 0; c < 2; ++c)
            for (std::size_t n = 0; n < 48000; ++n)
                s[static_cast<std::size_t> (c)][n] = 0.25f * static_cast<float> (std::sin (2.0 * 3.141592653589793 * 30.0 * static_cast<double> (n) / 48000.0));
        for (int c = 2; c < 2 + sideChannels; ++c)
            std::fill (s[static_cast<std::size_t> (c)].begin(), s[static_cast<std::size_t> (c)].end(), 1.0f);
        render (p, s);
        const double level = peak (s[0], 24000);
        const auto status = static_cast<contort::DuckStatus> (p.getMeters().duckStatus.load());
        if (sideChannels == 0)
        {
            CHECK (level == Catch::Approx (0.25).epsilon (0.01));
            CHECK (status == contort::DuckStatus::Missing);
        }
        else
        {
            CHECK (level == Catch::Approx (0.25 * std::pow (10.0, -24.0 / 20.0)).epsilon (0.05));
            CHECK (status == contort::DuckStatus::Active);
            CHECK (p.getMeters().reductionDb.load() == Catch::Approx (24.0f).margin (0.2f));
        }
    }
}

TEST_CASE ("the output does not depend on the block sizes, and reset equals a fresh start", "[plugin][C07]")
{
    Temp temp;
    const auto prepare = [] (ContortProcessor& p)
    {
        set (p, "low.drive", 18.0);
        set (p, "mid.type", 1.0);
        set (p, "high.type", 3.0);
        set (p, "high.tone", 40.0);
        set (p, "autoGain", 1.0);
        set (p, "output", -3.0);
        p.prepareToPlay (48000.0, 128);
    };
    const auto input = noise (2, 24000, 0.5f);

    ContortProcessor first (temp.dir);
    prepare (first);
    auto reference = input;
    render (first, reference, 128);
    CHECK (peak (reference[0], 20000) > 0.01);

    ContortProcessor second (temp.dir);
    prepare (second);
    auto varied = input;
    std::mt19937 rng (7);
    block (second, varied, 0, 0);
    for (int start = 0; start < 24000;)
    {
        const int n = std::min (static_cast<int> (1 + rng() % 4096), 24000 - start);
        block (second, varied, start, n);
        start += n;
    }
    CHECK (varied == reference);

    first.reset();
    auto again = input;
    render (first, again, 128);
    CHECK (again == reference);
}

TEST_CASE ("the allocation and lock detector sees what it is meant to see", "[plugin][realtime]")
{
    std::mutex mutex;
    Calls fromNew, fromMutex;
    int* volatile kept = nullptr;
    watch (fromNew, [&] { kept = new int (1); delete kept; });
    watch (fromMutex, [&] { const std::lock_guard<std::mutex> lock (mutex); });
    CHECK (fromNew.fromNew == 2);
#if CONTORT_RT_INTERPOSE
    CHECK (fromNew.heap >= 2);
    CHECK (fromMutex.locks >= 1);
#endif
}

TEST_CASE ("processBlock and reset neither allocate nor lock while every setting moves", "[plugin][realtime]")
{
    Temp temp;
    for (const double rate : { 44100.0, 192000.0 })
    {
        ContortProcessor p (temp.dir);
        REQUIRE (p.enableAllBuses());
        p.prepareToPlay (rate, 64);
        p.getMeters().analyse.store (true); // nobody reads: the queue fills and stays bounded

        std::mt19937 rng (25);
        std::uniform_real_distribution<float> unit (0.0f, 1.0f);
        const auto input = noise (4, 4096, 1.0f);
        auto work = input;
        Calls calls;
        bool finite = true;
        for (int b = 0; b < 200; ++b)
        {
            if (b % 3 == 0)
                for (auto* parameter : p.getParameters())
                    parameter->setValueNotifyingHost (unit (rng));
            const int n = b % 50 == 0 ? 0 : b % 50 == 1 ? 1 : b % 50 == 2 ? 4096 : 1 + static_cast<int> (rng() % 512);
            work = input;
            block (p, work, 0, n, &calls, b % 17 == 0);
            if (b % 71 == 70)
                watch (calls, [&] { p.reset(); });
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                    finite = finite && std::isfinite (work[static_cast<std::size_t> (c)][static_cast<std::size_t> (i)]);
        }
        CHECK (finite);
        CHECK (calls.fromNew == 0);
        CHECK (calls.heap == 0);
        CHECK (calls.locks == 0);
    }
}

TEST_CASE ("analysis recovers after ten seconds without a consumer", "[plugin][realtime]")
{
    Temp temp;
    ContortProcessor p (temp.dir);
    constexpr int frames = contort::AnalysisFifo::kFrames;
    constexpr int blocks = 480000 / frames;
    p.prepareToPlay (48000, frames);
    auto& meters = p.getMeters();
    meters.analyse.store (true);
    const auto input = noise (2, frames, 0.1f);
    auto work = input;
    Calls calls;
    for (int i = 0; i < blocks; ++i)
    {
        work = input;
        block (p, work, 0, frames, &calls, false);
    }
    contort::AnalysisFifo::Packet packet;
    for (unsigned i = 1; i <= contort::AnalysisFifo::kPackets; ++i)
    {
        REQUIRE (meters.fifo.pop (packet));
        CHECK (packet.sequence == i);
    }
    REQUIRE_FALSE (meters.fifo.pop (packet));
    block (p, work, 0, frames, &calls, false);
    REQUIRE (meters.fifo.pop (packet));
    CHECK (packet.sequence == blocks + 1);
    CHECK (calls.fromNew == 0);
    CHECK (calls.heap == 0);
    CHECK (calls.locks == 0);
}

TEST_CASE ("a session restores every parameter in a fresh instance", "[plugin][C07]")
{
    Temp temp;
    ContortProcessor source (temp.dir);
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> unit (0.0f, 1.0f);
    for (auto* parameter : source.getParameters())
        parameter->setValueNotifyingHost (unit (rng));
    juce::MemoryBlock state;
    source.getStateInformation (state);

    ContortProcessor target (temp.dir);
    target.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (int i = 0; i < 39; ++i)
    {
        CAPTURE (i);
        // Compare what the parameter means: a switch keeps the host's raw value until reloaded.
        const auto meant = [i] (const ContortProcessor& p)
        {
            auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p.getParameters()[i]);
            return parameter->convertTo0to1 (parameter->convertFrom0to1 (parameter->getValue()));
        };
        CHECK (meant (target) == Catch::Approx (meant (source)).margin (1e-6));
    }

    // Foreign and damaged data change nothing.
    juce::MemoryBlock before;
    target.getStateInformation (before);
    juce::MemoryBlock truncated;
    ContortProcessor fresh (temp.dir);
    fresh.getStateInformation (truncated);
    truncated.append ("\0junk", 5);
    target.setStateInformation (truncated.getData(), static_cast<int> (truncated.getSize()));
    for (const char* bad : { "", "not json", "{\"product\":\"org.confine.confine\",\"schema\":1,\"kind\":\"session\"}",
                             "<?xml version=\"1.0\"?><Confine/>", "\xff\xfe\x00\x01" })
        target.setStateInformation (bad, static_cast<int> (std::char_traits<char>::length (bad)));
    juce::MemoryBlock after;
    target.getStateInformation (after);
    CHECK (before == after);
}

TEST_CASE ("reactivating the plug-in keeps the Auto Gain correction", "[plugin][C07]")
{
    Temp temp;
    ContortProcessor p (temp.dir);
    for (const char* id : { "low.drive", "mid.drive", "high.drive" })
        set (p, id, 30.0);
    set (p, "autoGain", 1.0);
    p.prepareToPlay (48000.0, 512);

    const auto input = noise (2, 48000, 0.25f);
    const auto level = [&] (const Channels& s)
    {
        double sum = 0.0;
        for (std::size_t n = 24000; n < s[0].size(); ++n)
            sum += static_cast<double> (s[0][n]) * static_cast<double> (s[0][n]);
        return 10.0 * std::log10 (sum / static_cast<double> (s[0].size() - 24000));
    };
    const auto second = [&]
    {
        auto s = input;
        render (p, s, 512);
        return level (s);
    };
    double settled = 0.0;
    for (int i = 0; i < 12; ++i)
        settled = second();

    // What hosts do when the device is switched off and on again.
    p.releaseResources();
    p.prepareToPlay (48000.0, 512);
    CHECK (second() == Catch::Approx (settled).margin (0.5));
    p.reset();
    CHECK (second() == Catch::Approx (settled).margin (0.5));
    // A reopened project: the host gives the saved state to a new instance, then prepares it, or the
    // other way round.
    juce::MemoryBlock state;
    p.getStateInformation (state);
    for (const bool preparedFirst : { false, true })
    {
        CAPTURE (preparedFirst);
        ContortProcessor reopened (temp.dir);
        if (preparedFirst)
            reopened.prepareToPlay (48000.0, 512);
        reopened.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        if (! preparedFirst)
            reopened.prepareToPlay (48000.0, 512);
        auto s = input;
        render (reopened, s, 512);
        CHECK (level (s) == Catch::Approx (settled).margin (0.5));
    }

    // A change of sample rate keeps it too.
    p.prepareToPlay (96000.0, 512);
    CHECK (second() == Catch::Approx (settled).margin (1.0));
}
