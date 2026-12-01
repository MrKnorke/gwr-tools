#include "MapGeometry.h"

#include <GWCA/Constants/Constants.h>
#include <GWCA/Context/MapContext.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Map.h>
#include <GWCA/GameEntities/Pathing.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/MapMgr.h>

#include <cmath>

namespace gwr::core::map_geometry {

namespace {
constexpr float kGwinchesPerUnit = 96.0f;
std::vector<Trapezoid> g_traps;
uint32_t g_traps_map = 0xFFFFFFFF;

bool Anchor(uint32_t map_id, ImVec2* mid)
{
    if (map_id == 0) map_id = static_cast<uint32_t>(GW::Map::GetMapID());
    if (map_id != static_cast<uint32_t>(GW::Map::GetMapID())) return false;  // only the current map's game bounds are known
    const auto* ctx = GW::GetMapContext();
    ImVec2 min, max;
    if (!ctx || !WorldMapBounds(map_id, &min, &max)) return false;
    *mid = ImVec2(min.x - ctx->start_pos.x / kGwinchesPerUnit, min.y + ctx->end_pos.y / kGwinchesPerUnit + 1.0f);
    return true;
}
}

const std::vector<Trapezoid>& PathingMap()
{
    const auto map = static_cast<uint32_t>(GW::Map::GetMapID());
    if (map == g_traps_map && !g_traps.empty()) return g_traps;
    g_traps.clear();
    if (!GW::Map::GetIsMapLoaded()) return g_traps;
    const auto* maps = GW::Map::GetPathingMap();
    if (!maps) return g_traps;
    for (const auto& plane : *maps) {
        for (uint32_t i = 0; i < plane.trapezoid_count; ++i) {
            const auto& t = plane.trapezoids[i];
            g_traps.push_back({t.XTL, t.XTR, t.YT, t.XBL, t.XBR, t.YB});
        }
    }
    g_traps_map = map;
    return g_traps;
}

bool WorldMapBounds(uint32_t map_id, ImVec2* min, ImVec2* max)
{
    const auto* info = GW::Map::GetMapInfo(static_cast<GW::Constants::MapID>(map_id));
    if (!info) return false;
    const uint32_t* b = &info->icon_start_x;
    if (*b == 0) b = &info->icon_start_x_dupe;
    *min = ImVec2(static_cast<float>(static_cast<int32_t>(b[0])), static_cast<float>(static_cast<int32_t>(b[1])));
    *max = ImVec2(static_cast<float>(static_cast<int32_t>(b[2])), static_cast<float>(static_cast<int32_t>(b[3])));
    return max->x > min->x && max->y > min->y;
}

bool GamePosToWorldMap(float game_x, float game_y, ImVec2* world, uint32_t map_id)
{
    ImVec2 mid;
    if (!std::isfinite(game_x) || !std::isfinite(game_y) || !Anchor(map_id, &mid)) return false;
    *world = ImVec2(game_x / kGwinchesPerUnit + mid.x, -game_y / kGwinchesPerUnit + mid.y);
    return true;
}

bool WorldMapToGamePos(ImVec2 world, float* game_x, float* game_y, uint32_t map_id)
{
    ImVec2 mid;
    if (!Anchor(map_id, &mid)) return false;
    *game_x = (world.x - mid.x) * kGwinchesPerUnit;
    *game_y = -(world.y - mid.y) * kGwinchesPerUnit;
    return true;
}

std::vector<AgentDot> Agents()
{
    std::vector<AgentDot> out;
    const auto* agents = GW::Agents::GetAgentArray();
    if (!agents) return out;
    const uint32_t me = GW::Agents::GetControlledCharacterId();
    const uint32_t target = GW::Agents::GetTargetId();
    for (const GW::Agent* a : *agents) {
        if (!a) continue;
        AgentDot d{a->agent_id, a->pos.x, a->pos.y, AgentKind::Gadget, false};
        if (const auto* l = a->GetAsAgentLiving()) {
            using A = GW::Constants::Allegiance;
            if (l->GetIsDead()) d.kind = AgentKind::Dead;
            else if (l->IsPlayer()) d.kind = AgentKind::Player;
            else switch (l->allegiance) {
                case A::Enemy: d.kind = AgentKind::Enemy; break;
                case A::Ally_NonAttackable: d.kind = AgentKind::Ally; break;
                case A::Spirit_Pet: d.kind = AgentKind::Spirit; break;
                case A::Minion: d.kind = AgentKind::Minion; break;
                default: d.kind = AgentKind::Npc; break;
                }
            d.boss = (l->type_map & 0x400) != 0;
        }
        else if (a->GetIsItemType()) {
            d.kind = AgentKind::Item;
        }
        if (a->agent_id == me) d.kind = AgentKind::Self;
        else if (a->agent_id == target) d.kind = AgentKind::Target;
        out.push_back(d);
    }
    return out;
}

ImU32 KindColor(AgentKind kind)
{
    switch (kind) {
    case AgentKind::Self: return IM_COL32(255, 255, 255, 255);
    case AgentKind::Target: return IM_COL32(255, 220, 60, 255);
    case AgentKind::Player: return IM_COL32(100, 160, 255, 255);
    case AgentKind::Ally: return IM_COL32(60, 220, 90, 255);
    case AgentKind::Npc: return IM_COL32(150, 230, 150, 255);
    case AgentKind::Enemy: return IM_COL32(240, 60, 50, 255);
    case AgentKind::Spirit: return IM_COL32(90, 200, 220, 255);
    case AgentKind::Minion: return IM_COL32(140, 100, 200, 255);
    case AgentKind::Dead: return IM_COL32(110, 110, 110, 200);
    case AgentKind::Item: return IM_COL32(230, 200, 120, 200);
    case AgentKind::Gadget: return IM_COL32(170, 170, 170, 160);
    }
    return IM_COL32_WHITE;
}

}
