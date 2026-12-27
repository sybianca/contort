// SPDX-License-Identifier: AGPL-3.0-only
// This translation unit is intended for its own test executable because it
// replaces the process-wide allocation operators.
#include <catch_amalgamated.hpp>

#include "../tools/Probe.h"

#include <cstdlib>
#include <new>

namespace {
thread_local bool countRealtimeMemory = false;
thread_local std::size_t realtimeAllocations = 0;
thread_local std::size_t realtimeDeallocations = 0;

void* countedAllocate(std::size_t size) {
    if (countRealtimeMemory) ++realtimeAllocations;
    if (void* p = std::malloc(size == 0 ? 1 : size)) return p;
    throw std::bad_alloc{};
}

void countedFree(void* p) noexcept {
    if (p && countRealtimeMemory) ++realtimeDeallocations;
    std::free(p);
}
} // namespace

void* operator new(std::size_t size) { return countedAllocate(size); }
void* operator new[](std::size_t size) { return countedAllocate(size); }
void operator delete(void* p) noexcept { countedFree(p); }
void operator delete[](void* p) noexcept { countedFree(p); }
void operator delete(void* p, std::size_t) noexcept { countedFree(p); }
void operator delete[](void* p, std::size_t) noexcept { countedFree(p); }

TEST_CASE("Probe processing allocates and frees nothing at ×2 ×4 ×8", "[realtime][R9]") {
    constexpr int sampleRate = 48000;
    constexpr int simulatedUiAbsentSeconds = 10;
    constexpr int frames = sampleRate * simulatedUiAbsentSeconds;

    for (const int factor : {2, 4, 8}) {
        contort::Probe probe(factor, sampleRate);
        for (int n = 0; n < 128; ++n)
            (void)probe.process(contort::stimulus(n, sampleRate)); // warm-up, outside measurement

        realtimeAllocations = 0;
        realtimeDeallocations = 0;
        double checksum = 0;
        countRealtimeMemory = true;
        for (int n = 0; n < frames; ++n)
            checksum += probe.process(contort::stimulus(n, sampleRate))[0];
        countRealtimeMemory = false;

        INFO("oversampling factor: " << factor << "; UI absent for simulated 10 seconds");
        REQUIRE(std::isfinite(checksum));
        REQUIRE(checksum != 0);
        REQUIRE(realtimeAllocations == 0);
        REQUIRE(realtimeDeallocations == 0);
    }
}

#include "Engine.h"

TEST_CASE("Engine changes quality and type with no heap activity", "[R9]") {
    contort::Engine engine;
    contort::Settings p;
    p.autoGain=true;
    p.duck={12,0,5,180,true};
    engine.prepare(48000,p);
    double sum=0;
    realtimeAllocations=realtimeDeallocations=0;
    countRealtimeMemory=true;
    for(int n=0;n<480000;++n) {
        if(n%2400==0) {
            p.factor=2<<((n/2400)%3);
            p.bands[0].type=contort::Type((n/2400)%4);
            p.mix.duckTargetFull=(n/2400)%2;
            engine.set(p);
        }
        const auto x=contort::stimulus(n,48000);
        const auto y=engine.process(x,n%48000<24000?&x:nullptr);
        sum+=y[1];
    }
    countRealtimeMemory=false;
    CHECK(std::isfinite(sum));
    CHECK(sum!=0);
    CHECK(realtimeAllocations==0);
    CHECK(realtimeDeallocations==0);
}
