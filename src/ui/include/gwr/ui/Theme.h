#pragma once

#include <imgui.h>

namespace gwr::ui {

// Design tokens shared by the launcher and the in-game overlay (dark glass with a
// Guild Wars gold accent, same palette as the GWR Hub app).
namespace color {
inline constexpr ImU32 Background = IM_COL32(0x12, 0x13, 0x17, 0xFF);
inline constexpr ImU32 Surface = IM_COL32(0x1A, 0x1C, 0x22, 0xFF);
inline constexpr ImU32 SurfaceRaised = IM_COL32(0x23, 0x26, 0x2E, 0xFF);
inline constexpr ImU32 SurfaceHover = IM_COL32(0x2B, 0x2E, 0x38, 0xFF);
inline constexpr ImU32 Hairline = IM_COL32(0x34, 0x37, 0x41, 0xFF);
inline constexpr ImU32 Text = IM_COL32(0xF5, 0xF3, 0xEE, 0xFF);
inline constexpr ImU32 TextSecondary = IM_COL32(0xA8, 0xA4, 0x9B, 0xFF);
inline constexpr ImU32 TextMuted = IM_COL32(0x74, 0x72, 0x6C, 0xFF);
inline constexpr ImU32 Accent = IM_COL32(0xE3, 0xB3, 0x41, 0xFF);
inline constexpr ImU32 AccentHover = IM_COL32(0xF0, 0xC5, 0x5A, 0xFF);
inline constexpr ImU32 AccentSoft = IM_COL32(0xE3, 0xB3, 0x41, 0x2E);
inline constexpr ImU32 OnAccent = IM_COL32(0x1A, 0x14, 0x06, 0xFF);
inline constexpr ImU32 Success = IM_COL32(0x30, 0xC4, 0x63, 0xFF);
inline constexpr ImU32 Warning = IM_COL32(0xF5, 0x9E, 0x0B, 0xFF);
inline constexpr ImU32 Error = IM_COL32(0xFF, 0x6B, 0x5E, 0xFF);
inline constexpr ImU32 Info = IM_COL32(0x3B, 0x82, 0xF6, 0xFF);
}

struct Fonts {
    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
};

inline constexpr float kFontSize = 15.0f;
inline constexpr float kFontSizeSmall = 13.0f;
inline constexpr float kFontSizeTitle = 20.0f;

// Loads Segoe UI (regular + semibold) from the Windows font folder, falls back to
// the ImGui default font. Call before the first frame.
Fonts LoadFonts(ImGuiIO& io);
const Fonts& GetFonts();
void SetFonts(const Fonts& fonts);

// Applies the GWR style. alpha < 1 makes window backgrounds translucent (in game).
void ApplyStyle(float scale, float background_alpha = 1.0f);

ImVec4 ToVec4(ImU32 c);
ImU32 WithAlpha(ImU32 c, float alpha);

}
