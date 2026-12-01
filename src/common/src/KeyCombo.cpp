#include <gwr/KeyCombo.h>

#include <gwr/TextUtil.h>

#include <Windows.h>

namespace gwr::keys {

Combo ParseCombo(std::string_view input)
{
    Combo combo;
    std::string rest;
    // Mouse buttons are not keyboard keys, so handle them before the key name parser.
    std::string text(text::Trim(input));
    const auto lower = Normalize(text);
    for (const auto& [name, vk] : {std::pair{"mouse3", kVkMouse3}, {"mouse4", kVkMouse4}, {"mouse5", kVkMouse5}, {"mmb", kVkMouse3}}) {
        if (lower.ends_with(name)) {
            combo.vk = vk;
            const auto plus = text.rfind('+');
            text = plus == std::string::npos ? std::string{} : text.substr(0, plus);
            break;
        }
    }
    if (!text.empty()) {
        const auto parsed = Parse(text);
        if (!parsed.valid()) return {};
        for (const auto& k : parsed.keys) {
            if (k.vk == VK_LCONTROL || k.vk == VK_RCONTROL) combo.ctrl = true;
            else if (k.vk == VK_LSHIFT || k.vk == VK_RSHIFT) combo.shift = true;
            else if (k.vk == VK_LMENU || k.vk == VK_RMENU) combo.alt = true;
            else if (!k.modifier) {
                if (combo.vk) return {};  // two main keys
                combo.vk = k.vk ? k.vk : MapVirtualKeyW(k.scan | (k.extended ? 0xE000u : 0u), MAPVK_VSC_TO_VK_EX);
            }
        }
    }
    return combo.vk ? combo : Combo{};
}

bool Matches(const Combo& combo, uint32_t vk)
{
    if (!combo.valid() || vk != combo.vk) return false;
    return (GetKeyState(VK_CONTROL) < 0) == combo.ctrl && (GetKeyState(VK_SHIFT) < 0) == combo.shift &&
           (GetKeyState(VK_MENU) < 0) == combo.alt;
}

uint32_t VirtualKeyFromMessage(uint32_t message, uintptr_t wparam)
{
    switch (message) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: return static_cast<uint32_t>(wparam);
    case WM_MBUTTONDOWN: return kVkMouse3;
    case WM_XBUTTONDOWN: return GET_XBUTTON_WPARAM(wparam) == XBUTTON1 ? kVkMouse4 : kVkMouse5;
    default: return 0;
    }
}

std::string DescribePressed(uint32_t vk, intptr_t lparam)
{
    std::string out;
    if (GetKeyState(VK_CONTROL) < 0 && vk != VK_CONTROL) out += "Strg+";
    if (GetKeyState(VK_SHIFT) < 0 && vk != VK_SHIFT) out += "Shift+";
    if (GetKeyState(VK_MENU) < 0 && vk != VK_MENU) out += "Alt+";
    if (vk == kVkMouse3) return out + "Mouse3";
    if (vk == kVkMouse4) return out + "Mouse4";
    if (vk == kVkMouse5) return out + "Mouse5";
    wchar_t name[64]{};
    if (GetKeyNameTextW(static_cast<LONG>(lparam), name, 64) > 0) return out + text::Narrow(name);
    return out + std::to_string(vk);
}

}
