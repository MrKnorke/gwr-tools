// Countdown / stopwatch behavior, matching the GWR Hub app's OverlayTimer.
#include <StopwatchLogic.h>

#include <catch2/catch_test_macros.hpp>

using namespace gwr::stopwatch;

TEST_CASE("countdown runs, pauses and finishes once")
{
    Timer t(Mode::Countdown, 60'000);
    CHECK(t.DisplayText(0) == "01:00");
    t.Start(1'000);
    CHECK(t.DisplayText(1'500) == "01:00");  // 59.5 s left rounds up
    CHECK(t.DisplayText(2'000) == "00:59");
    t.Pause(31'000);
    CHECK(t.GetState() == State::Paused);
    CHECK(t.DisplayText(99'000) == "00:30");
    t.Start(100'000);
    CHECK_FALSE(t.Tick(129'999));
    CHECK(t.Tick(130'000));
    CHECK_FALSE(t.Tick(131'000));
    CHECK(t.GetState() == State::Finished);
    CHECK(t.DisplayText(131'000) == "00:00");
}

TEST_CASE("adjusting a running countdown changes the remaining time")
{
    Timer t(Mode::Countdown, 60'000);
    t.Start(0);
    t.Adjust(60'000, 30'000);
    CHECK(t.RemainingMs(30'000) == 90'000);
    CHECK(t.DurationMs() == 90'000);
    t.Adjust(-120'000, 30'000);
    CHECK(t.RemainingMs(30'000) == kMinDurationMs);
}

TEST_CASE("idle adjust changes the duration within limits")
{
    Timer t(Mode::Countdown, 30'000);
    t.Adjust(-60'000, 0);
    CHECK(t.DurationMs() == kMinDurationMs);
    t.SetDuration(kMaxDurationMs + 5'000);
    CHECK(t.DurationMs() == kMaxDurationMs);
}

TEST_CASE("stopwatch counts up and ignores adjust")
{
    Timer t(Mode::Stopwatch, 60'000);
    t.Start(0);
    CHECK(t.DisplayText(61'900) == "01:01");
    t.Adjust(60'000, 61'900);
    CHECK(t.DisplayText(61'900) == "01:01");
    CHECK(t.Progress(90'000) == 0.5f);
}

TEST_CASE("short labels for presets")
{
    CHECK(ShortLabel(30'000) == "30s");
    CHECK(ShortLabel(60'000) == "1m");
    CHECK(ShortLabel(90'000) == "1m30");
}
