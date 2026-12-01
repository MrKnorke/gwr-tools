add_library(gwr_healbot_logic STATIC
    src/HealbotLayout.cpp
    src/HealbotPresets.cpp)
target_include_directories(gwr_healbot_logic PUBLIC src)
target_link_libraries(gwr_healbot_logic PUBLIC gwr_common)
gwr_target_defaults(gwr_healbot_logic)

add_library(gwr_healbot SHARED
    src/Healbot.cpp
    src/KeySender.cpp
    src/Party.cpp)
target_link_libraries(gwr_healbot PRIVATE gwr_healbot_logic gwr_sdk gwr_ui gwca)
gwr_target_defaults(gwr_healbot)

set(HEALBOT_OUT "${GWR_BIN_DIR}/plugins/healbot")
set_target_properties(gwr_healbot PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${HEALBOT_OUT}")
foreach(cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(gwr_healbot PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${cfg} "${HEALBOT_OUT}")
endforeach()
add_custom_command(TARGET gwr_healbot POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/plugin.json" "${HEALBOT_OUT}/plugin.json")
