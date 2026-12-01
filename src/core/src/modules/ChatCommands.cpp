// Port of the most used GWToolbox++ ChatCommands (MIT). Every command is a normal
// Guild Wars slash command; /gwrhelp lists them.
#include "BuiltinModules.h"
#include "Core.h"
#include "ModuleManager.h"
#include "game/BuildLoader.h"
#include "game/GameText.h"
#include "game/GameUtil.h"
#include "game/Http.h"

#include <gwr/TextUtil.h>
#include <gwr/sdk/ModuleBase.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/GameEntities/Skill.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/EffectMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/ItemMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/MemoryMgr.h>
#include <GWCA/Managers/PartyMgr.h>
#include <GWCA/Managers/RenderMgr.h>

#include <imgui.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <vector>

namespace gwr::core {

inline namespace chatcommands_impl {

struct ChatCommandsSettings {};

struct CommandDef {
    const wchar_t* name;
    const char* help;
};

constexpr std::array kCommands = {
    CommandDef{L"chest", "Open your Xunlai storage (outposts)."},
    CommandDef{L"xunlai", "Same as /chest."},
    CommandDef{L"deposit", "/deposit [amount] - gold into storage (all if no amount)."},
    CommandDef{L"withdraw", "/withdraw [amount] - gold from storage (all if no amount)."},
    CommandDef{L"dialog", "/dialog <id> - send an NPC dialog id, e.g. /dialog 0x84."},
    CommandDef{L"target", "/target nearest|enemy|ally|<model id>|<name part> - select a target."},
    CommandDef{L"tgt", "Same as /target."},
    CommandDef{L"dropbuff", "/dropbuff [skill id|all] - drop your maintained enchantments."},
    CommandDef{L"hm", "Switch to hard mode."},
    CommandDef{L"nm", "Switch to normal mode."},
    CommandDef{L"tick", "Toggle your party ready tick."},
    CommandDef{L"enter", "Enter the mission or challenge of this outpost."},
    CommandDef{L"leave", "Leave your party."},
    CommandDef{L"load", "/load <template code> - load a skill template."},
    CommandDef{L"scwiki", "/scwiki <text> - search the Guild Wars Wiki."},
    CommandDef{L"resize", "/resize <width> <height> - resize the game window."},
    CommandDef{L"fps", "/fps <limit> - set the frame limit (0 = off)."},
    CommandDef{L"show", "/show <module> - show a GWR Tools widget or window."},
    CommandDef{L"hide", "/hide <module> - hide a GWR Tools widget or window."},
    CommandDef{L"gwr", "Open GWR Tools settings, /gwr bar toggles the Ctrl+F12 bar."},
    CommandDef{L"gwrhelp", "List these commands."},
};

std::wstring Joined(int argc, const LPWSTR* argv, int from)
{
    std::wstring out;
    for (int i = from; i < argc; ++i) {
        if (!out.empty()) out += L' ';
        out += argv[i];
    }
    return out;
}

void Info(const std::string& message)
{
    GW::Chat::WriteChat(GW::Chat::CHANNEL_GWCA1, text::Widen(message).c_str(), L"GWR Tools");
}

bool ParseNumber(const wchar_t* s, uint32_t* out)
{
    try {
        *out = static_cast<uint32_t>(std::stoul(s, nullptr, 0));
        return true;
    }
    catch (...) {
        return false;
    }
}

const ModuleInfo* FindModule(const std::wstring& query)
{
    const auto q = text::ToLowerAscii(text::Narrow(query));
    for (const auto& m : Modules().Catalog()) {
        if (text::ToLowerAscii(m.id) == q || text::ToLowerAscii(m.name) == q) return &m;
    }
    for (const auto& m : Modules().Catalog()) {
        if (text::ToLowerAscii(m.name).find(q) != std::string::npos) return &m;
    }
    return nullptr;
}

void Target(const std::wstring& arg)
{
    const auto* me = GW::Agents::GetControlledCharacter();
    const auto* agents = GW::Agents::GetAgentArray();
    if (!me || !agents) return;
    const auto lower = text::ToLowerAscii(text::Narrow(arg));
    uint32_t model = 0;
    const bool by_model = !lower.empty() && std::isdigit(static_cast<unsigned char>(lower[0])) && ParseNumber(arg.c_str(), &model);
    const GW::Agent* best = nullptr;
    float best_d = 0;
    for (const GW::Agent* a : *agents) {
        const auto* l = a ? a->GetAsAgentLiving() : nullptr;
        if (!l || a == me || l->GetIsDead()) continue;
        bool match;
        if (lower.empty() || lower == "nearest" || lower == "enemy") match = l->allegiance == GW::Constants::Allegiance::Enemy;
        else if (lower == "ally") match = l->allegiance == GW::Constants::Allegiance::Ally_NonAttackable;
        else if (by_model) match = l->player_number == model;
        else match = text::ToLowerAscii(game_text::AgentName(a->agent_id)).find(lower) != std::string::npos;
        if (!match) continue;
        const float d = game_util::Distance(me->pos.x, me->pos.y, a->pos.x, a->pos.y);
        if (!best || d < best_d) {
            best = a;
            best_d = d;
        }
    }
    if (!best) {
        Info("No matching target nearby");
        return;
    }
    const auto id = best->agent_id;
    GW::GameThread::Enqueue([id] { GW::Agents::ChangeTarget(id); });
}

void __cdecl OnCommand(GW::HookStatus*, const wchar_t* cmd_in, int argc, const LPWSTR* argv)
{
    const std::wstring cmd = argc > 0 ? argv[0] : (cmd_in ? cmd_in : L"");
    const std::wstring arg1 = argc > 1 ? argv[1] : L"";
    uint32_t number = 0;

    if (cmd == L"chest" || cmd == L"xunlai") {
        if (GW::Map::GetInstanceType() != GW::Constants::InstanceType::Outpost) return Info("Xunlai storage only opens in outposts");
        GW::GameThread::Enqueue([] { GW::Items::OpenXunlaiWindow(); });
    }
    else if (cmd == L"deposit") {
        const uint32_t amount = ParseNumber(arg1.c_str(), &number) ? number : 0;
        GW::GameThread::Enqueue([amount] { GW::Items::DepositGold(amount); });
    }
    else if (cmd == L"withdraw") {
        const uint32_t amount = ParseNumber(arg1.c_str(), &number) ? number : 0;
        GW::GameThread::Enqueue([amount] { GW::Items::WithdrawGold(amount); });
    }
    else if (cmd == L"dialog") {
        if (!ParseNumber(arg1.c_str(), &number)) return Info("Usage: /dialog <id>");
        GW::GameThread::Enqueue([number] { GW::Agents::SendDialog(number); });
    }
    else if (cmd == L"target" || cmd == L"tgt") {
        Target(Joined(argc, argv, 1));
    }
    else if (cmd == L"dropbuff") {
        const bool all = arg1.empty() || arg1 == L"all";
        if (!all && !ParseNumber(arg1.c_str(), &number)) return Info("Usage: /dropbuff [skill id|all]");
        const auto* buffs = GW::Effects::GetPlayerBuffs();
        if (!buffs) return;
        for (const auto& b : *buffs) {
            if (!all && static_cast<uint32_t>(b.skill_id) != number) continue;
            const auto id = b.buff_id;
            GW::GameThread::Enqueue([id] { GW::Effects::DropBuff(id); });
        }
    }
    else if (cmd == L"hm" || cmd == L"nm") {
        const bool hard = cmd == L"hm";
        GW::GameThread::Enqueue([hard] { GW::PartyMgr::SetHardMode(hard); });
    }
    else if (cmd == L"tick") {
        GW::GameThread::Enqueue([] { GW::PartyMgr::Tick(!GW::PartyMgr::GetIsPlayerTicked()); });
    }
    else if (cmd == L"enter") {
        GW::GameThread::Enqueue([] { GW::Map::EnterChallenge(); });
    }
    else if (cmd == L"leave") {
        GW::GameThread::Enqueue([] { GW::PartyMgr::LeaveParty(); });
    }
    else if (cmd == L"load") {
        std::string name, code;
        if (!build_loader::ParseChatBuild(text::Narrow(Joined(argc, argv, 1)), &name, &code)) return Info("Usage: /load <template code>");
        build_loader::LoadPlayer(code);
    }
    else if (cmd == L"scwiki") {
        const auto term = text::Narrow(Joined(argc, argv, 1));
        const auto url = term.empty() ? std::string("https://wiki.guildwars.com") : "https://wiki.guildwars.com/wiki/?search=" + http::UrlEncode(term, '+');
        ShellExecuteW(nullptr, L"open", text::Widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    else if (cmd == L"resize") {
        uint32_t w = 0, h = 0;
        if (argc < 3 || !ParseNumber(argv[1], &w) || !ParseNumber(argv[2], &h) || w < 640 || h < 480) return Info("Usage: /resize <width> <height> (at least 640 480)");
        if (const HWND hwnd = GW::MemoryMgr::GetGWWindowHandle()) {
            SetWindowPos(hwnd, nullptr, 0, 0, static_cast<int>(w), static_cast<int>(h), SWP_NOMOVE | SWP_NOZORDER);
        }
    }
    else if (cmd == L"fps") {
        if (!ParseNumber(arg1.c_str(), &number)) return Info(std::format("Frame limit: {}", GW::Render::GetFrameLimit()));
        GW::Render::SetFrameLimit(number);
    }
    else if (cmd == L"show" || cmd == L"hide") {
        const auto* m = FindModule(Joined(argc, argv, 1));
        if (!m) return Info("Unknown module. Names are shown in the GWR Tools settings.");
        auto& modules = Modules();
        auto& state = modules.GetProfile().modules[m->id];
        if (cmd == L"show") state.enabled = true;
        state.visible = cmd == L"show";
        modules.MarkProfileDirty();
        modules.ApplyProfile();
    }
    else if (cmd == L"gwr") {
        if (arg1 == L"bar") ToggleBar();
        else OpenSettings();
    }
    else if (cmd == L"gwrhelp") {
        for (const auto& c : kCommands) Info(std::format("/{} - {}", text::Narrow(c.name), c.help));
    }
}

class ChatCommands final : public sdk::ModuleBase<ChatCommandsSettings> {
public:
    ChatCommands() : ModuleBase("chat_commands") {}

    void __cdecl Initialize() override
    {
        for (const auto& c : kCommands) GW::Chat::CreateCommand(&entry_, c.name, OnCommand);
    }

    void __cdecl Terminate() override { GW::Chat::DeleteCommand(&entry_); }

    void __cdecl DrawSettings() override
    {
        if (ImGui::BeginTable("##cmds", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            for (const auto& c : kCommands) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("/%s", text::Narrow(c.name).c_str());
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", c.help);
            }
            ImGui::EndTable();
        }
        ImGui::TextDisabled("Other modules add their own: /tp (Travel), /dmg (Damage), /ping (Latency), /zm /zb ... (Daily Quests), /trade (Trade).");
    }

private:
    GW::HookEntry entry_;
};

}

sdk::IModule* CreateChatCommands()
{
    return new ChatCommands();
}

}
