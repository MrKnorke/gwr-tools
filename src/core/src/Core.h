#pragma once

#include <Windows.h>

#include <string_view>

namespace gwr::core {

class ModuleManager;

// Called from DllMain: starts the worker thread that brings everything up.
void Start(HMODULE self);

// Called from the exported GwrUnload (launcher "Unload" button) or the settings
// window. Returns immediately; the worker thread tears down and frees the dll.
void RequestUnload();

ModuleManager& Modules();

void OpenSettings(std::string_view module_id = {});
void ToggleBar();
[[nodiscard]] bool BarOpen();
void SetBarOpen(bool open);

}
