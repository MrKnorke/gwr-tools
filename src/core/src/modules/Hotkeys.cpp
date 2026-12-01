// Port of GWToolbox++ HotkeysWindow / TBHotkey (MIT). Each hotkey: a key combination
// (keyboard or mouse 3-5), conditions (instance type, maps, profession) and one action.
// Hotkeys can also fire when you enter an outpost or explorable area.
#include "BuiltinModules.h"
#include "Core.h"
#include "ModuleManager.h"
#include "PconsApi.h"
#include "game/BuildLoader.h"
#include "game/GameText.h"
#include "game/GameUtil.h"

#include <gwr/KeyCombo.h>
#include <gwr/TextUtil.h>
#include <gwr/sdk/ModuleBase.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameContainers/GamePos.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Item.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/EffectMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/PartyMgr.h>
#include <GWCA/Managers/SkillbarMgr.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <deque>
#include <format>
#include <mutex>
#include <sstream>

namespace gwr::core {

inline namespace hotkeys_impl {

enum class Action : int { SendChat, UseItem, DropUseBuff, TargetNpc, Move, Dialog, ToggleModule, Pcons, LoadBuild, FlagHero, Count };

constexpr std::array<const char*, static_cast<size_t>(Action::Count)> kActionNames = {
    "Send chat", "Use item", "Drop or use buff", "Target NPC", "Move to", "Send dialog", "Show/hide module", "Pcons on/off", "Load build", "Flag hero"};

constexpr const char* kInstanceNames[] = {"Anywhere", "Outposts", "Explorable areas"};
constexpr const char* kToggleModes[] = {"Toggle", "On", "Off"};
constexpr const char* kProfessionNames[] = {"Any", "Warrior", "Ranger", "Monk", "Necromancer", "Mesmer", "Elementalist", "Assassin", "Ritualist", "Paragon", "Dervish"};

struct Hotkey {
    std::string label;
    std::string keys;
    bool active = true;
    bool block_game = true;
    bool on_enter_outpost = false;
    bool on_enter_explorable = false;
    int instance = 0;    // 0 any, 1 outpost, 2 explorable
    int profession = 0;  // 0 any
    std::string map_ids;  // comma separated, empty = any map

    int action = 0;
    std::string text;     // chat text (first char may be a channel: ! @ # $ % /), build code
    std::string ids;      // item model ids, skill id, npc model id, dialog id (hex ok)
    float x = 0, y = 0;   // move target
    bool to_target = false;
    std::string module;   // module id for ToggleModule
    int mode = 0;         // toggle / on / off
    int hero = 0;         // 0 all heroes, 1..7
};

struct HotkeysSettings {
    std::vector<Hotkey> hotkeys;
    bool show_message = true;
};

std::vector<uint32_t> ParseIds(const std::string& text)
{
    std::vector<uint32_t> out;
    std::stringstream ss(text);
    std::string token;
    while (std::getline(ss, token, ',')) {
        token = std::string(gwr::text::Trim(token));
        if (token.empty()) continue;
        try {
            out.push_back(static_cast<uint32_t>(std::stoul(token, nullptr, 0)));
        }
        catch (...) {
        }
    }
    return out;
}

std::string Describe(const Hotkey& h)
{
    if (!h.label.empty()) return h.label;
    switch (static_cast<Action>(h.action)) {
    case Action::SendChat: return "Chat: " + h.text;
    case Action::UseItem: return "Use item " + h.ids;
    case Action::DropUseBuff: return "Drop/use buff " + game_text::SkillName(ParseIds(h.ids).empty() ? 0 : ParseIds(h.ids)[0]);
    case Action::TargetNpc: return "Target NPC " + h.ids;
    case Action::Move: return h.to_target ? std::string("Move to target") : std::format("Move to {:.0f}, {:.0f}", h.x, h.y);
    case Action::Dialog: return "Dialog " + h.ids;
    case Action::ToggleModule: return std::format("{} {}", kToggleModes[std::clamp(h.mode, 0, 2)], h.module);
    case Action::Pcons: return std::format("Pcons {}", kToggleModes[std::clamp(h.mode, 0, 2)]);
    case Action::LoadBuild: return "Load build " + h.text;
    case Action::FlagHero: return h.hero == 0 ? std::string("Flag all heroes at target") : std::format("Flag hero {} at target", h.hero);
    case Action::Count: break;
    }
    return "?";
}

class Hotkeys final : public sdk::ModuleBase<HotkeysSettings> {
public:
    Hotkeys() : ModuleBase("hotkeys") {}

    void OnSettingsLoaded() override { RebuildCombos(); }

    bool __cdecl WndProc(uint32_t message, uintptr_t wparam, intptr_t lparam) override
    {
        const uint32_t vk = keys::VirtualKeyFromMessage(message, wparam);
        if (!vk) return false;
        const bool repeat = (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && (lparam & (1 << 30));
        if (recording_ >= 0) {
            if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LWIN) return true;
            if (vk == VK_ESCAPE) {
                recording_ = -1;
                return true;
            }
            if (static_cast<size_t>(recording_) < settings_.hotkeys.size()) {
                settings_.hotkeys[static_cast<size_t>(recording_)].keys = keys::DescribePressed(vk, lparam);
                RebuildCombos();
                RequestSave();
            }
            recording_ = -1;
            return true;
        }
        if (repeat || GW::Chat::GetIsTyping() || ImGui::GetIO().WantTextInput) return false;
        bool block = false;
        for (size_t i = 0; i < settings_.hotkeys.size() && i < combos_.size(); ++i) {
            const auto& h = settings_.hotkeys[i];
            if (!h.active || !keys::Matches(combos_[i], vk) || !ConditionsMet(h)) continue;
            Queue(i);
            block |= h.block_game;
        }
        return block;
    }

    void __cdecl Update(float) override
    {
        const auto type = GW::Map::GetInstanceType();
        const auto map = static_cast<uint32_t>(GW::Map::GetMapID());
        if (type != GW::Constants::InstanceType::Loading && (map != last_map_ || type != last_type_) && GW::Agents::GetControlledCharacter()) {
            last_map_ = map;
            last_type_ = type;
            for (size_t i = 0; i < settings_.hotkeys.size(); ++i) {
                const auto& h = settings_.hotkeys[i];
                const bool fire = (h.on_enter_outpost && type == GW::Constants::InstanceType::Outpost) ||
                                  (h.on_enter_explorable && type == GW::Constants::InstanceType::Explorable);
                if (h.active && fire && ConditionsMet(h)) Queue(i);
            }
        }
        std::deque<size_t> run;
        {
            std::scoped_lock lock(mutex_);
            run.swap(queue_);
        }
        for (const auto i : run) {
            if (i < settings_.hotkeys.size()) Execute(settings_.hotkeys[i]);
        }
    }

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible) return;
        ImGui::SetNextWindowSize(ImVec2(520, 420), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Hotkeys##gwr", visible)) {
            ImGui::End();
            return;
        }
        if (ui::PrimaryButton("Add hotkey", "plus")) {
            settings_.hotkeys.push_back({});
            open_ = static_cast<int>(settings_.hotkeys.size() - 1);
            RebuildCombos();
            RequestSave();
        }
        ImGui::SameLine();
        ui::TextSecondary("Hotkeys do nothing while you type in chat.");
        ImGui::Separator();

        bool changed = false;
        int remove = -1, move_up = -1;
        for (size_t i = 0; i < settings_.hotkeys.size(); ++i) {
            auto& h = settings_.hotkeys[i];
            ImGui::PushID(static_cast<int>(i));
            changed |= ImGui::Checkbox("##active", &h.active);
            ImGui::SameLine();
            const bool valid = i < combos_.size() && combos_[i].valid();
            const auto header = std::format("{}  {}###hk", h.keys.empty() ? "(no key)" : h.keys, Describe(h));
            if (!valid && !h.keys.empty()) ImGui::PushStyleColor(ImGuiCol_Text, ui::color::Error);
            if (open_ == static_cast<int>(i)) ImGui::SetNextItemOpen(true);
            const bool open = ImGui::CollapsingHeader(header.c_str());
            if (!valid && !h.keys.empty()) ImGui::PopStyleColor();
            if (open) {
                ImGui::Indent();
                changed |= DrawEditor(h, i, &remove, &move_up);
                ImGui::Unindent();
            }
            ImGui::PopID();
        }
        open_ = -1;
        if (move_up > 0) {
            std::swap(settings_.hotkeys[static_cast<size_t>(move_up)], settings_.hotkeys[static_cast<size_t>(move_up) - 1]);
            changed = true;
        }
        if (remove >= 0) {
            settings_.hotkeys.erase(settings_.hotkeys.begin() + remove);
            changed = true;
        }
        if (changed) {
            RebuildCombos();
            RequestSave();
        }
        ImGui::End();
    }

