// SPDX-License-Identifier: AGPL-3.0-only
#include <catch_amalgamated.hpp>
#include "Transfer.h"
#include <limits>
using namespace contort;

TEST_CASE("Static transfer at silence, extreme drive and character") {
    for (auto type : {Type::Saturation, Type::Overdrive, Type::Distortion, Type::Fuzz})
        for (auto drive : {-36., 0., 60.})
            for (auto c : {0., 50., 100.}) {
                Transfer shape(type, drive, c);
                REQUIRE(std::abs(shape(0)) < 1e-14);
                REQUIRE(shape(std::numeric_limits<double>::quiet_NaN()) == 0);
                for (int i = -128; i <= 128; ++i) {
                    const double x = i / 8.;
                    REQUIRE(std::abs(shape(x)) <= 2.);
                    if (type == Type::Distortion)
                        REQUIRE(shape(x) == -shape(-x));
                }
            }
}
TEST_CASE("Gate and filter states enter the same transfer as the graph") {
    Transfer fuzz(Type::Fuzz, 0, 50), overdrive(Type::Overdrive, 0, 50);
    REQUIRE(fuzz(.1, 0, 0) == 0);
    REQUIRE(overdrive(.1, .2) > overdrive(.1));
    REQUIRE(fuzz(.1) != -fuzz(-.1));
}

TEST_CASE("Softest distortion and saturated Fuzz agree with direct equations") {
    Transfer soft(Type::Distortion,0,0), fuzz(Type::Fuzz,0,70);
    double error=0;
    for(int n=-6400;n<=6400;++n) {
        const double x=n*.01;
        error=std::max(error,std::abs(soft(x)-x/std::pow(1+x*x,.5)));
        error=std::max(error,std::abs(fuzz(x)-(std::tanh(12*x+.84)-std::tanh(.84))));
    }
    REQUIRE(error<1.e-14);
}
