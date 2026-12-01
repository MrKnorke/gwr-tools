#pragma once

#include <Windows.h>

#include <cstdint>
#include <string>

// The few GWCA queries the core itself needs, so only this file and the modules
// include GWCA headers.
namespace gwr::core::game {

HWND WindowHandle();
bool IsMapReady();      // a map is loaded and we are not on a loading screen
bool IsPvP();
bool GameplayAllowed();  // IsMapReady() && !IsPvP()
uint32_t MapId();
bool ShouldDrawOverlay();  // false while the game UI is hidden (Ctrl+Shift+H) or in cinematics
std::string StatusText();  // short text for the settings window footer

}