    void __cdecl DrawSettings() override
    {
        if (ImGui::Checkbox("Show a message when a hotkey fires", &settings_.show_message)) RequestSave();
        ImGui::Text("%zu hotkeys. Edit them in the Hotkeys window.", settings_.hotkeys.size());
    }

private:
    bool DrawEditor(Hotkey& h, size_t i, int* remove, int* move_up)
    {
        bool c = false;
        ImGui::SetNextItemWidth(180);
        c |= ImGui::InputTextWithHint("##keys", "e.g. Strg+F5, Mouse4", &h.keys);
        ImGui::SameLine();
        if (ImGui::Button(recording_ == static_cast<int>(i) ? "Press a key... (Esc)" : "Record")) recording_ = static_cast<int>(i);
        ImGui::SameLine();
        c |= ImGui::Checkbox("Block key in game", &h.block_game);
        c |= ImGui::InputTextWithHint("Label", "optional", &h.label);

        ImGui::SetNextItemWidth(200);
        c |= ImGui::Combo("Action", &h.action, kActionNames.data(), static_cast<int>(kActionNames.size()));
        switch (static_cast<Action>(h.action)) {
        case Action::SendChat:
            c |= ImGui::InputTextWithHint("Message", "/stuck, #party text, !all chat", &h.text);
            break;
        case Action::UseItem:
            c |= ImGui::InputTextWithHint("Item model ids", "e.g. 22752, 28431", &h.ids);
            ui::HelpTooltip("Uses the first matching item in your bags. Model ids are on the wiki or in the Info module.");
            break;
        case Action::DropUseBuff:
            c |= ImGui::InputTextWithHint("Skill id", "e.g. 925 (Recall)", &h.ids);
            ui::TextSecondary("Drops the maintained enchantment if it is up, otherwise casts it on your target.");
            break;
        case Action::TargetNpc:
            c |= ImGui::InputTextWithHint("NPC model id", "Info module: Target model", &h.ids);
            break;
        case Action::Move:
            c |= ImGui::Checkbox("Move to current target", &h.to_target);
            if (!h.to_target) {
                c |= ImGui::InputFloat("X", &h.x, 0, 0, "%.0f");
                c |= ImGui::InputFloat("Y", &h.y, 0, 0, "%.0f");
                if (ImGui::SmallButton("Use my position")) {
                    if (const auto* me = GW::Agents::GetControlledCharacter()) {
                        h.x = me->pos.x;
                        h.y = me->pos.y;
                        c = true;
                    }
                }
            }
            break;
        case Action::Dialog:
            c |= ImGui::InputTextWithHint("Dialog id", "e.g. 0x84", &h.ids);
            break;
        case Action::ToggleModule: {
            auto& modules = Modules();
            const auto& catalog = modules.Catalog();
            const auto current = std::ranges::find(catalog, h.module, &ModuleInfo::id);
            if (ImGui::BeginCombo("Module", current != catalog.end() ? current->name.c_str() : "(choose)")) {
                for (const auto& m : catalog) {
                    if (ImGui::Selectable(m.name.c_str(), m.id == h.module)) {
                        h.module = m.id;
                        c = true;
                    }
                }
                ImGui::EndCombo();
            }
            c |= ImGui::Combo("Mode", &h.mode, kToggleModes, 3);
            break;
        }
        case Action::Pcons:
            c |= ImGui::Combo("Mode", &h.mode, kToggleModes, 3);
            break;
        case Action::LoadBuild:
            c |= ImGui::InputTextWithHint("Template code", "or [Name;code]", &h.text);
            break;
        case Action::FlagHero:
            c |= ImGui::SliderInt("Hero (0 = all)", &h.hero, 0, 7);
            ui::TextSecondary("Flags at your target's position. Without a target the flag is removed.");
            break;
        case Action::Count: break;
        }

        ImGui::SeparatorText("Only when");
        ImGui::SetNextItemWidth(160);
        c |= ImGui::Combo("Where", &h.instance, kInstanceNames, 3);
        ImGui::SetNextItemWidth(160);
        c |= ImGui::Combo("Profession", &h.profession, kProfessionNames, 11);
        c |= ImGui::InputTextWithHint("Map ids", "empty = every map", &h.map_ids);
        c |= ImGui::Checkbox("Also fire when entering an outpost", &h.on_enter_outpost);
        c |= ImGui::Checkbox("Also fire when entering an explorable area", &h.on_enter_explorable);

        if (ImGui::SmallButton("Run now")) Queue(i);
        ImGui::SameLine();
        if (i > 0 && ImGui::SmallButton("Move up")) *move_up = static_cast<int>(i);
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete")) *remove = static_cast<int>(i);
        ImGui::Spacing();
        return c;
    }

