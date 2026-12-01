#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>

// Daily/weekly rotation arithmetic of GWToolbox++ DailyQuestsWindow (MIT). Pure, unit tested.
namespace gwr::daily {

inline constexpr std::time_t kDay = 86400;
inline constexpr std::time_t kWeek = 604800;

// Rotation epochs (unix time of a known first entry).
inline constexpr std::time_t kZaishenBountyEpoch = 1244736000;
inline constexpr std::time_t kZaishenMissionEpoch = 1299168000;
inline constexpr std::time_t kZaishenVanquishEpoch = 1299168000;
inline constexpr std::time_t kZaishenCombatEpoch = 1256227200;
inline constexpr std::time_t kWantedEpoch = 1276012800;
inline constexpr std::time_t kVanguardEpoch = 1299168000;
inline constexpr std::time_t kSandfordEpoch = 1239260400;
inline constexpr std::time_t kNicholasEpoch = 1323097200;
inline constexpr std::time_t kWeeklyBonusEpoch = 1368457200;

size_t Index(std::time_t now, std::time_t epoch, std::time_t period, size_t count);
// Start of the next rotation after `now`.
std::time_t NextRotation(std::time_t now, std::time_t epoch, std::time_t period);

}
