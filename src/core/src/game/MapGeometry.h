#pragma once

#include <imgui.h>

#include <cstdint>
#include <vector>

// Shared geometry for the map modules (Minimap, Mission Map, World Map); the formulas
// follow GWToolbox++ WorldMapWidget/MissionMapWidget (MIT).
namespace gwr::core::map_geometry {

struct Trapezoid {
    float xtl, xtr, yt, xbl, xbr, yb;
};

// Walkable area of the current map, copied once per map.
const std::vector<Trapezoid>& PathingMap();

// Game coordinates (gwinches) -> world map coordinates of the given map (0 = current).
bool GamePosToWorldMap(float game_x, float game_y, ImVec2* world, uint32_t map_id = 0);
bool WorldMapToGamePos(ImVec2 world, float* game_x, float* game_y, uint32_t map_id = 0);

// Bounds of a map's icon area on the world map.
bool WorldMapBounds(uint32_t map_id, ImVec2* min, ImVec2* max);

enum class AgentKind { Player, Ally, Npc, Enemy, Spirit, Minion, Dead, Item, Gadget, Self, Target };
struct AgentDot {
    uint32_t agent_id;
    float x, y;
    AgentKind kind;
    bool boss;
};

// Every agent of interest on the current map (game thread / render thread).
std::vector<AgentDot> Agents();
ImU32 KindColor(AgentKind kind);

}
