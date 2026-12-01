// Loads the built healbot plugin the way the core does and checks its exports.
#include <gwr/sdk/Module.h>

#include <catch2/catch_test_macros.hpp>

#include <Windows.h>

#include <filesystem>

TEST_CASE("healbot plugin loads next to gwca.dll and reports the plugin ABI", "[plugin]")
{
    const std::filesystem::path bin = GWR_TEST_BIN_DIR;
    const auto plugin = bin / L"plugins" / L"healbot" / L"gwr_healbot.dll";
    if (!std::filesystem::exists(plugin)) SKIP("plugin not built");

    const HMODULE gwca = LoadLibraryW((bin / L"gwca.dll").c_str());
    REQUIRE(gwca != nullptr);
    const HMODULE dll = LoadLibraryExW(plugin.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    REQUIRE(dll != nullptr);

    const auto abi = reinterpret_cast<GwrPluginAbiFn>(GetProcAddress(dll, "GwrPluginAbi"));
    const auto create = reinterpret_cast<GwrCreateModuleFn>(GetProcAddress(dll, "GwrCreateModule"));
    REQUIRE(abi != nullptr);
    REQUIRE(create != nullptr);
    CHECK(abi() == gwr::sdk::kAbiVersion);
    CHECK(create(nullptr) == nullptr);  // refuses to start without a host

    FreeLibrary(dll);
    FreeLibrary(gwca);
}
