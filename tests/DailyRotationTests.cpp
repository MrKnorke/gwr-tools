#include <DailyRotation.h>

#include <catch2/catch_test_macros.hpp>

using namespace gwr::daily;

TEST_CASE("daily rotation starts at the epoch and steps once a day")
{
    CHECK(Index(kZaishenBountyEpoch, kZaishenBountyEpoch, kDay, 66) == 0);
    CHECK(Index(kZaishenBountyEpoch + kDay - 1, kZaishenBountyEpoch, kDay, 66) == 0);
    CHECK(Index(kZaishenBountyEpoch + kDay, kZaishenBountyEpoch, kDay, 66) == 1);
    CHECK(Index(kZaishenBountyEpoch + 66 * kDay, kZaishenBountyEpoch, kDay, 66) == 0);
    CHECK(Index(kZaishenBountyEpoch - 1, kZaishenBountyEpoch, kDay, 66) == 65);
}

TEST_CASE("next rotation is the following period boundary")
{
    CHECK(NextRotation(kNicholasEpoch, kNicholasEpoch, kWeek) == kNicholasEpoch + kWeek);
    CHECK(NextRotation(kNicholasEpoch + 10, kNicholasEpoch, kWeek) == kNicholasEpoch + kWeek);
    CHECK(NextRotation(kNicholasEpoch + kWeek, kNicholasEpoch, kWeek) == kNicholasEpoch + 2 * kWeek);
}
