include_guard(GLOBAL)
include(FetchContent)

set(FETCHCONTENT_QUIET ON)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

# --- Dear ImGui -------------------------------------------------------------
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.93.1
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL)

# --- glaze (compile-time reflected JSON) ------------------------------------
FetchContent_Declare(glaze
    GIT_REPOSITORY https://github.com/stephenberry/glaze.git
    GIT_TAG        v9.1.0
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL
    SYSTEM)

FetchContent_MakeAvailable(imgui glaze)

# Static libraries: the launcher (D3D11), the injected core (D3D9) and every plugin
# link their own copy; plugins draw into the core's context via SetCurrentContext.
add_library(imgui_core STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
target_include_directories(imgui_core SYSTEM PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/misc/cpp)
target_compile_definitions(imgui_core PUBLIC
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    IMGUI_DEFINE_MATH_OPERATORS)
set_target_properties(imgui_core PROPERTIES FOLDER "ThirdParty")

add_library(imgui_win32 STATIC ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp)
target_include_directories(imgui_win32 SYSTEM PUBLIC ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui_win32 PUBLIC imgui_core dwmapi)
set_target_properties(imgui_win32 PROPERTIES FOLDER "ThirdParty")

add_library(imgui_dx11 STATIC ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp)
target_link_libraries(imgui_dx11 PUBLIC imgui_win32 d3d11 dxgi d3dcompiler)
set_target_properties(imgui_dx11 PROPERTIES FOLDER "ThirdParty")

add_library(imgui_dx9 STATIC ${imgui_SOURCE_DIR}/backends/imgui_impl_dx9.cpp)
target_link_libraries(imgui_dx9 PUBLIC imgui_win32 d3d9)
set_target_properties(imgui_dx9 PROPERTIES FOLDER "ThirdParty")

# --- GWCA (prebuilt, the source is not public; see third_party/gwca/VERSION.txt) ---
set(GWCA_DIR "${PROJECT_SOURCE_DIR}/third_party/gwca")
add_library(gwca SHARED IMPORTED GLOBAL)
set_target_properties(gwca PROPERTIES
    IMPORTED_IMPLIB "${GWCA_DIR}/lib/gwca.lib"
    IMPORTED_LOCATION "${GWCA_DIR}/bin/gwca.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${GWCA_DIR}/include"
    # GWCA's headers assume these are already included (GWToolbox uses a PCH for that).
    INTERFACE_PRECOMPILE_HEADERS "<Windows.h>;<cstdint>;<cstddef>;<functional>;<string>;<vector>;<array>;<map>;<unordered_map>;<algorithm>;<d3d9.h>")

# --- Catch2 (tests only) ------------------------------------------------------
if(GWR_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.16.1
        GIT_SHALLOW    TRUE
        EXCLUDE_FROM_ALL
        SYSTEM)
    FetchContent_MakeAvailable(Catch2)
endif()
