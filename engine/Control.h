// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Types.h"
#include <algorithm>
#include <cmath>

namespace contort {
inline double bounded(double x, double lo, double hi, double fallback=0) noexcept {
    return std::isfinite(x) ? std::clamp(x,lo,hi) : fallback;
}
inline Stereo clean(Stereo x) noexcept {
    for(auto& v:x) v=std::abs(v)<1e-30 ? 0 : bounded(v,-16,16);
    return x;
}
inline double linearGain(double db) noexcept { return std::pow(10.,db/20.); }

struct Ramp {
    double value{}, goal{}, step{};
    int remaining{};
    void set(double target,int duration) noexcept {
        if(duration<=0) { value=goal=target; remaining=0; return; }
        if(target==goal) return;
        goal=target;
        remaining=duration;
        step=(goal-value)/remaining;
    }
    double tick() noexcept {
        if(remaining>0) value=--remaining==0 ? goal : value+step;
        return value;
    }
};

template<class T> struct HostDelay {
    std::array<T,kLatency> data{};
    std::size_t pos{};
    T push(const T& input) noexcept {
        T out=data[pos];
        data[pos]=input;
        if(++pos==kLatency) pos=0;
        return out;
    }
    void reset(T initial={}) noexcept { data.fill(initial); pos=0; }
};
}
