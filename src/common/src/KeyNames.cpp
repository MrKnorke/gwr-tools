#include <gwr/KeyNames.h>

#include <gwr/TextUtil.h>

#include <Windows.h>

#include <algorithm>
#include <format>
#include <regex>
#include <unordered_map>

namespace gwr::keys {

namespace {

struct Entry {
    Key key;
    Key modifier;  // Shift/AltGr layer of a character, scan == 0 when none
    std::string label;
};

constexpr Key K(uint16_t scan, uint8_t vk = 0, bool ext = false, bool mod = false)
{
    return Key{scan, ext, vk, mod};
}

constexpr Key kNone{};
constexpr Key kCtrl = K(0x1D, VK_LCONTROL, false, true);
constexpr Key kCtrlR = K(0x1D, VK_RCONTROL, true, true);
constexpr Key kShift = K(0x2A, VK_LSHIFT, false, true);
constexpr Key kShiftR = K(0x36, VK_RSHIFT, false, true);
constexpr Key kAlt = K(0x38, VK_LMENU, false, true);
constexpr Key kAltGr = K(0x38, VK_RMENU, true, true);
constexpr Key kWin = K(0x5B, VK_LWIN, true, true);

// German QWERTZ: physical key positions as set-1 scan codes.
constexpr Key kKeyCircumflex = K(0x29);  // ^ °
constexpr Key kKeySharpS = K(0x0C);      // ß ? \  .
constexpr Key kKeyAcute = K(0x0D);       // ´ `
constexpr Key kKeyUe = K(0x1A);
constexpr Key kKeyPlus = K(0x1B);        // + * ~
constexpr Key kKeyOe = K(0x27);
constexpr Key kKeyAe = K(0x28);
constexpr Key kKeyHash = K(0x2B);        // # '
constexpr Key kKeyLess = K(0x56);        // < > |
constexpr Key kKeyComma = K(0x33);
constexpr Key kKeyPeriod = K(0x34);
constexpr Key kKeyMinus = K(0x35);

Key Letter(char upper)
{
    static const std::unordered_map<char, uint16_t> scans = {
        {'Q', 0x10}, {'W', 0x11}, {'E', 0x12}, {'R', 0x13}, {'T', 0x14}, {'Z', 0x15}, {'U', 0x16},
        {'I', 0x17}, {'O', 0x18}, {'P', 0x19}, {'A', 0x1E}, {'S', 0x1F}, {'D', 0x20}, {'F', 0x21},
        {'G', 0x22}, {'H', 0x23}, {'J', 0x24}, {'K', 0x25}, {'L', 0x26}, {'Y', 0x2C}, {'X', 0x2D},
        {'C', 0x2E}, {'V', 0x2F}, {'B', 0x30}, {'N', 0x31}, {'M', 0x32}};
    return K(scans.at(upper), static_cast<uint8_t>(upper));
}

Key Digit(int d)
{
    return K(static_cast<uint16_t>(d == 0 ? 0x0B : 0x01 + d), static_cast<uint8_t>('0' + d));
}

struct Tables {
    std::unordered_map<char32_t, Entry> chars;
    std::unordered_map<std::string, Entry> names;

    void Chr(char32_t c, Key key, Key modifier, std::string label) { chars[c] = Entry{key, modifier, std::move(label)}; }

    void Add(Key key, std::string label, std::initializer_list<std::string_view> aliases)
    {
        for (const auto a : aliases) names[std::string(a)] = Entry{key, kNone, label};
    }

    void Word(char32_t c, std::initializer_list<std::string_view> aliases)
    {
        const auto& entry = chars.at(c);
        for (const auto a : aliases) names[std::string(a)] = entry;
    }

