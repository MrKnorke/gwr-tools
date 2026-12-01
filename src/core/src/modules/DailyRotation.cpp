#include "DailyRotation.h"

namespace gwr::daily {

size_t Index(std::time_t now, std::time_t epoch, std::time_t period, size_t count)
{
    if (count == 0 || period <= 0) return 0;
    const auto elapsed = now - epoch;
    auto steps = elapsed / period;
    if (elapsed < 0 && elapsed % period != 0) --steps;
    const auto c = static_cast<std::time_t>(count);
    return static_cast<size_t>(((steps % c) + c) % c);
}

std::time_t NextRotation(std::time_t now, std::time_t epoch, std::time_t period)
{
    const auto elapsed = now - epoch;
    auto steps = elapsed / period;
    if (elapsed < 0 && elapsed % period != 0) --steps;
    return epoch + (steps + 1) * period;
}

}
