#pragma once

#include <gwr/KeyNames.h>

#include <cstdint>
#include <string>

// A parsed key combination reduced to what a window message carries: one main
// virtual key plus Ctrl/Shift/Alt. Mouse buttons 3-5 are accepted as "Mouse3".."Mouse5".
namespace gwr::keys {

inline constexpr uint32_t kVkMouse3 = 0x04;  // VK_MBUTTON
inline constexpr uint32_t kVkMouse4 = 0x05;  // VK_XBUTTON1
inline constexpr uint32_t kVkMouse5 = 0x06;  // VK_XBUTTON2

struct Combo {
    uint32_t vk = 0;
    bool ctrl = false;
    bool shift = false;
    bool alt = false;

    [[nodiscard]] bool valid() const { return vk != 0; }
    friend bool operator==(const Combo&, const Combo&) = default;
};

Combo ParseCombo(std::string_view text);

// True when `vk` together with the modifier keys held right now matches the combo.
bool Matches(const Combo& combo, uint32_t vk);

// Virtual key of a WM_KEYDOWN/WM_SYSKEYDOWN/mouse message, 0 for anything else.
uint32_t VirtualKeyFromMessage(uint32_t message, uintptr_t wparam);

// Text for the key currently pressed plus held modifiers, e.g. "Strg+F5", in a form ParseCombo accepts.
std::string DescribePressed(uint32_t vk, intptr_t lparam);

}