    Tables()
    {
        for (char c = 'a'; c <= 'z'; ++c) {
            const char upper = static_cast<char>(c - 'a' + 'A');
            Chr(static_cast<char32_t>(c), Letter(upper), kNone, std::string(1, upper));
            Chr(static_cast<char32_t>(upper), Letter(upper), kNone, std::string(1, upper));
        }
        for (int d = 0; d <= 9; ++d) Chr(static_cast<char32_t>('0' + d), Digit(d), kNone, std::to_string(d));

        Chr(U'ü', kKeyUe, kNone, "Ü");
        Chr(U'Ü', kKeyUe, kNone, "Ü");
        Chr(U'ö', kKeyOe, kNone, "Ö");
        Chr(U'Ö', kKeyOe, kNone, "Ö");
        Chr(U'ä', kKeyAe, kNone, "Ä");
        Chr(U'Ä', kKeyAe, kNone, "Ä");
        Chr(U'ß', kKeySharpS, kNone, "ß");
        Chr(U'^', kKeyCircumflex, kNone, "^");
        Chr(U'´', kKeyAcute, kNone, "´");
        Chr(U'+', kKeyPlus, kNone, "+");
        Chr(U'#', kKeyHash, kNone, "#");
        Chr(U'<', kKeyLess, kNone, "<");
        Chr(U',', kKeyComma, kNone, ",");
        Chr(U'.', kKeyPeriod, kNone, ".");
        Chr(U'-', kKeyMinus, kNone, "-");

        constexpr std::u32string_view shift_digits = U"=!\"§$%&/()";
        for (int d = 0; d <= 9; ++d) Chr(shift_digits[static_cast<size_t>(d)], Digit(d), kShift, Narrow1(shift_digits[static_cast<size_t>(d)]));
        Chr(U'°', kKeyCircumflex, kShift, "°");
        Chr(U'?', kKeySharpS, kShift, "?");
        Chr(U'`', kKeyAcute, kShift, "`");
        Chr(U'*', kKeyPlus, kShift, "*");
        Chr(U'\'', kKeyHash, kShift, "'");
        Chr(U'>', kKeyLess, kShift, ">");
        Chr(U';', kKeyComma, kShift, ";");
        Chr(U':', kKeyPeriod, kShift, ":");
        Chr(U'_', kKeyMinus, kShift, "_");

        Chr(U'²', Digit(2), kAltGr, "²");
        Chr(U'³', Digit(3), kAltGr, "³");
        Chr(U'{', Digit(7), kAltGr, "{");
        Chr(U'[', Digit(8), kAltGr, "[");
        Chr(U']', Digit(9), kAltGr, "]");
        Chr(U'}', Digit(0), kAltGr, "}");
        Chr(U'\\', kKeySharpS, kAltGr, "\\");
        Chr(U'~', kKeyPlus, kAltGr, "~");
        Chr(U'|', kKeyLess, kAltGr, "|");
        Chr(U'@', Letter('Q'), kAltGr, "@");
        Chr(U'€', Letter('E'), kAltGr, "€");
        Chr(U'µ', Letter('M'), kAltGr, "µ");

        Add(kCtrl, "Strg", {"strg", "steuerung", "strglinks", "lstrg"});
        Add(kCtrl, "Ctrl", {"ctrl", "control", "ctl", "lctrl", "ctrlleft", "leftctrl"});
        Add(kCtrlR, "Strg R", {"strgrechts", "rstrg"});
        Add(kCtrlR, "Ctrl R", {"rctrl", "ctrlright", "rightctrl"});
        Add(kAlt, "Alt", {"alt", "lalt", "altleft", "altlinks"});
        Add(kAltGr, "AltGr", {"altgr", "ralt", "altright", "altrechts"});
        Add(kShift, "Shift", {"shift", "lshift", "shiftleft", "leftshift"});
        Add(kShift, "Umsch", {"umschalt", "umsch", "umschalttaste", "hochstelltaste"});
        Add(kShiftR, "Shift R", {"rshift", "shiftright", "rightshift", "shiftrechts"});
        Add(kWin, "Win", {"win", "windows", "windowstaste", "super", "meta", "cmd"});
        Add(K(0x3A, VK_CAPITAL), "Caps", {"capslock", "caps"});
        Add(K(0x3A, VK_CAPITAL), "Feststell", {"feststell", "feststelltaste", "fest"});

        Add(K(0x52, VK_INSERT, true), "Einfg", {"einfg", "einfuegen", "einf"});
        Add(K(0x52, VK_INSERT, true), "Ins", {"insert", "ins"});
        Add(K(0x53, VK_DELETE, true), "Entf", {"entf", "entfernen"});
        Add(K(0x53, VK_DELETE, true), "Del", {"delete", "del", "forwarddelete"});
        Add(K(0x47, VK_HOME, true), "Pos1", {"pos1"});
        Add(K(0x47, VK_HOME, true), "Home", {"home"});
        Add(K(0x4F, VK_END, true), "Ende", {"ende"});
        Add(K(0x4F, VK_END, true), "End", {"end"});
        Add(K(0x49, VK_PRIOR, true), "Bild↑", {"bildauf", "bildhoch", "bildrauf", "bildoben"});
        Add(K(0x49, VK_PRIOR, true), "PgUp", {"pageup", "pgup", "pup"});
        Add(K(0x51, VK_NEXT, true), "Bild↓", {"bildab", "bildrunter", "bildunten"});
        Add(K(0x51, VK_NEXT, true), "PgDn", {"pagedown", "pgdn", "pgdown", "pdown"});
        Add(K(0x48, VK_UP, true), "↑", {"hoch", "oben", "pfeilhoch", "pfeiloben", "pfeilauf", "up", "arrowup", "uparrow", "nachoben"});
        Add(K(0x50, VK_DOWN, true), "↓", {"runter", "unten", "pfeilrunter", "pfeilunten", "pfeilab", "down", "arrowdown", "downarrow", "nachunten"});
        Add(K(0x4B, VK_LEFT, true), "←", {"links", "pfeillinks", "left", "arrowleft", "leftarrow", "nachlinks"});
        Add(K(0x4D, VK_RIGHT, true), "→", {"rechts", "pfeilrechts", "right", "arrowright", "rightarrow", "nachrechts"});
        Add(K(0x01, VK_ESCAPE), "Esc", {"esc", "escape"});
        Add(K(0x1C, VK_RETURN), "Enter", {"enter", "eingabe", "eingabetaste", "return", "ret"});
        Add(K(0x0F, VK_TAB), "Tab", {"tab", "tabulator", "tabtaste"});
        Add(K(0x39, VK_SPACE), "Leer", {"leer", "leertaste", "leerzeichen"});
        Add(K(0x39, VK_SPACE), "Space", {"space", "spacebar", "spc"});
        Add(K(0x0E, VK_BACK), "Rück", {"rueck", "ruecktaste", "rueckschritt"});
        Add(K(0x0E, VK_BACK), "Bksp", {"backspace", "bksp", "bs"});
        Add(K(0x37, VK_SNAPSHOT, true), "Druck", {"druck", "drucken", "drucktaste"});
        Add(K(0x37, VK_SNAPSHOT, true), "PrtSc", {"print", "printscreen", "prtsc", "prtscr", "prntscr", "sysrq"});
        Add(K(0x45, VK_PAUSE), "Pause", {"pause", "break", "unterbrechen"});
        Add(K(0x46, VK_SCROLL), "Rollen", {"rollen", "rollentaste"});
        Add(K(0x46, VK_SCROLL), "ScrLk", {"scrolllock", "scroll", "scrlk"});
        Add(K(0x45, VK_NUMLOCK, true), "Num", {"num", "numlock", "numlk"});
        Add(K(0x5D, VK_APPS, true), "Menü", {"menue", "kontext", "kontextmenue", "anwendung"});
        Add(K(0x5D, VK_APPS, true), "Menu", {"menu", "apps", "contextmenu"});

        Word(U'ü', {"ue", "uumlaut"});
        Word(U'ö', {"oe", "oumlaut"});
        Word(U'ä', {"ae", "aumlaut"});
        Word(U'ß', {"ss", "sz", "eszett", "scharfess", "scharfes"});
        Word(U'^', {"zirkumflex", "caret", "dach", "dachtaste"});
        Word(U'°', {"grad", "degree"});
        Word(U'´', {"akut", "acute", "akzent"});
        Word(U'`', {"gravis", "grave", "backtick"});
        Word(U'+', {"plus"});
        Word(U'*', {"stern", "star", "asterisk", "mal"});
        Word(U'~', {"tilde"});
        Word(U'#', {"raute", "rautetaste", "hash", "pound"});
        Word(U'\'', {"apostroph", "apostrophe", "quote"});
        Word(U'<', {"kleiner", "kleinerals", "less", "lessthan"});
        Word(U'>', {"groesser", "groesserals", "greater", "greaterthan"});
        Word(U'|', {"pipe", "senkrechtstrich"});
        Word(U'-', {"minus", "bindestrich"});
        Word(U'_', {"unterstrich", "underscore"});
        Word(U',', {"komma", "comma"});
        Word(U';', {"semikolon", "semicolon", "strichpunkt"});
        Word(U'.', {"punkt", "period", "dot"});
        Word(U':', {"doppelpunkt", "colon"});
        Word(U'!', {"ausrufezeichen", "exclamation"});
        Word(U'"', {"anfuehrungszeichen", "doublequote"});
        Word(U'§', {"paragraph", "paragraf"});
        Word(U'$', {"dollar"});
        Word(U'%', {"prozent", "percent"});
        Word(U'&', {"ampersand", "kaufmannsund"});
        Word(U'/', {"slash", "schraegstrich"});
        Word(U'\\', {"backslash"});
        Word(U'(', {"klammerauf", "rundeklammerauf"});
        Word(U')', {"klammerzu", "rundeklammerzu"});
        Word(U'=', {"gleich", "equals", "equal"});
        Word(U'?', {"fragezeichen", "question"});
        Word(U'[', {"eckigeklammerauf", "leftbracket"});
        Word(U']', {"eckigeklammerzu", "rightbracket"});
        Word(U'{', {"geschweifteklammerauf", "leftbrace"});
        Word(U'}', {"geschweifteklammerzu", "rightbrace"});
        Word(U'@', {"at", "klammeraffe"});
        Word(U'€', {"euro"});
        Word(U'²', {"hoch2"});
        Word(U'³', {"hoch3"});
        Word(U'µ', {"mikro", "micro"});

        constexpr uint16_t f_scans[12] = {0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58};
        for (int i = 1; i <= 12; ++i) {
            const auto name = std::format("f{}", i);
            Add(K(f_scans[i - 1], static_cast<uint8_t>(VK_F1 + i - 1)), std::format("F{}", i), {name});
        }

        constexpr uint16_t numpad_scans[10] = {0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49};
        for (int i = 0; i <= 9; ++i) {
            const Key key = K(numpad_scans[i], static_cast<uint8_t>(VK_NUMPAD0 + i));
            const std::string names1[] = {std::format("num{}", i), std::format("numpad{}", i), std::format("kp{}", i), std::format("nb{}", i)};
            const std::string names2[] = {std::format("{}zb", i), std::format("zb{}", i), std::format("ziffernblock{}", i), std::format("zehnerblock{}", i), std::format("{}zehnertastatur", i)};
            for (const auto& n : names1) names[n] = Entry{key, kNone, std::format("Num{}", i)};
            for (const auto& n : names2) names[n] = Entry{key, kNone, std::format("{} (ZB)", i)};
        }
        const Key num_enter = K(0x1C, VK_RETURN, true);
        const Key num_dot = K(0x53, VK_DECIMAL);
        const Key num_mul = K(0x37, VK_MULTIPLY);
        const Key num_div = K(0x35, VK_DIVIDE, true);
        const Key num_add = K(0x4E, VK_ADD);
        const Key num_sub = K(0x4A, VK_SUBTRACT);
        Add(num_enter, "Enter (ZB)", {"enterzb", "eingabezb"});
        Add(num_dot, ", (ZB)", {"kommazb", ",zb"});
        Add(num_mul, "* (ZB)", {"*zb"});
        Add(num_div, "/ (ZB)", {"/zb"});
        Add(num_add, "+ (ZB)", {"pluszb"});
        Add(num_sub, "- (ZB)", {"minuszb"});
        Add(num_add, "Num+", {"numplus", "numpadplus", "numadd", "numpadadd", "kpplus"});
        Add(num_sub, "Num-", {"numminus", "numpadminus", "numsubtract", "kpminus"});
        Add(num_mul, "Num*", {"nummal", "numstern", "nummultiply", "numpadmultiply", "numstar", "kpmultiply"});
        Add(num_div, "Num/", {"numgeteilt", "numdivide", "numpaddivide", "numslash", "kpdivide"});
        Add(num_enter, "NumEnter", {"numenter", "numpadenter", "kpenter"});
        Add(num_dot, "Num,", {"numkomma", "numpunkt", "numdot", "numpaddot", "numdel", "numentf", "kpdot"});
    }

