// SPDX-License-Identifier: AGPL-3.0-only
// Where the engine spends its time (R9). Measures only: no threshold, no verdict.
// All figures are thread CPU time, the median of repeated runs.
#include "Engine.h"
#include "Probe.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread/qos.h>
#endif
#include <ctime>

using namespace contort;

namespace
{
double now()
{
#ifdef _WIN32
    return static_cast<double>(std::clock()) * 1e9 / CLOCKS_PER_SEC;
#else
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return 1e9 * static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec);
#endif
}

double checksum = 0;

double median(std::vector<double> v)
{
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

// Nanoseconds per call of f(n).
template <typename F>
double cost(F&& f, int calls = 48000, int runs = 15)
{
    std::vector<double> samples;
    for (int r = -2; r < runs; ++r) {
        const double start = now();
        for (int n = 0; n < calls; ++n) checksum += f(n);
        if (r >= 0) samples.push_back((now() - start) / calls);
    }
    return median(samples);
}

std::vector<Stereo> signal(int rate)
{
    std::vector<Stereo> s(static_cast<std::size_t>(rate));
    for (int n = 0; n < rate; ++n) s[static_cast<std::size_t>(n)] = stimulus(n, rate);
    return s;
}

const char* const kTypes[] = { "Saturation", "Overdrive", "Distortion", "Fuzz" };

Settings steady(int factor, Type type, bool autoGain = false)
{
    Settings s;
    s.factor = factor;
    s.autoGain = autoGain;
    for (auto& band : s.bands) { band.type = type; band.driveDb = 12; band.character = 50; }
    return s;
}

double percent(double nsPerFrame, int rate) { return nsPerFrame * rate * 1e-7; }

void engineSteady()
{
    std::printf("\n## Moteur en régime établi, ns par trame stéréo (et %% d'un coeur)\n");
    std::printf("factor,type,autogain,ns,percent_48k,percent_192k\n");
    for (int factor : { 2, 4, 8 })
        for (int t = 0; t < 4; ++t)
            for (bool autoGain : { false, true }) {
                auto e = std::make_unique<Engine>();
                e->prepare(48000, steady(factor, Type(t), autoGain));
                const auto in = signal(48000);
                const double ns = cost([&](int n) { return e->process(in[static_cast<std::size_t>(n)])[0]; });
                std::printf("%d,%s,%d,%.0f,%.1f,%.1f\n", factor, kTypes[t], autoGain, ns,
                            percent(ns, 48000), percent(ns, 192000));
            }
}

void parts()
{
    std::printf("\n## Étages isolés à 48 kHz, ns par trame stéréo\n");
    const auto in = signal(48000);
    const auto at = [&](int n) { return in[static_cast<std::size_t>(n)]; };

    Splitter split;
    split.prepare(48000);
    std::printf("splitter_fixe,%.0f\n", cost([&](int n) { return split.process(at(n))[1][0]; }));
    std::printf("splitter_coupures_mobiles,%.0f\n", cost([&](int n) {
        if (n % 1024 == 0) split.setCutoffs((n & 1024) != 0 ? 100 : 1000, (n & 1024) != 0 ? 2000 : 12000);
        return split.process(at(n))[1][0];
    }));

    for (bool autoGain : { false, true }) {
        Post post;
        post.prepare(48000);
        std::printf("post_une_bande_autogain_%d,%.0f\n", autoGain,
                    cost([&](int n) { return post.process(at(n), at(n), 0, autoGain, false)[0]; }));
    }

    for (int factor : { 2, 4, 8 }) {
        for (int t = 0; t < 4; ++t) {
            auto v = std::make_unique<Voice>();
            v->prepare(48000, factor, Type(t));
            std::printf("voix_x%d_%s,%.0f\n", factor, kTypes[t],
                        cost([&](int n) { return v->process(at(n), 12, 50)[0]; }));
        }
        // Drive moving every host sample rebuilds the transfer curve each time.
        auto v = std::make_unique<Voice>();
        v->prepare(48000, factor, Type::Saturation);
        std::printf("voix_x%d_Saturation_drive_mobile,%.0f\n", factor,
                    cost([&](int n) { return v->process(at(n), 12 + (n % 480) * 0.01, 50)[0]; }));
        std::printf("voix_x%d_prepare_ns_par_appel,%.0f\n", factor, cost([&](int n) {
                        v->prepare(48000, factor, (n & 1) != 0 ? Type::Fuzz : Type::Saturation);
                        // Use the result, or the compiler drops the call.
                        return v->process(at(n), 12, 50)[0] + (v->gateClosed() ? 1.0 : 0.0);
                    }, 2000));
    }

    std::printf("\n## Courbes seules, ns par évaluation\n");
    for (int t = 0; t < 4; ++t) {
        const Transfer shape(Type(t), 12, 50);
        std::printf("%s,%.1f\n", kTypes[t], cost([&](int n) { return shape(at(n)[0]); }));
    }
}

// Blocks around a change, against the same engine once settled.
void transitions()
{
    std::printf("\n## Transitions, %% de la durée du bloc (CPU du thread, départ x4 sauf mention)\n");
    std::printf("rate,block,change,steady,transition_mean,transition_worst\n");
    for (int rate : { 48000, 192000 })
        for (int block : { 32, 128 }) {
            const Settings a = steady(4, Type::Fuzz, true);
            auto quality = a, type = a, drive = a, cut = a;
            quality.factor = 8;
            for (auto& band : type.bands) band.type = Type::Distortion;
            for (auto& band : drive.bands) band.driveDb = 30;
            cut.lowHz = 1000;
            cut.highHz = 12000;
            auto all = quality;
            all.bands = type.bands;
            all.lowHz = cut.lowHz;
            all.highHz = cut.highHz;
            for (auto& band : all.bands) band.driveDb = 30;
            const struct { const char* name; Settings to; } changes[] = {
                { "qualite_x4_x8", quality }, { "type", type }, { "drive", drive },
                { "coupures", cut }, { "tout", all } };
            const auto in = signal(rate);
            const int frames = static_cast<int>(0.040 * rate);
            const double scale = 100.0 * rate / (1e9 * block);
            for (const auto& change : changes) {
                auto e = std::make_unique<Engine>();
                e->prepare(rate, a);
                std::size_t pos = 0;
                const auto run = [&] {
                    const double start = now();
                    for (int n = 0; n < block; ++n, pos = (pos + 1) % in.size())
                        checksum += e->process(in[pos])[0];
                    return (now() - start) * scale;
                };
                std::vector<double> steadyRuns, means, worsts;
                for (int repeat = 0; repeat < 40; ++repeat) {
                    for (const Settings* to : { &change.to, &a }) {
                        for (int i = 0; i < frames / block; ++i) steadyRuns.push_back(run());
                        e->set(*to);
                        double sum = 0, worst = 0;
                        const int blocks = (frames + block - 1) / block;
                        for (int i = 0; i < blocks; ++i) {
                            const double p = run();
                            sum += p;
                            worst = std::max(worst, p);
                        }
                        if (to == &change.to) { means.push_back(sum / blocks); worsts.push_back(worst); }
                    }
                }
                std::printf("%d,%d,%s,%.1f,%.1f,%.1f\n", rate, block, change.name,
                            median(steadyRuns), median(means), median(worsts));
            }
        }
}

#if defined(__clang__) || defined(__GNUC__)
// A two-lane form of the half-band stage, to size the gain before touching the engine.
using V2 = double __attribute__((vector_size(16)));

struct StereoHalfBand
{
    struct History
    {
        V2 s[128]{};
        std::size_t head{};
        void push(V2 v) noexcept { head = (head - 1) & 63; s[head] = v; s[head + 64] = v; }
        V2 operator[](std::size_t d) const noexcept { return s[head + d]; }
    };
    History input, even, odd;
    static V2 phase(const History& h) noexcept
    {
        V2 sums[4]{};
        for (std::size_t tap = 0; tap < 24; tap += 4)
            for (std::size_t lane = 0; lane < 4; ++lane) {
                const auto i = tap + lane;
                sums[lane] += detail::kHalfBandTaps[i] * (h[i] + h[47 - i]);
            }
        return (sums[0] + sums[1]) + (sums[2] + sums[3]);
    }
    void interpolate(V2 x, V2& a, V2& b) noexcept { input.push(x); a = input[24]; b = 2.0 * phase(input); }
    V2 decimate(V2 e, V2 o) noexcept
    {
        even.push(e);
        const V2 out = 0.5 * even[24] + phase(odd);
        odd.push(o);
        return out;
    }
};

void simd()
{
    std::printf("\n## Demi-bande, un aller-retour stéréo, ns\n");
    const auto in = signal(48000);
    detail::HalfBandStage left, right;
    StereoHalfBand both;
    std::vector<double> scalarOut(48000), vectorOut(48000);
    const double scalar = cost([&](int n) {
        const auto x = in[static_cast<std::size_t>(n)];
        const auto l = left.interpolate(x[0]);
        const auto r = right.interpolate(x[1]);
        const double y = left.decimate(l[0], l[1]) + right.decimate(r[0], r[1]);
        scalarOut[static_cast<std::size_t>(n)] = y;
        return y;
    });
    const double vectored = cost([&](int n) {
        const auto x = in[static_cast<std::size_t>(n)];
        V2 a, b;
        both.interpolate(V2{ x[0], x[1] }, a, b);
        const V2 y = both.decimate(a, b);
        vectorOut[static_cast<std::size_t>(n)] = y[0] + y[1];
        return y[0] + y[1];
    });
    double worst = 0;
    for (std::size_t i = 0; i < scalarOut.size(); ++i)
        worst = std::max(worst, std::abs(scalarOut[i] - vectorOut[i]));
    std::printf("scalaire,%.1f\nsimd,%.1f\necart_max_de_sortie,%g\n", scalar, vectored, worst);
}
#else
void simd() {}
#endif
#ifdef __APPLE__
// As a host would call: a time-constraint thread woken once per block, idle in between. The quality and
// type change every 100 ms. Wall time, so preemption counts.
void paced()
{
    mach_timebase_info_data_t timebase{};
    mach_timebase_info(&timebase);
    const auto ticks = [&](double ns) { return static_cast<std::uint64_t>(ns * timebase.denom / timebase.numer); };
    const auto nanos = [&](std::uint64_t t) { return static_cast<double>(t) * timebase.numer / timebase.denom; };
    std::printf("\n## Thread temps réel cadencé, 30 s par cas, %% de la durée du bloc (temps mural)\n");
    std::printf("rate,block,blocks,p50,p99,max,overruns\n");
    for (int rate : { 48000, 192000 })
        for (int block : { 32, 128, 512 }) {
            const double period = 1e9 * block / rate;
            thread_time_constraint_policy_data_t policy{
                static_cast<std::uint32_t>(ticks(period)), static_cast<std::uint32_t>(ticks(0.5 * period)),
                static_cast<std::uint32_t>(ticks(period)), 1 };
            const auto result = thread_policy_set(mach_thread_self(), THREAD_TIME_CONSTRAINT_POLICY,
                                                  reinterpret_cast<thread_policy_t>(&policy),
                                                  THREAD_TIME_CONSTRAINT_POLICY_COUNT);
            if (result != KERN_SUCCESS) {
                std::printf("# politique temps reel refusee (%d)\n", result);
                return;
            }
            const Settings a = steady(4, Type::Fuzz, true);
            auto b = a;
            b.factor = 8;
            for (auto& band : b.bands) { band.type = Type::Distortion; band.driveDb = 30; }
            auto e = std::make_unique<Engine>();
            e->prepare(rate, a);
            const auto in = signal(rate);
            const int blocks = static_cast<int>(30.0 * rate / block);
            const int change = std::max(1, rate / 10 / block);
            std::vector<double> load;
            load.reserve(static_cast<std::size_t>(blocks));
            std::size_t pos = 0, overruns = 0;
            auto next = mach_absolute_time();
            for (int i = 0; i < blocks; ++i) {
                next += ticks(period);
                mach_wait_until(next);
                const auto start = mach_absolute_time();
                if (i % change == 0) e->set((i / change) % 2 != 0 ? b : a);
                for (int n = 0; n < block; ++n, pos = (pos + 1) % in.size())
                    checksum += e->process(in[pos])[0];
                const double p = 100.0 * nanos(mach_absolute_time() - start) / period;
                load.push_back(p);
                overruns += p >= 100.0;
                if (mach_absolute_time() > next + ticks(period)) next = mach_absolute_time();
            }
            std::sort(load.begin(), load.end());
            std::printf("%d,%d,%d,%.1f,%.1f,%.1f,%zu\n", rate, block, blocks, load[load.size() / 2],
                        load[load.size() * 99 / 100], load.back(), overruns);
        }
}
#else
void paced() {}
#endif
} // namespace

int main(int argc, char** argv)
{
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    // "contort-profile realtime" runs the paced real-time emulation alone.
    if (argc > 1 && std::strcmp(argv[1], "realtime") == 0) {
        paced();
        std::fprintf(stderr, "checksum %g\n", checksum);
        return 0;
    }
    engineSteady();
    parts();
    simd();
    transitions();
    std::fprintf(stderr, "checksum %g\n", checksum);
}
