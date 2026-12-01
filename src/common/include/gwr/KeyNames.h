#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Key names as typed by the user ("Strg+3", "einfg", "F1", "1 (ZB)", "alt+f4", "#"),
// mapped to physical keys of a German PC keyboard (QWERTZ), the same rules as the
// GWR Hub app. Pure logic, no Win32 calls, unit tested.
namespace gwr::keys {

struct Key {
    uint16_t scan = 0;      // PC set-1 scan code
    bool extended = false;  // needs the E0 prefix (arrows, Ins/Del, right Ctrl/Alt, ...)
    uint8_t vk = 0;         // layout-independent virtual key, 0 = derive from scan at runtime
    bool modifier = false;

    friend bool operator==(const Key&, const Key&) = default;
};

struct Result {
    std::vector<Key> keys;  // modifiers first, then the other keys in typed order
    std::string label;      // normalized display text, e.g. "Strg+3"
    std::string error;      // empty when valid

    [[nodiscard]] bool valid() const { return error.empty() && !keys.empty(); }
};

inline constexpr size_t kMaxKeys = 4;

Result Parse(std::string_view text);

// Lowercase, umlauts spelled out, spaces/dots/dashes/underscores/parentheses removed.
std::string Normalize(std::string_view token);

}
