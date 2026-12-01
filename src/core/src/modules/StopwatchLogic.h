#pragma once

#include <cstdint>
#include <string>

// Countdown / stopwatch logic ported from the GWR Hub app (OverlayTimer + TimerFormat).
// Pure, time is passed in as milliseconds so it can be unit tested.
namespace gwr::stopwatch {

enum class Mode { Countdown, Stopwatch };
enum class State { Idle, Running, Paused, Finished };

inline constexpr int64_t kMinDurationMs = 1'000;
inline constexpr int64_t kMaxDurationMs = (99LL * 60 + 59) * 1'000;

class Timer {
public:
    explicit Timer(Mode mode = Mode::Countdown, int64_t duration_ms = 60'000);

    static int64_t ClampDuration(int64_t ms);

    [[nodiscard]] Mode GetMode() const { return mode_; }
    [[nodiscard]] State GetState() const { return state_; }
    [[nodiscard]] int64_t DurationMs() const { return duration_ms_; }

    [[nodiscard]] int64_t ElapsedMs(int64_t now) const;
    [[nodiscard]] int64_t RemainingMs(int64_t now) const;
    [[nodiscard]] std::string DisplayText(int64_t now) const;
    // Countdown: remaining fraction. Stopwatch: seconds hand (position within the minute).
    [[nodiscard]] float Progress(int64_t now) const;

    void SetMode(Mode mode);
    void SetDuration(int64_t ms);
    void Start(int64_t now);
    void Pause(int64_t now);
    void Toggle(int64_t now);
    void Restart(int64_t now);
    void Reset();
    // ±-steps; on a running or paused countdown they change the remaining time.
    void Adjust(int64_t delta_ms, int64_t now);
    // Returns true exactly once when a running timer reaches its end.
    bool Tick(int64_t now);

private:
    [[nodiscard]] int64_t CapMs() const;

    Mode mode_;
    State state_ = State::Idle;
    int64_t duration_ms_;
    int64_t accumulated_ms_ = 0;
    int64_t run_start_ms_ = 0;
};

std::string FormatRemaining(int64_t ms);  // rounds up to whole seconds, so 00:00 only shows at the end
std::string FormatElapsed(int64_t ms);
std::string ShortLabel(int64_t ms);        // 30s, 1m, 1m30

}
