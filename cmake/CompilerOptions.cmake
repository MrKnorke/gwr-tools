include_guard(GLOBAL)

add_compile_definitions(
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
    # glaze's float writer uses an x64-only SSE intrinsic; this is an x86 build.
    ZMIJ_USE_SIMD=0
)

function(gwr_target_defaults target)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE)
    target_compile_options(${target} PRIVATE
        /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /bigobj /MP
        /wd4100 /wd4201)
    target_include_directories(${target} PRIVATE "${CMAKE_BINARY_DIR}/generated")
    set_target_properties(${target} PROPERTIES FOLDER "GWR")
endfunction()
