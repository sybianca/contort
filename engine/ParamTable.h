// SPDX-License-Identifier: AGPL-3.0-only
// The 39 automatable parameters of docs/SPEC.md, in their frozen order. Single
// source for the plug-in, the interface, presets and tests. Identifiers are final.
#pragma once

#include "Engine.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>

namespace contort::params {

enum class Kind { Float, Choice, Toggle };
enum class Unit { None, Db, Percent, Hz, Ms };
enum class Choices { None, Type, Quality, Target, Source };

struct Info {
    std::string_view id, name; // name: unique label shown by hosts
    std::string_view label;    // short label shown by the editor
    Kind kind;
    Unit unit;
    double min, max, def;      // physical values; choice index; 0 or 1
    bool log = false;
    Choices choices = Choices::None;
};

inline constexpr std::array<std::string_view,4> kTypeNames{"Saturation","Overdrive","Distortion","Fuzz"};
inline constexpr std::array<std::string_view,3> kQualityNames{"\xc3\x97" "2","\xc3\x97" "4","\xc3\x97" "8"};
inline constexpr std::array<std::string_view,2> kTargetNames{"Low","Full"};
inline constexpr std::array<std::string_view,2> kSourceNames{"Internal","Sidechain"};

constexpr std::size_t choiceCount(Choices c) noexcept {
    switch(c) {
        case Choices::Type: return kTypeNames.size();
        case Choices::Quality: return kQualityNames.size();
        case Choices::Target: return kTargetNames.size();
        case Choices::Source: return kSourceNames.size();
        case Choices::None: break;
    }
    return 0;
}
constexpr std::string_view choiceName(Choices c, std::size_t i) noexcept {
    switch(c) {
        case Choices::Type: return kTypeNames[i];
        case Choices::Quality: return kQualityNames[i];
        case Choices::Target: return kTargetNames[i];
        case Choices::Source: return kSourceNames[i];
        case Choices::None: break;
    }
    return {};
}

// Per-band fields, in order. Band b, field f is index b * kBandFields + f.
enum class BandField : std::size_t { type, drive, character, tone, level, mix, solo, bypass };
inline constexpr std::size_t kBandFields = 8;
inline constexpr std::size_t kBands = 3;

enum Index : std::size_t {
    splitLow = kBands * kBandFields, splitHigh, input, globalDrive, globalMix, output,
    autoGain, quality, bypass,
    duckDepth, duckTarget, duckSource, duckSensitivity, duckAttack, duckRelease,
    kCount
};
static_assert(kCount == 39);

constexpr std::size_t bandIndex(std::size_t band, BandField field) noexcept {
    return band * kBandFields + static_cast<std::size_t>(field);
}

// The five continuous controls a Link group moves together.
constexpr bool isLinkable(std::size_t i) noexcept {
    const auto f = static_cast<BandField>(i % kBandFields);
    return i < splitLow && f >= BandField::drive && f <= BandField::mix;
}

#define CONTORT_BAND(p, P) \
    Info{p ".type",      P " Type",      "Type",      Kind::Choice, Unit::None,    0,   3,   0, false, Choices::Type}, \
    Info{p ".drive",     P " Drive",     "Drive",     Kind::Float,  Unit::Db,    -12,  36,   0}, \
    Info{p ".character", P " Character", "Character", Kind::Float,  Unit::Percent, 0, 100,  50}, \
    Info{p ".tone",      P " Tone",      "Tone",      Kind::Float,  Unit::Percent,-100,100,  0}, \
    Info{p ".level",     P " Level",     "Level",     Kind::Float,  Unit::Db,    -36,  12,   0}, \
    Info{p ".mix",       P " Mix",       "Mix",       Kind::Float,  Unit::Percent, 0, 100, 100}, \
    Info{p ".solo",      P " Solo",      "Solo",      Kind::Toggle, Unit::None,    0,   1,   0}, \
    Info{p ".bypass",    P " Bypass",    "Bypass",    Kind::Toggle, Unit::None,    0,   1,   0}

inline constexpr std::array<Info,kCount> kAll{{
    CONTORT_BAND("low", "Low"),
    CONTORT_BAND("mid", "Mid"),
    CONTORT_BAND("high", "High"),
    {"split.low",  "Low / Mid",   "Low / Mid",  Kind::Float, Unit::Hz,  40,  2000,  200, true},
    {"split.high", "Mid / High",  "Mid / High", Kind::Float, Unit::Hz, 400, 16000, 4000, true},
    {"input",      "Input",       "Input",      Kind::Float, Unit::Db, -24,    24,    0},
    {"drive",      "Global Drive","Global Drive",Kind::Float,Unit::Db, -24,    24,    0},
    {"mix",        "Global Mix",  "Global Mix", Kind::Float, Unit::Percent, 0, 100, 100},
    {"output",     "Output",      "Output",     Kind::Float, Unit::Db, -24,    24,    0},
    {"autoGain",   "Auto Gain",   "Auto Gain",  Kind::Toggle,Unit::None, 0,     1,    0},
    {"quality",    "Oversampling","Oversampling",Kind::Choice,Unit::None,0,     2,    1, false, Choices::Quality},
    {"bypass",     "Bypass",      "Bypass",     Kind::Toggle,Unit::None, 0,     1,    0},
    {"duck.depth", "Duck",        "Duck",       Kind::Float, Unit::Db,   0,    36,    0},
    {"duck.target","Duck Target", "Target",     Kind::Choice,Unit::None, 0,     1,    0, false, Choices::Target},
    {"duck.source","Duck Source", "Source",     Kind::Choice,Unit::None, 0,     1,    0, false, Choices::Source},
    {"duck.sensitivity","Duck Sensitivity","Sensitivity",Kind::Float,Unit::Db,-36,36,0},
    {"duck.attack", "Duck Attack",  "Attack",   Kind::Float, Unit::Ms, 0.1,   100,    5, true},
    {"duck.release","Duck Release", "Release",  Kind::Float, Unit::Ms,  10,  2000,  180, true},
}};
#undef CONTORT_BAND

using Values = std::array<double,kCount>; // physical values in the order of kAll

constexpr Values defaults() noexcept {
    Values v{};
    for(std::size_t i=0;i<kCount;++i) v[i]=kAll[i].def;
    return v;
}

// Clamped to the range; choices and toggles are rounded; non-finite gives the default.
inline double sanitise(const Info& info, double v) noexcept {
    if(!std::isfinite(v)) return info.def;
    if(v<info.min) v=info.min;
    if(v>info.max) v=info.max;
    return info.kind==Kind::Float ? v : std::round(v);
}

inline double toNormalised(const Info& info, double v) noexcept {
    v=sanitise(info,v);
    if(v<=info.min) return 0;
    if(v>=info.max) return 1;
    return info.log ? std::log(v/info.min)/std::log(info.max/info.min) : (v-info.min)/(info.max-info.min);
}

inline double fromNormalised(const Info& info, double u) noexcept {
    if(!(u>0)) return info.min;
    if(u>=1) return info.max;
    const double v = info.log ? info.min*std::pow(info.max/info.min,u) : info.min+u*(info.max-info.min);
    return info.kind==Kind::Float ? v : std::round(v);
}

inline std::size_t indexOfId(std::string_view id) noexcept {
    for(std::size_t i=0;i<kCount;++i) if(kAll[i].id==id) return i;
    return kCount;
}

inline Settings toSettings(const Values& raw) noexcept {
    Values v{};
    for(std::size_t i=0;i<kCount;++i) v[i]=sanitise(kAll[i],raw[i]);
    Settings s;
    for(std::size_t b=0;b<kBands;++b) {
        const auto at=[&](BandField f){ return v[bandIndex(b,f)]; };
        s.bands[b]={static_cast<Type>(static_cast<int>(at(BandField::type))),at(BandField::drive),
                    at(BandField::character),at(BandField::tone),at(BandField::level)};
        s.mix.bandMix[b]=at(BandField::mix)*.01;
        s.mix.solo[b]=at(BandField::solo)>=.5;
        s.mix.bandBypass[b]=at(BandField::bypass)>=.5;
    }
    s.lowHz=v[splitLow];
    s.highHz=v[splitHigh];
    s.inputDb=v[input];
    s.globalDriveDb=v[globalDrive];
    s.mix.globalMix=v[globalMix]*.01;
    s.mix.outputGainDb=v[output];
    s.autoGain=v[autoGain]>=.5;
    s.factor=2<<static_cast<int>(v[quality]);
    s.mix.globalBypass=v[bypass]>=.5;
    s.mix.duckTargetFull=v[duckTarget];
    s.duck={v[duckDepth],v[duckSensitivity],v[duckAttack],v[duckRelease],v[duckSource]>=.5};
    return s;
}

} // namespace contort::params
