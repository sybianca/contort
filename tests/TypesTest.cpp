// SPDX-License-Identifier: AGPL-3.0-only
#include <catch_amalgamated.hpp>
#include "Types.h"

TEST_CASE("Stereo three-band contract")
{
    static_assert(contort::Bands{}.size() == 3);
    static_assert(contort::Stereo{}.size() == 2);
    REQUIRE(contort::kLatency == 84);
}
