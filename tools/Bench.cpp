// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"
#include "Probe.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <vector>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <time.h>
#endif

using namespace contort;
namespace {
constexpr int fs = 48000;

// Parseval on a coherent 1 s record. Subtract DC and the legitimate
// harmonics below Nyquist. No FFT dependency or window leakage.
double aliasDb(int factor, Type mode, int hz) {
    Oversampler os;
    os.prepare(factor);
    Transfer shape(mode, 12, 50);
    std::vector<double> record(fs);
    double power = 0, mean = 0;
    for (int n=0; n<4*fs; ++n) {
        const double x = std::pow(10.,-.3)*std::sin(2*std::numbers::pi*((n*hz)%fs)/fs);
        const double y = os.process(x,shape);
        if (n>=3*fs) {
            record[n%fs]=y;
            power+=y*y;
            mean+=y;
        }
    }
    double residual=power/fs-std::pow(mean/fs,2), fundamental=0;
    for (int f=hz; f<fs/2; f+=hz) {
        std::complex<double> bin{};
        for (int n=0;n<fs;++n)
            bin+=record[n]*std::polar(1., -2*std::numbers::pi*((n*f)%fs)/fs);
        const double energy=2*std::norm(bin/double(fs));
        residual-=energy;
        if (f==hz) fundamental=energy;
    }
    return 10*std::log10(std::max(residual/fundamental,1e-14));
}

bool threadCpuNanoseconds(std::uint64_t& elapsed) {
#if defined(_WIN32)
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user)) return false;
    const auto ticks = [](FILETIME time) {
        return (std::uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime;
    };
    elapsed = (ticks(kernel) + ticks(user)) * 100;
#else
    timespec stamp{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &stamp) != 0) return false;
    elapsed = std::uint64_t(stamp.tv_sec) * 1000000000 + std::uint64_t(stamp.tv_nsec);
#endif
    return true;
}

void foregroundScheduling() {
#ifdef __APPLE__
    // Measure with foreground scheduling, still including preemption.
    if (pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0) != 0)
        std::cerr << "Foreground QoS unavailable\n";
#endif
}

struct Durations {
    std::vector<double> samples;
    std::size_t overruns = 0;

    void add(double percent) {
        samples.push_back(percent);
        overruns += percent >= 100.0;
    }

    double summarize(double& maximum) {
        std::sort(samples.begin(), samples.end());
        maximum = samples.back();
        return samples[samples.size() * 99 / 100];
    }
};

bool bench(int factor, int rate, int block, int seconds) {
    Probe p(factor,rate);
    for (auto& shape:p.shapes) shape=Transfer(Type::Fuzz,12,50);
    std::vector<Stereo> samples(rate);
    for(int n=0;n<rate;++n) samples[n]=stimulus(n,rate);
    Durations wall, cpu;
    const int blocks=(rate*seconds+block-1)/block;
    wall.samples.reserve(blocks);
    cpu.samples.reserve(blocks);
    double checksum=0;
    using Clock=std::chrono::steady_clock;
    const double scale=100.*rate/(1.e9*block);
    for(int i=-rate/block;i<blocks;++i) {
        std::uint64_t t0{}, t1{};
        if(!threadCpuNanoseconds(t0)) return false;
        const auto start=Clock::now();
        for(int n=0;n<block;++n) {
            auto y=p.process(samples[((i+rate/block)*block+n)%rate]);
            checksum+=y[0]+y[1];
        }
        const auto elapsed=std::chrono::duration<double,std::nano>(Clock::now()-start).count();
        if(!threadCpuNanoseconds(t1)) return false;
        if(i>=0) {
            wall.add(elapsed*scale);
            cpu.add(double(t1-t0)*scale);
        }
    }
    double wallMax{},cpuMax{};
    const auto wallP99=wall.summarize(wallMax);
    const auto cpuP99=cpu.summarize(cpuMax);
    std::cout<<factor<<','<<rate<<','<<block<<','<<wallP99<<','<<wallMax<<','<<checksum
             <<','<<cpuP99<<','<<cpuMax<<','<<wall.overruns<<','<<cpu.overruns<<std::endl;
    return true;
}

Settings engineSettings(int factor, bool alternate) {
    Settings settings;
    settings.factor = factor;
    settings.autoGain = true;
    settings.inputDb = alternate ? -24.0 : 24.0;
    settings.globalDriveDb = alternate ? -24.0 : 24.0;
    settings.lowHz = alternate ? 40.0 : 2000.0;
    settings.highHz = alternate ? 400.0 : 16000.0;
    settings.mix.outputGainDb = alternate ? 24.0 : -24.0;
    for (auto& band : settings.bands) {
        band.type = alternate ? Type::Distortion : Type::Fuzz;
        band.driveDb = 36.0;
        band.character = alternate ? 0.0 : 100.0;
        band.tone = alternate ? -100.0 : 100.0;
        band.levelDb = alternate ? -36.0 : 12.0;
    }
    return settings;
}

