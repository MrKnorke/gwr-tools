#include "StopwatchLogic.h"

#include <algorithm>
#include <format>

namespace gwr::stopwatch {

namespace {
std::string MmSs(int64_t total_seconds)
{
    total_seconds = std::min<int64_t>(total_seconds, 99 * 60 + 59);
    return std::format("{:02}:{:02}", total_seconds / 60, total_seconds % 60);
}
}

Timer::Timer(Mode mode, int64_t duration_ms) : mode_(mode), duration_ms_(ClampDuration(duration_ms)) {}

int64_t Timer::ClampDuration(int64_t ms)
{
    return std::clamp(ms, kMinDurationMs, kMaxDurationMs);
}

int64_t Timer::CapMs() const
{
    return mode_ == Mode::Countdown ? duration_ms_ : kMaxDurationMs;
}

int64_t Timer::ElapsedMs(int64_t now) const
{
    switch (state_) {
    case State::Running: return std::clamp(accumulated_ms_ + (now - run_start_ms_), int64_t{0}, CapMs());
    case State::Finished: return CapMs();
    case State::Idle:
    case State::Paused: return accumulated_ms_;
    }
    return accumulated_ms_;
}

int64_t Timer::RemainingMs(int64_t now) const
{
    return std::max<int64_t>(0, CapMs() - ElapsedMs(now));
}

std::string Timer::DisplayText(int64_t now) const
{
    return mode_ == Mode::Countdown ? FormatRemaining(RemainingMs(now)) : FormatElapsed(ElapsedMs(now));
}

float Timer::Progress(int64_t now) const
{
    if (mode_ == Mode::Stopwatch) {
        if (state_ == State::Finished) return 1.0f;
        return static_cast<float>(ElapsedMs(now) % 60'000) / 60'000.0f;
    }
    return std::clamp(static_cast<float>(RemainingMs(now)) / static_cast<float>(duration_ms_), 0.0f, 1.0f);
}

void Timer::SetMode(Mode mode)
{
    if (mode == mode_) return;
    mode_ = mode;
    Reset();
}

void Timer::SetDuration(int64_t ms)
{
    duration_ms_ = ClampDuration(ms);
    if (mode_ == Mode::Countdown) Reset();
}

void Timer::Start(int64_t now)
{
    if (state_ == State::Running) return;
    if (state_ == State::Finished || accumulated_ms_ >= CapMs()) accumulated_ms_ = 0;
    run_start_ms_ = now;
    state_ = State::Running;
}

void Timer::Pause(int64_t now)
{
    if (state_ != State::Running) return;
    if (Tick(now)) return;
    accumulated_ms_ = ElapsedMs(now);
    state_ = State::Paused;
}

void Timer::Toggle(int64_t now)
{
    if (state_ == State::Running) Pause(now);
    else Start(now);
}

void Timer::Restart(int64_t now)
{
    Reset();
    Start(now);
}

void Timer::Reset()
{
    state_ = State::Idle;
    accumulated_ms_ = 0;
    run_start_ms_ = 0;
}

void Timer::Adjust(int64_t delta_ms, int64_t now)
{
    if (mode_ != Mode::Countdown) return;
    if (state_ == State::Idle || state_ == State::Finished || (state_ == State::Running && Tick(now))) {
        SetDuration(duration_ms_ + delta_ms);
        return;
    }
    const int64_t remaining = ClampDuration(RemainingMs(now) + delta_ms);
    if (remaining > duration_ms_) duration_ms_ = remaining;
    accumulated_ms_ = duration_ms_ - remaining;
    if (state_ == State::Running) run_start_ms_ = now;
}

bool Timer::Tick(int64_t now)
{
    if (state_ == State::Running && accumulated_ms_ + (now - run_start_ms_) >= CapMs()) {
        state_ = State::Finished;
        accumulated_ms_ = CapMs();
        return true;
    }
    return false;
}

std::string FormatRemaining(int64_t ms)
{
    return ms <= 0 ? "00:00" : MmSs((ms + 999) / 1000);
}

std::string FormatElapsed(int64_t ms)
{
    return ms <= 0 ? "00:00" : MmSs(ms / 1000);
}

std::string ShortLabel(int64_t ms)
{
    const int64_t total = std::max<int64_t>(0, ms / 1000);
    const int64_t min = total / 60;
    const int64_t sec = total % 60;
    if (min == 0) return std::format("{}s", sec);
    if (sec == 0) return std::format("{}m", min);
    return std::format("{}m{:02}", min, sec);
}

}
