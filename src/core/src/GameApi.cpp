#include "GameApi.h"

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameEntities/Map.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/MemoryMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <format>

namespace gwr::core::game {

HWND WindowHandle()
{
    return GW::MemoryMgr::GetGWWindowHandle();
}

bool IsMapReady()
{
    return GW::Map::GetIsMapLoaded() && GW::Map::GetInstanceType() != GW::Constants::InstanceType::Loading &&
           GW::Agents::GetControlledCharacterId() != 0;
}

bool IsPvP()
{
    const auto* info = GW::Map::GetMapInfo();
    return info && info->GetIsPvP();
}

bool GameplayAllowed()
{
    return IsMapReady() && !IsPvP();
}

uint32_t MapId()
{
    return static_cast<uint32_t>(GW::Map::GetMapID());
}

bool ShouldDrawOverlay()
{
    return GW::UI::GetIsUIDrawn() && !GW::UI::GetIsShiftScreenShot() && !GW::Map::GetIsInCinematic();
}

std::string StatusText()
{
    if (!IsMapReady()) return "Loading / character select";
    const auto type = GW::Map::GetInstanceType();
    const char* kind = type == GW::Constants::InstanceType::Outpost ? "Outpost" : "Explorable";
    return std::format("Map {} · {}{}", MapId(), kind, IsPvP() ? " · PvP (gameplay modules paused)" : "");
}

}
