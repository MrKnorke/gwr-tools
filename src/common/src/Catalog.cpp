#include <gwr/Catalog.h>

#include <gwr/Json.h>
#include <gwr/TextUtil.h>

#include <algorithm>
#include <format>
#include <system_error>

namespace gwr {

std::string_view CategoryName(Category c)
{
    switch (c) {
    case Category::Widget: return "Widget";
    case Category::Window: return "Window";
    case Category::Tool: return "Tool";
    case Category::Plugin: return "Plugin";
    }
    return "?";
}

Category ParseCategory(std::string_view s)
{
    const auto lower = text::ToLowerAscii(s);
    if (lower == "widget") return Category::Widget;
    if (lower == "window") return Category::Window;
    if (lower == "tool") return Category::Tool;
    return Category::Plugin;
}

const std::vector<ModuleInfo>& BuiltinModules()
{
    static const std::vector<ModuleInfo> modules = [] {
        std::vector<ModuleInfo> m;
        auto add = [&m](std::string id, std::string name, std::string description, std::string icon, Category category,
                        std::vector<std::string> tags, bool default_enabled, bool gameplay = false) {
            ModuleInfo info;
            info.id = std::move(id);
            info.name = std::move(name);
            info.description = std::move(description);
            info.icon = std::move(icon);
            info.category = category;
            info.tags = std::move(tags);
            info.default_enabled = default_enabled;
            info.gameplay = gameplay;
            m.push_back(std::move(info));
        };
        add("clock", "Clock", "Shows the local time on screen. 12/24 hour format, optional seconds.", "clock",
            Category::Widget, {"time", "uhr", "hud"}, true);
        add("instance_timer", "Instance Timer",
            "Time since you entered the current map or mission, the classic run timer.", "timer", Category::Widget,
            {"timer", "speedrun", "run", "mission", "hud"}, true);
        add("target_health", "Target Health", "Health of your current target in percent, plus absolute HP when known.",
            "heart", Category::Widget, {"hp", "target", "health", "leben", "hud"}, true);
        add("stopwatch", "Countdown & Stopwatch",
            "Manual countdown for buffs and events, or a stopwatch. Presets from 30s to 30m, beep every 30 seconds and at zero. Same as the GWR Hub timer.",
            "stopwatch", Category::Window, {"timer", "countdown", "buff", "event", "hub"}, true);
        add("notes", "Notes", "Your own notes for builds, routes and trade prices. Saved automatically while you type.", "notes",
            Category::Window, {"text", "notizen", "builds", "hub"}, true);
        add("info", "Info", "Map, district, position and target IDs. Handy for builds, guides and bug reports.", "info",
            Category::Tool, {"debug", "map", "position", "id"}, false);
        add("skillbar", "Skillbar", "Recharge timers on your skill bar and colors for how long each skill's effect still lasts, plus an optional effect monitor per skill.",
            "skillbar", Category::Widget, {"recharge", "cooldown", "effects", "toolbox"}, false);
        add("effect_durations", "Effect Durations", "Remaining time written onto the effect icons in the top right, and the vanquish counter on the Hard Mode icon.",
            "effects", Category::Widget, {"buffs", "effects", "vanquish", "toolbox"}, false);
        add("bonds", "Bonds", "Your maintained enchantments and refrains per party member next to the party window. Click to cast, click again to drop.",
            "bond", Category::Widget, {"monk", "ritualist", "paragon", "enchantment", "refrain", "toolbox"}, false, true);
        add("target_info", "Target Info", "Looks up your target on the Guild Wars Wiki: details, skills, drops, armor and notes.", "target",
            Category::Window, {"wiki", "npc", "boss", "drops", "toolbox"}, false);
        add("travel", "Travel", "Travel to any unlocked outpost by search, district choice, favourites, retry when the district is full and the /tp chat command.",
            "globe", Category::Window, {"map", "outpost", "district", "tp", "toolbox"}, false);
        add("pcons", "Pcons", "Keeps the selected consumables (cons, candies, alcohol, lunars, speed boosts) up by using the next one when the effect ends.",
            "potion", Category::Window, {"consumables", "cons", "candy", "toolbox"}, false, true);
        add("builds", "Builds", "Team builds of skill templates: post them in party chat, load them, with optional pcons per build.", "list",
            Category::Window, {"template", "skills", "team", "toolbox"}, false);
        add("hero_builds", "Hero Builds", "Hero teams: adds the heroes, loads their templates and sets their behaviour with one click.", "users",
            Category::Window, {"heroes", "template", "team", "toolbox"}, false);
        add("hotkeys", "Hotkeys", "Your own key or mouse button shortcuts: chat, use item, drop buff, target, move, dialog, show modules, pcons, builds, flag heroes.",
            "keyboard", Category::Window, {"keys", "macro", "shortcut", "toolbox"}, false, true);
        add("alcohol", "Alcohol", "Time left on your current alcohol level (lunars and salads filtered out).", "beer", Category::Widget, {"drunkard", "title", "toolbox"}, false);
        add("latency", "Latency", "Current and average ping; /ping posts it in party chat.", "signal", Category::Widget, {"ping", "lag", "toolbox"}, false);
        add("vanquish", "Vanquish", "Foes killed and total while vanquishing in Hard Mode.", "skull", Category::Widget, {"hm", "foes", "toolbox"}, false);
        add("damage", "Damage", "Damage, DPS, healing and condition/hex removals per party member (incl. pets, spirits, minions) as bars next to the party window, plus /dmg ranking.", "chart", Category::Widget, {"dps", "party", "healing", "pets", "toolbox"}, false);
        add("daily_quests", "Daily Quests", "Zaishen Mission/Bounty/Combat/Vanquish, Wanted, Vanguard, Nicholas and weekly bonuses for the next days. /zm /zb /zc /zv /nicholas /weekly.", "calendar", Category::Window, {"zaishen", "nicholas", "bonus", "toolbox"}, false);
        add("chat_commands", "Chat Commands", "Extra slash commands: /chest /deposit /withdraw /dialog /target /dropbuff /hm /nm /tick /enter /leave /load /scwiki /resize /fps /show /hide /gwr. /gwrhelp lists them.", "chat", Category::Tool, {"commands", "slash", "chat", "toolbox"}, true);
        add("minimap", "Minimap", "Radar with walkable area, agents by type, range circles, camera rotation, mouse wheel zoom and click to target.", "radar", Category::Widget, {"map", "compass", "radar", "toolbox"}, false);
        add("mission_map", "Mission Map", "Agents and your compass range drawn onto the game's mission map (U), click an agent to target it.", "compass", Category::Widget, {"map", "agents", "toolbox"}, false);
        add("world_map", "World Map", "World map (M) with all outposts and areas revealed, quest markers, elite skill capture bosses, outpost names, locked areas, your position, Ctrl+click to travel.", "globe", Category::Widget, {"map", "outposts", "quests", "elite", "capture", "travel", "toolbox"}, false);
        add("trade", "Trade", "Live Kamadan (or Ascalon) trade chat from kamadan.gwtoolbox.com with search and keyword alerts. /trade <text>.", "trade", Category::Window, {"kamadan", "wts", "wtb", "toolbox"}, false);
        add("market", "Market", "Items and buy/sell orders listed on gwmarket.net, live, with favourites.", "cart", Category::Window, {"gwmarket", "prices", "orders", "toolbox"}, false);
        add("account_inventory", "Account Inventory", "Remembers the items of all your characters and the shared storage; search everything at once.", "box", Category::Window, {"items", "characters", "storage", "search", "toolbox"}, false);
        add("texture_recorder", "Texture Recorder", "Finds the texture mod hash (GW.EXE_0x....dds) of anything on screen, character select included, and saves the texture as .dds to build your own texture mods.", "image", Category::Tool, {"texmod", "gmod", "texture", "dds", "hash", "toolbox"}, false);
        return m;
    }();
    return modules;
}

CatalogScan LoadCatalog(const std::filesystem::path& plugins_dir)
{
    CatalogScan scan;
    scan.modules = BuiltinModules();

    std::error_code ec;
    if (!std::filesystem::is_directory(plugins_dir, ec)) return scan;

    for (const auto& dir : std::filesystem::directory_iterator(plugins_dir, ec)) {
        if (!dir.is_directory()) continue;
        const auto manifest_path = dir.path() / L"plugin.json";
        if (!std::filesystem::exists(manifest_path, ec)) continue;

        PluginManifest manifest;
        std::string error;
        if (!json::ReadFile(manifest_path, manifest, &error)) {
            scan.errors.push_back(std::format("{}: {}", text::Narrow(manifest_path.wstring()), error));
            continue;
        }
        if (manifest.id.empty() || manifest.dll.empty()) {
            scan.errors.push_back(std::format("{}: \"id\" and \"dll\" are required", text::Narrow(manifest_path.wstring())));
            continue;
        }
        if (std::ranges::any_of(scan.modules, [&](const ModuleInfo& m) { return m.id == manifest.id; })) {
            scan.errors.push_back(std::format("{}: duplicate id \"{}\"", text::Narrow(manifest_path.wstring()), manifest.id));
            continue;
        }

        ModuleInfo info;
        info.id = manifest.id;
        info.name = manifest.name.empty() ? manifest.id : manifest.name;
        info.description = manifest.description;
        info.icon = manifest.icon;
        info.category = ParseCategory(manifest.category);
        info.tags = manifest.tags;
        info.author = manifest.author;
        info.version = manifest.version;
        info.builtin = false;
        info.default_enabled = manifest.default_enabled;
        info.gameplay = manifest.gameplay;
        info.dll = dir.path() / text::Widen(manifest.dll);
        scan.modules.push_back(std::move(info));
    }
    return scan;
}

bool MatchesSearch(const ModuleInfo& m, std::string_view query)
{
    const auto q = text::Trim(query);
    if (q.empty()) return true;
    if (text::ContainsIgnoreCase(m.name, q) || text::ContainsIgnoreCase(m.description, q) ||
        text::ContainsIgnoreCase(m.id, q) || text::ContainsIgnoreCase(CategoryName(m.category), q) ||
        text::ContainsIgnoreCase(m.author, q)) {
        return true;
    }
    return std::ranges::any_of(m.tags, [&](const std::string& t) { return text::ContainsIgnoreCase(t, q); });
}

}