    static std::string Narrow1(char32_t c)
    {
        return text::Narrow(std::wstring(1, static_cast<wchar_t>(c)));
    }
};

const Tables& GetTables()
{
    static const Tables tables;
    return tables;
}

// Decodes a UTF-8 string that holds exactly one code point; 0 otherwise.
char32_t SingleCodePoint(std::string_view s)
{
    const auto w = text::Widen(s);
    if (w.size() != 1) return 0;
    return static_cast<char32_t>(w[0]);
}

const Entry* Lookup(std::string_view token)
{
    const auto& t = GetTables();
    if (const char32_t c = SingleCodePoint(token)) {
        if (const auto it = t.chars.find(c); it != t.chars.end()) return &it->second;
    }
    if (const auto it = t.names.find(Normalize(token)); it != t.names.end()) return &it->second;
    return nullptr;
}

Result Error(std::string message)
{
    Result r;
    r.error = std::move(message);
    return r;
}

void AddOnce(std::vector<Key>& list, const Key& key)
{
    if (std::ranges::find(list, key) == list.end()) list.push_back(key);
}

}

std::string Normalize(std::string_view token)
{
    std::string s = text::ToLowerAscii(token);
    const std::pair<std::string_view, std::string_view> umlauts[] = {
        {"ä", "ae"}, {"ö", "oe"}, {"ü", "ue"}, {"Ä", "ae"}, {"Ö", "oe"}, {"Ü", "ue"}, {"ß", "ss"}};
    for (const auto& [from, to] : umlauts) {
        for (size_t pos; (pos = s.find(from)) != std::string::npos;) s.replace(pos, from.size(), to);
    }
    std::erase_if(s, [](char c) { return c == ' ' || c == '.' || c == '-' || c == '_' || c == '\t' || c == '(' || c == ')'; });
    if (s.starts_with("keycode") && s.size() > 7) s.erase(0, 7);
    return s;
}

Result Parse(std::string_view text_in)
{
    std::string input(text::Trim(text_in));
    if (input.empty()) return Error("Type a key name, e.g. Einfg, Entf or Strg+C");

    input = std::regex_replace(input, std::regex(R"(\+\s*\(\s*[zZ][bB]\s*\))"), "pluszb");
    input = std::regex_replace(input, std::regex(R"(\b[nN][uU][mM]\s*\+(?=\s*(\+|$)))"), "numplus");
    if (input == "+") input = "plus";
    else if (input.ends_with("++")) input = input.substr(0, input.size() - 1) + "plus";

    std::vector<std::string> parts;
    for (size_t start = 0;;) {
        const auto pos = input.find('+', start);
        parts.emplace_back(input.substr(start, pos == std::string::npos ? std::string::npos : pos - start));
        if (pos == std::string::npos) break;
        start = pos + 1;
    }
    if (parts.size() > kMaxKeys) return Error(std::format("At most {} keys per shortcut", kMaxKeys));

    std::vector<Key> modifiers;
    std::vector<Key> others;
    std::vector<Key> typed;
    std::string label;
    for (const auto& part : parts) {
        const auto token = std::string(text::Trim(part));
        if (token.empty()) return Error("Missing key around \"+\"");
        const Entry* entry = Lookup(token);
        if (!entry) return Error(std::format("Unknown key: \"{}\"", token));
        if (std::ranges::find(typed, entry->key) != typed.end()) return Error(std::format("\"{}\" is used twice", token));
        typed.push_back(entry->key);
        if (entry->modifier.scan != 0) AddOnce(modifiers, entry->modifier);
        AddOnce(entry->key.modifier ? modifiers : others, entry->key);
        if (!label.empty()) label += '+';
        label += entry->label;
    }

    if (modifiers.size() + others.size() > kMaxKeys) return Error(std::format("At most {} keys per shortcut", kMaxKeys));
    Result r;
    r.keys = std::move(modifiers);
    r.keys.insert(r.keys.end(), others.begin(), others.end());
    r.label = std::move(label);
    return r;
}

}
