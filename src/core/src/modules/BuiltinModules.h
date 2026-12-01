#pragma once

#include <gwr/sdk/Module.h>

#include <string_view>

namespace gwr::core {

sdk::IModule* CreateBuiltinModule(std::string_view id);

sdk::IModule* CreateClock();
sdk::IModule* CreateInstanceTimer();
sdk::IModule* CreateTargetHealth();
sdk::IModule* CreateStopwatch();
sdk::IModule* CreateNotes();
sdk::IModule* CreateInfo();
sdk::IModule* CreateSkillbar();
sdk::IModule* CreateEffectDurations();
sdk::IModule* CreateBonds();
sdk::IModule* CreateTargetInfo();
sdk::IModule* CreateTravel();
sdk::IModule* CreatePcons();
sdk::IModule* CreateBuilds();
sdk::IModule* CreateHeroBuilds();
sdk::IModule* CreateHotkeys();
sdk::IModule* CreateAlcohol();
sdk::IModule* CreateLatency();
sdk::IModule* CreateVanquish();
sdk::IModule* CreateDamage();
sdk::IModule* CreateDailyQuests();
sdk::IModule* CreateChatCommands();
sdk::IModule* CreateMinimap();
sdk::IModule* CreateMissionMap();
sdk::IModule* CreateWorldMap();
sdk::IModule* CreateTrade();
sdk::IModule* CreateMarket();
sdk::IModule* CreateAccountInventory();
sdk::IModule* CreateTextureRecorder();

}
