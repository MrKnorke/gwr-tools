#include "BuiltinModules.h"

#include <map>
#include <string>

namespace gwr::core {

sdk::IModule* CreateBuiltinModule(std::string_view id)
{
    using Factory = sdk::IModule* (*)();
    static const std::map<std::string, Factory, std::less<>> factories = {
        {"clock", CreateClock},       {"instance_timer", CreateInstanceTimer}, {"target_health", CreateTargetHealth},
        {"stopwatch", CreateStopwatch},          {"notes", CreateNotes},
        {"info", CreateInfo},
        {"skillbar", CreateSkillbar},
        {"effect_durations", CreateEffectDurations},
        {"bonds", CreateBonds},
        {"target_info", CreateTargetInfo},
        {"travel", CreateTravel},
        {"pcons", CreatePcons},
        {"builds", CreateBuilds},
        {"hero_builds", CreateHeroBuilds},
        {"hotkeys", CreateHotkeys},
        {"alcohol", CreateAlcohol},
        {"latency", CreateLatency},
        {"vanquish", CreateVanquish},
        {"damage", CreateDamage},
        {"daily_quests", CreateDailyQuests},
        {"chat_commands", CreateChatCommands},
        {"minimap", CreateMinimap},
        {"mission_map", CreateMissionMap},
        {"world_map", CreateWorldMap},
        {"trade", CreateTrade},
        {"market", CreateMarket},
        {"account_inventory", CreateAccountInventory},
        {"texture_recorder", CreateTextureRecorder},
    };
    const auto it = factories.find(id);
    return it == factories.end() ? nullptr : it->second();
}

}
