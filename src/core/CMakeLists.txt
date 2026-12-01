add_library(gwr_core SHARED
    src/dllmain.cpp
    src/Core.cpp
    src/GameApi.cpp
    src/ModuleManager.cpp
    src/Overlay.cpp
    src/TopBar.cpp
    src/SettingsWindow.cpp
    src/Toasts.cpp
    src/modules/BuiltinModules.cpp
    src/modules/Clock.cpp
    src/modules/Info.cpp
    src/modules/InstanceTimer.cpp
    src/modules/Notes.cpp
    src/modules/Stopwatch.cpp
    src/modules/TargetHealth.cpp
    src/modules/Skillbar.cpp
    src/modules/EffectDurations.cpp
    src/modules/Bonds.cpp
    src/modules/TargetInfo.cpp
    src/modules/Travel.cpp
    src/modules/Pcons.cpp
    src/modules/Builds.cpp
    src/modules/HeroBuilds.cpp
    src/modules/Hotkeys.cpp
    src/modules/Alcohol.cpp
    src/modules/Latency.cpp
    src/modules/Vanquish.cpp
    src/modules/Damage.cpp
    src/modules/DailyQuests.cpp
    src/modules/ChatCommands.cpp
    src/modules/Minimap.cpp
    src/modules/MissionMap.cpp
    src/modules/WorldMap.cpp
    src/modules/Trade.cpp
    src/modules/Market.cpp
    src/modules/AccountInventory.cpp
    src/modules/TextureRecorder.cpp
    src/game/GameText.cpp
    src/game/GameUtil.cpp
    src/game/PartyWindow.cpp
    src/game/BuildLoader.cpp
    src/game/MapGeometry.cpp
    src/game/WikiCache.cpp)
target_include_directories(gwr_core PRIVATE src)
target_link_libraries(gwr_core PRIVATE gwr_core_logic gwr_common gwr_ui gwr_sdk imgui_dx9 gwca delayimp winmm winhttp)
# gwca.dll is loaded by Core.cpp from the install folder before the first GWCA call.
target_link_options(gwr_core PRIVATE /DELAYLOAD:gwca.dll)
gwr_target_defaults(gwr_core)

add_custom_command(TARGET gwr_core POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${GWCA_DIR}/bin/gwca.dll" "${GWR_BIN_DIR}/gwca.dll")

# Game-independent logic of the built-in modules, shared with the unit tests.
add_library(gwr_core_logic STATIC src/modules/StopwatchLogic.cpp src/modules/PreventionLogic.cpp src/modules/DailyRotation.cpp src/game/WikiParse.cpp src/game/WebSocket.cpp src/game/Http.cpp src/game/TexmodHash.cpp)
target_link_libraries(gwr_core_logic PUBLIC glaze::glaze)
target_link_libraries(gwr_core_logic PUBLIC gwr_common winhttp)
target_include_directories(gwr_core_logic PUBLIC src/modules src/game)
gwr_target_defaults(gwr_core_logic)
