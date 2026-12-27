// SPDX-License-Identifier: AGPL-3.0-only
// Where the engine spends its time (R9). Measures only: no threshold, no verdict.
// The component and transition profiles use thread CPU time. The paced
// profile separates thread CPU time from elapsed time and deadline misses.
#include "Engine.h"
#include "Probe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <numeric>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread/qos.h>
#include <thread>
#endif

using namespace contort;

namespace
{
double now()
{
#ifdef _WIN32
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user)) {
        std::fputs("Thread CPU clock unavailable\n", stderr);
        std::exit(2);
    }
    const auto ticks = [](FILETIME t) {
        return (std::uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    return 100.0 * static_cast<double>(ticks(kernel) + ticks(user));
#else
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0) {
        std::perror("Thread CPU clock");
        std::exit(2);
    }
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
    for (int r = -4; r < runs; ++r) {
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
    std::printf("rate,factor,type,autogain,ns,percent\n");
    for (int rate : { 48000, 192000 }) {
        const auto in = signal(rate);
        for (int factor : { 2, 4, 8 })
            for (int t = 0; t < 4; ++t)
                for (bool autoGain : { false, true }) {
                    auto e = std::make_unique<Engine>();
                    e->prepare(rate, steady(factor, Type(t), autoGain));
                    const double ns = cost([&](int n) { return e->process(in[n])[0]; }, rate, 7);
                    std::printf("%d,%d,%s,%d,%.0f,%.1f\n", rate, factor, kTypes[t], autoGain,
                                ns, percent(ns, rate));
                }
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
    std::printf("rate,block,change,direction,steady_p50,transition_mean,transition_p99,transition_max\n");
    for (int rate : { 48000, 192000 })
        for (int block : { 32, 128, 512 }) {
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
            const int frames = std::max(int(kLatency), int(std::lround(0.010 * rate)))
                             + int(std::lround(0.020 * rate));
            const int blocks = (frames + block - 1) / block;
            const double scale = 100.0 * rate / (1e9 * block);
            for (const auto& change : changes) {
                auto e = std::make_unique<Engine>();
                e->prepare(rate, a);
                std::size_t pos = 0;
                for (int n = 0; n < 4 * rate; ++n)
                    checksum += e->process(in[n % rate])[0];
                const auto run = [&](const Settings* next = nullptr) {
                    const double start = now();
                    if (next != nullptr) e->set(*next);
                    for (int n = 0; n < block; ++n, pos = (pos + 1) % in.size())
                        checksum += e->process(in[pos])[0];
                    return (now() - start) * scale;
                };
                std::array<std::vector<double>, 2> steadyRuns, transitionRuns;
                for (int repeat = 0; repeat < 40; ++repeat) {
                    for (int direction : {0, 1}) {
                        for (int i = 0; i < blocks; ++i) steadyRuns[direction].push_back(run());
                        const Settings& next = direction == 0 ? change.to : a;
                        for (int i = 0; i < blocks; ++i)
                            transitionRuns[direction].push_back(run(i == 0 ? &next : nullptr));
                    }
                }
                for (int direction : {0, 1}) {
                    auto& runs = transitionRuns[direction];
                    std::sort(runs.begin(), runs.end());
                    const auto mean = std::accumulate(runs.begin(), runs.end(), 0.0) / runs.size();
                    std::printf("%d,%d,%s,%s,%.1f,%.1f,%.1f,%.1f\n", rate, block, change.name,
                                direction == 0 ? "forward" : "return", median(steadyRuns[direction]),
                                mean, runs[runs.size() * 99 / 100], runs.back());
                }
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
struct PacedSamples
{
    std::vector<double> wall, cpu, wake, completion;
    std::size_t skipped = 0, deadlineMisses = 0, processingOverruns = 0;
};

bool paced(int seconds)
{
    mach_timebase_info_data_t timebase{};
    if (mach_timebase_info(&timebase) != KERN_SUCCESS || timebase.numer == 0) {
        std::fputs("Mach clock conversion unavailable\n", stderr);
        return false;
    }
    const auto ticks = [&](double ns) { return static_cast<std::uint64_t>(ns * timebase.denom / timebase.numer); };
    const auto nanos = [&](std::uint64_t t) { return static_cast<double>(t) * timebase.numer / timebase.denom; };
    std::printf("\n## Cadence temps réel synthétique, %d s par cas, %% de la durée du bloc\n", seconds);
    std::printf("rate,block,scheduled,processed,skipped,deadline_misses,processing_overruns,"
                "wall_p50,wall_p99,wall_max,cpu_p50,cpu_p99,cpu_max,"
                "wake_p50,wake_p99,wake_max,completion_p50,completion_p99,completion_max\n");
    for (int rate : { 48000, 192000 })
        for (int block : { 32, 128, 512 }) {
            const double period = 1e9 * block / rate;
            const Settings a = steady(4, Type::Fuzz, true);
            auto b = a;
            b.factor = 8;
            for (auto& band : b.bands) { band.type = Type::Distortion; band.driveDb = 30; }
            auto e = std::make_unique<Engine>();
            e->prepare(rate, a);
            const auto in = signal(rate);
            const int blocks = seconds * rate / block;
            const int change = std::max(1, (rate / 10 + block - 1) / block);
            PacedSamples capture;
            for (auto* values : {&capture.wall, &capture.cpu, &capture.wake, &capture.completion})
                values->assign(static_cast<std::size_t>(blocks), -1.0);

            // Enter time-constraint scheduling on a dedicated thread, only
            // after preparing, touching capture storage, and warming the DSP.
            bool completed = false;
            std::thread worker([&] {
                for (int n = 0; n < 4 * rate; ++n)
                    checksum += e->process(in[n % rate])[0];
                (void)now();

                thread_time_constraint_policy_data_t policy{
                    static_cast<std::uint32_t>(ticks(period)), static_cast<std::uint32_t>(ticks(0.5 * period)),
                    static_cast<std::uint32_t>(ticks(period)), 1 };
                const auto thread = mach_thread_self();
                const auto status = thread_policy_set(thread, THREAD_TIME_CONSTRAINT_POLICY,
                                                       reinterpret_cast<thread_policy_t>(&policy),
                                                       THREAD_TIME_CONSTRAINT_POLICY_COUNT);
                mach_port_deallocate(mach_task_self(), thread);
                if (status != KERN_SUCCESS) {
                    std::fprintf(stderr, "Time-constraint policy refused at %d/%d (%d)\n", rate, block, status);
                    return;
                }

                const auto base = mach_absolute_time() + ticks(period);
                const auto release = [&](int index) { return base + ticks(index * period); };
                const double scale = 100.0 / period;
                bool alternate = false;
                for (int i = 0; i < blocks;) {
                    while (mach_absolute_time() < release(i)) {
                        const auto waitStatus = mach_wait_until(release(i));
                        if (waitStatus != KERN_SUCCESS && waitStatus != KERN_ABORTED) {
                            std::fprintf(stderr, "Mach wait failed at %d/%d (%d)\n", rate, block, waitStatus);
                            return;
                        }
                    }
                    const auto wake = mach_absolute_time();
                    // Keep the original schedule. After a stall, drop
                    // expired releases instead of stretching the capture.
                    while (i < blocks && wake >= release(i + 1)) {
                        ++i;
                        ++capture.skipped;
                    }
                    if (i == blocks) break;
                    const auto stamp = now();
                    const auto start = mach_absolute_time();
                    const bool next = (i / change) % 2 != 0;
                    if (next != alternate) {
                        alternate = next;
                        e->set(alternate ? b : a);
                    }
                    auto pos = (i * block) % rate;
                    for (int n = 0; n < block; ++n, pos = (pos + 1) % rate)
                        checksum += e->process(in[pos])[0];
                    const auto end = mach_absolute_time();
                    const auto cpu = now() - stamp;
                    capture.wall[i] = nanos(end - start) * scale;
                    capture.cpu[i] = cpu * scale;
                    capture.wake[i] = nanos(wake - release(i)) * scale;
                    capture.completion[i] = nanos(end - release(i)) * scale;
                    capture.deadlineMisses += end >= release(i + 1);
                    capture.processingOverruns += capture.wall[i] >= 100.0;
                    ++i;
                }
                completed = true;
            });
            worker.join();
            if (!completed) return false;

            const auto summarize = [](std::vector<double>& values) {
                values.erase(std::remove(values.begin(), values.end(), -1.0), values.end());
                if (values.empty()) {
                    std::printf(",nan,nan,nan");
                    return;
                }
                std::sort(values.begin(), values.end());
                std::printf(",%.2f,%.2f,%.2f", values[values.size() / 2],
                            values[values.size() * 99 / 100], values.back());
            };
            std::printf("%d,%d,%d,%zu,%zu,%zu,%zu", rate, block, blocks,
                        static_cast<std::size_t>(blocks) - capture.skipped, capture.skipped,
                        capture.deadlineMisses, capture.processingOverruns);
            summarize(capture.wall);
            summarize(capture.cpu);
            summarize(capture.wake);
            summarize(capture.completion);
            std::putchar('\n');
            std::fflush(stdout);
        }
    return true;
}
#else
bool paced(int)
{
    std::fputs("Paced time-constraint profiling is available on macOS only\n", stderr);
    return false;
}
#endif
} // namespace

int main(int argc, char** argv)
{
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    if (argc == 2 && (std::strcmp(argv[1], "realtime") == 0
                      || std::strcmp(argv[1], "realtime-quick") == 0)) {
        const auto seconds = std::strcmp(argv[1], "realtime-quick") == 0 ? 2 : 30;
        const auto available = paced(seconds);
        std::fprintf(stderr, "checksum %g\n", checksum);
        return available ? 0 : 2;
    }
    if (argc != 1) {
        std::fputs("Usage: contort-profile [realtime|realtime-quick]\n", stderr);
        return 2;
    }
    engineSteady();
    parts();
    simd();
    transitions();
    std::fprintf(stderr, "checksum %g\n", checksum);
}
