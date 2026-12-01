add_library(gwr_ui STATIC
    src/Icons.cpp
    src/Theme.cpp
    src/TileView.cpp
    src/Widgets.cpp)
target_include_directories(gwr_ui PUBLIC include)
target_link_libraries(gwr_ui PUBLIC gwr_common imgui_core)
gwr_target_defaults(gwr_ui)
