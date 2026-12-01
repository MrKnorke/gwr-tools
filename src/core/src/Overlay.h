#pragma once

#include <Windows.h>

struct IDirect3DDevice9;

namespace gwr::core::overlay {

// Dear ImGui on top of Guild Wars' Direct3D 9 device.
bool Initialize(IDirect3DDevice9* device, HWND window, float scale);
void Shutdown();
[[nodiscard]] bool Ready();

void BeginFrame();
void EndFrame();
void OnDeviceReset();
void ApplyScale(float scale);

// Forwards a window message to ImGui. Returns true when Guild Wars should not see it
// (the mouse is over an overlay window or a text field has keyboard focus).
// While the right mouse button rotates the camera, Guild Wars owns the mouse.
bool HandleMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, bool game_owns_mouse);

}