bool benchEngine(int factor, int rate, int block, int seconds) {
    const int alternateFactor = factor == 8 ? 4 : 8;
    const auto initial = engineSettings(factor, false);
    const auto alternate = engineSettings(alternateFactor, true);
    Engine engine;
    engine.prepare(rate, initial);

    std::vector<Stereo> samples(rate + block);
    for (int n = 0; n < rate; ++n) samples[n] = stimulus(n, rate);
    // Make each measured block contiguous even when it crosses the 1 s loop.
    std::copy_n(samples.begin(), block, samples.begin() + rate);
    for (int repeat = 0; repeat < 4; ++repeat)
        for (int n = 0; n < rate; ++n) engine.process(samples[n]);

    const int measuredBlocks = (rate * seconds + block - 1) / block;
    const int changePeriod = (rate / 10 + block - 1) / block;
    // A block belongs to the transition if it contains any scheduled voice
    // warm-up or fade. The 100 ms dwell leaves time to reach steady state.
    const int transitionFrames = std::max(int(kLatency), int(std::lround(0.010 * rate)))
                               + int(std::lround(0.020 * rate));
    Durations wall, cpu, transitionWall, transitionCpu;
    for (auto* series : { &wall, &cpu, &transitionWall, &transitionCpu })
        series->samples.reserve(measuredBlocks);
    const double percentPerNanosecond = 100.0 * rate / (1e9 * block);
    double checksum = 0;
    bool atAlternate = false;
    int transitionRequests = 0;
    using Clock = std::chrono::steady_clock;

    for (int index = 0; index < measuredBlocks; ++index) {
        const int fromChange = index % changePeriod;
        const bool transition = fromChange * block < transitionFrames;
        const auto* input = samples.data() + (index * block) % rate;
        std::uint64_t cpuStart = 0, cpuEnd = 0;
        if (!threadCpuNanoseconds(cpuStart)) return false;
        const auto start = Clock::now();
        if (fromChange == 0) {
            atAlternate = !atAlternate;
            engine.set(atAlternate ? alternate : initial);
            ++transitionRequests;
        }
        double sum = 0.0;
        for (int n = 0; n < block; ++n) {
            const auto output = engine.process(input[n]);
            sum += output[0] + output[1];
        }
        const auto end = Clock::now();
        if (!threadCpuNanoseconds(cpuEnd) || cpuEnd < cpuStart) return false;

        checksum += sum;
        const auto wallPercent = std::chrono::duration<double, std::nano>(end - start).count()
                               * percentPerNanosecond;
        const auto cpuPercent = static_cast<double>(cpuEnd - cpuStart) * percentPerNanosecond;
        wall.add(wallPercent);
        cpu.add(cpuPercent);
        if (transition) {
            transitionWall.add(wallPercent);
            transitionCpu.add(cpuPercent);
        }
    }

    double wallMax = 0, cpuMax = 0, transitionWallMax = 0, transitionCpuMax = 0;
    const double wallP99 = wall.summarize(wallMax);
    const double cpuP99 = cpu.summarize(cpuMax);
    const double transitionWallP99 = transitionWall.summarize(transitionWallMax);
    const double transitionCpuP99 = transitionCpu.summarize(transitionCpuMax);
    std::cout << factor << ',' << rate << ',' << block << ',' << wallP99 << ',' << wallMax
              << ',' << checksum << ',' << cpuP99 << ',' << cpuMax
              << ',' << wall.overruns << ',' << cpu.overruns
              << ',' << alternateFactor << ',' << transitionRequests
              << ',' << transitionWall.samples.size() << ',' << transitionWallP99
              << ',' << transitionWallMax << ',' << transitionCpuP99 << ',' << transitionCpuMax
              << ',' << transitionWall.overruns << ',' << transitionCpu.overruns << std::endl;
    return true;
}
}
int main(int argc, char** argv) {
    const std::string_view command=argc==2?argv[1]:"";
    if(command=="alias") {
        std::cout<<"type,hz,x2_dBc,x4_dBc,x8_dBc\n";
        const char* names[]={"Saturation","Overdrive","Distortion","Fuzz"};
        for(int i=0;i<4;++i)
            for(int hz:{997,7001}) {
                std::cout<<names[i]<<','<<hz;
                for(int factor:{2,4,8}) std::cout<<','<<aliasDb(factor,Type(i),hz);
                std::cout<<'\n';
            }
    } else if(command=="cpu" || command=="full") {
        foregroundScheduling();
        std::cout<<"factor,rate,block,p99_percent,max_percent,checksum,cpu_p99_percent,cpu_max_percent,wall_overruns,cpu_overruns\n";
        for(int factor:{2,4,8})
            if(command=="cpu") { if(!bench(factor,fs,128,3)) return 2; }
            else for(int rate:{44100,48000,96000,192000})
                for(int block:{32,128,512}) if(!bench(factor,rate,block,60)) return 2;
    } else if (command == "engine" || command == "engine-full") {
        foregroundScheduling();
#ifdef _WIN32
        std::cerr << "Thread CPU time uses GetThreadTimes and may be coarser than a block\n";
#endif
        const bool quick = command == "engine";
        const std::vector<int> rates = quick ? std::vector<int>{fs}
                                             : std::vector<int>{44100, 48000, 96000, 192000};
        const std::vector<int> blocks = quick ? std::vector<int>{128}
                                              : std::vector<int>{32, 128, 512};
        std::cout << "factor,rate,block,p99_percent,max_percent,checksum,"
                     "cpu_p99_percent,cpu_max_percent,wall_overruns,cpu_overruns,"
                     "alternate_factor,transition_requests,transition_blocks,"
                     "transition_wall_p99_percent,transition_wall_max_percent,"
                     "transition_cpu_p99_percent,transition_cpu_max_percent,"
                     "transition_wall_overruns,transition_cpu_overruns\n";
        for (int factor : {2, 4, 8})
            for (int rate : rates)
                for (int block : blocks)
                    if (!benchEngine(factor, rate, block, quick ? 3 : 60)) {
                        std::cerr << "Thread CPU timer failed for factor " << factor << ", "
                                  << rate << " Hz, block " << block << '\n';
                        return 2;
                    }
    } else {
        std::cerr<<"Usage: contort-bench alias|cpu|full|engine|engine-full\n";
        return 2;
    }
}
