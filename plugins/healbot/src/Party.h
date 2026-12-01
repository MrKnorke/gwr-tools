#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace gwr::healbot::party {

// Agent ids in party window order: each player followed by their heroes, then henchmen.
std::vector<uint32_t> MemberAgentIds();

struct ScreenRect {
    float x, y, w, h;
};

// Screen rectangle of the party window's health bars, if the window is visible.
std::optional<ScreenRect> HealthBarsRect();

enum class Instance { Loading, Outpost, Explorable };
Instance CurrentInstance();

// Must run on the game thread.
void SelectTarget(uint32_t agent_id);
bool UseSkill(int slot_1_to_8, uint32_t agent_id);

}
