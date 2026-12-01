add_library(gwr_sdk INTERFACE)
target_include_directories(gwr_sdk INTERFACE include)
target_link_libraries(gwr_sdk INTERFACE gwr_common imgui_core)