    void RebuildCombos()
    {
        combos_.clear();
        for (const auto& h : settings_.hotkeys) combos_.push_back(keys::ParseCombo(h.keys));
    }

    void Queue(size_t i)
    {
        std::scoped_lock lock(mutex_);
        queue_.push_back(i);
    }

    static bool ConditionsMet(const Hotkey& h)
    {
        const auto type = GW::Map::GetInstanceType();
        if (type == GW::Constants::InstanceType::Loading) return false;
        if (h.instance == 1 && type != GW::Constants::InstanceType::Outpost) return false;
        if (h.instance == 2 && type != GW::Constants::InstanceType::Explorable) return false;
        if (h.profession > 0) {
            const auto* me = GW::Agents::GetControlledCharacter();
            if (!me || static_cast<int>(me->primary) != h.profession) return false;
        }
        if (!h.map_ids.empty()) {
            const auto ids = ParseIds(h.map_ids);
            if (std::ranges::find(ids, static_cast<uint32_t>(GW::Map::GetMapID())) == ids.end()) return false;
        }
        return true;
    }

    void Notify(const Hotkey& h) const
    {
        if (settings_.show_message) sdk::Toast(sdk::LogLevel::Debug, "Hotkey: " + Describe(h));
    }

    void Execute(const Hotkey& h)
    {
        const auto ids = ParseIds(h.ids);
        switch (static_cast<Action>(h.action)) {
        case Action::SendChat: {
            if (h.text.empty()) return;
            const char first = h.text.front();
            const bool has_channel = std::string_view("!@#$%/").find(first) != std::string_view::npos;
            game_util::QueueChat(has_channel ? first : '!', text::Widen(has_channel ? h.text.substr(1) : h.text));
            break;
        }
        case Action::UseItem: {
            GW::Bag** bags = GW::Items::GetBagArray();
            if (!bags) return;
            for (auto b = static_cast<size_t>(GW::Constants::Bag::Backpack); b <= static_cast<size_t>(GW::Constants::Bag::Equipment_Pack); ++b) {
                if (!bags[b] || !bags[b]->items.valid()) continue;
                for (const GW::Item* item : bags[b]->items) {
                    if (item && std::ranges::find(ids, item->model_id) != ids.end()) {
                        GW::Items::UseItem(item);
                        Notify(h);
                        return;
                    }
                }
            }
            sdk::Toast(sdk::LogLevel::Warn, "Hotkey: item not found in your bags");
            return;
        }
        case Action::DropUseBuff: {
            if (ids.empty()) return;
            const auto skill = static_cast<GW::Constants::SkillID>(ids[0]);
            if (const auto* buff = GW::Effects::GetPlayerBuffBySkillId(skill)) {
                GW::Effects::DropBuff(buff->buff_id);
            }
            else {
                const int slot = GW::SkillbarMgr::GetSkillSlot(skill);
                if (slot < 0) {
                    sdk::Toast(sdk::LogLevel::Warn, "Hotkey: that skill is not on your bar");
                    return;
                }
                GW::SkillbarMgr::UseSkill(static_cast<uint32_t>(slot), GW::Agents::GetTargetId());
            }
            break;
        }
        case Action::TargetNpc: {
            if (ids.empty()) return;
            const auto* me = GW::Agents::GetControlledCharacter();
            const auto* agents = GW::Agents::GetAgentArray();
            if (!me || !agents) return;
            const GW::Agent* best = nullptr;
            float best_d = 0;
            for (const GW::Agent* a : *agents) {
                const auto* living = a ? a->GetAsAgentLiving() : nullptr;
                if (!living || living->GetIsDead() || std::ranges::find(ids, static_cast<uint32_t>(living->player_number)) == ids.end()) continue;
                const float d = game_util::Distance(me->pos.x, me->pos.y, a->pos.x, a->pos.y);
                if (!best || d < best_d) {
                    best = a;
                    best_d = d;
                }
            }
            if (!best) {
                sdk::Toast(sdk::LogLevel::Warn, "Hotkey: no such NPC nearby");
                return;
            }
            GW::Agents::ChangeTarget(best);
            break;
        }
        case Action::Move: {
            float x = h.x, y = h.y;
            if (h.to_target) {
                const auto* t = GW::Agents::GetTarget();
                if (!t) return;
                x = t->pos.x;
                y = t->pos.y;
            }
            GW::Agents::Move(x, y);
            break;
        }
        case Action::Dialog:
            if (!ids.empty()) GW::Agents::SendDialog(ids[0]);
            break;
        case Action::ToggleModule: {
            if (h.module.empty()) return;
            auto& modules = Modules();
            auto& state = modules.GetProfile().modules[h.module];
            state.visible = h.mode == 0 ? !state.visible : h.mode == 1;
            modules.MarkProfileDirty();
            break;
        }
        case Action::Pcons:
            if (!pcons_api::Available()) {
                sdk::Toast(sdk::LogLevel::Warn, "Hotkey: the Pcons module is not enabled");
                return;
            }
            pcons_api::SetMasterEnabled(h.mode == 0 ? !pcons_api::MasterEnabled() : h.mode == 1);
            sdk::Toast(sdk::LogLevel::Info, pcons_api::MasterEnabled() ? "Pcons enabled" : "Pcons disabled");
            return;
        case Action::LoadBuild: {
            std::string name, code;
            if (build_loader::ParseChatBuild(h.text, &name, &code)) build_loader::LoadPlayer(code);
            break;
        }
        case Action::FlagHero: {
            const auto* t = GW::Agents::GetTarget();
            if (!t) {
                if (h.hero == 0) GW::PartyMgr::UnflagAll();
                else GW::PartyMgr::UnflagHero(static_cast<uint32_t>(h.hero));
            }
            else if (h.hero == 0) {
                GW::PartyMgr::FlagAll(GW::GamePos(t->pos.x, t->pos.y, t->pos.zplane));
            }
            else {
                GW::PartyMgr::FlagHero(static_cast<uint32_t>(h.hero), GW::GamePos(t->pos.x, t->pos.y, t->pos.zplane));
            }
            break;
        }
        case Action::Count: return;
        }
        Notify(h);
    }

    std::vector<keys::Combo> combos_;
    std::mutex mutex_;
    std::deque<size_t> queue_;
    int recording_ = -1;
    int open_ = -1;
    uint32_t last_map_ = 0;
    GW::Constants::InstanceType last_type_ = GW::Constants::InstanceType::Loading;
};

}

sdk::IModule* CreateHotkeys()
{
    return new Hotkeys();
}

}
