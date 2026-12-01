#include "Party.h"

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameEntities/Party.h>
#include <GWCA/GameEntities/Player.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/PartyMgr.h>
#include <GWCA/Managers/PlayerMgr.h>
#include <GWCA/Managers/SkillbarMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace gwr::healbot::party {

std::vector<uint32_t> MemberAgentIds()
{
    std::vector<uint32_t> ids;
    const GW::PartyInfo* info = GW::PartyMgr::GetPartyInfo();
    if (!info) return ids;
    auto add = [&](uint32_t id) {
        if (id && std::ranges::find(ids, id) == ids.end()) ids.push_back(id);
    };
    for (const auto& player : info->players) {
        if (const auto* p = GW::PlayerMgr::GetPlayerByID(player.login_number)) add(p->agent_id);
        for (const auto& hero : info->heroes) {
            if (hero.owner_player_id == player.login_number) add(hero.agent_id);
        }
    }
    for (const auto& hench : info->henchmen) add(hench.agent_id);
    return ids;
}

std::optional<ScreenRect> HealthBarsRect()
{
    // Same frame path GWToolbox uses for its party-window widgets.
    GW::UI::Frame* party = GW::UI::GetFrameByLabel(L"Party");
    if (!party || !party->IsVisible()) return std::nullopt;
    GW::UI::Frame* bars = nullptr;
    if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost) {
        auto* f = GW::UI::GetChildFrame(party, 1);
        f = f ? GW::UI::GetChildFrame(f, 8) : nullptr;
        f = f ? GW::UI::GetChildFrame(f, 0) : nullptr;
        f = f ? GW::UI::GetChildFrame(f, 0) : nullptr;
        bars = f ? GW::UI::GetChildFrame(f, 0) : nullptr;
    }
    else {
        auto* f = GW::UI::GetChildFrame(party, 0);
        f = f ? GW::UI::GetChildFrame(f, 0) : nullptr;
        bars = f ? GW::UI::GetChildFrame(f, 0) : nullptr;
    }
    if (!bars || !bars->IsVisible()) return std::nullopt;
    const GW::UI::Frame* area = bars->relation.GetParent();
    if (!area) area = bars;
    const auto tl = area->position.GetTopLeftOnScreen(party);
    const auto br = area->position.GetBottomRightOnScreen(party);
    const auto* vp = ImGui::GetMainViewport();
    const ScreenRect r{std::round(tl.x) + vp->Pos.x, std::round(tl.y) + vp->Pos.y, std::round(br.x - tl.x), std::round(br.y - tl.y)};
    if (r.w <= 4 || r.h <= 4) return std::nullopt;
    return r;
}

Instance CurrentInstance()
{
    switch (GW::Map::GetInstanceType()) {
    case GW::Constants::InstanceType::Outpost: return Instance::Outpost;
    case GW::Constants::InstanceType::Explorable: return Instance::Explorable;
    default: return Instance::Loading;
    }
}

void SelectTarget(uint32_t agent_id)
{
    GW::Agents::ChangeTarget(agent_id);
}

bool UseSkill(int slot_1_to_8, uint32_t agent_id)
{
    return GW::SkillbarMgr::UseSkill(static_cast<uint32_t>(std::clamp(slot_1_to_8, 1, 8) - 1), agent_id);
}

}
