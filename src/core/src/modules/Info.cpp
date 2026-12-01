#include "BuiltinModules.h"

#include <gwr/sdk/ModuleBase.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/GameEntities/Agent.h>
#include <GWCA/Managers/AgentMgr.h>
#include <GWCA/Managers/MapMgr.h>

#include <imgui.h>

#include <format>

namespace gwr::core {

inline namespace info_impl {

struct InfoSettings {};

class Info final : public sdk::ModuleBase<InfoSettings> {
public:
    Info() : ModuleBase("info") {}

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible) return;
        ImGui::SetNextWindowSize(ImVec2(300, 0), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Info##gwr", visible, ImGuiWindowFlags_AlwaysAutoResize)) {
            const bool loaded = GW::Map::GetIsMapLoaded();
            const auto type = GW::Map::GetInstanceType();
            const char* type_name = type == GW::Constants::InstanceType::Outpost      ? "Outpost"
                                    : type == GW::Constants::InstanceType::Explorable ? "Explorable"
                                                                                      : "Loading";
            if (ImGui::BeginTable("##info", 2, ImGuiTableFlags_SizingFixedFit)) {
                auto row = [](const char* key, const std::string& value) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", key);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(value.c_str());
                    if (ImGui::IsItemClicked()) ImGui::SetClipboardText(value.c_str());
                };
                row("Map", loaded ? std::to_string(static_cast<uint32_t>(GW::Map::GetMapID())) : "-");
                row("Instance", type_name);
                row("District", loaded ? std::to_string(GW::Map::GetDistrict()) : "-");
                row("Instance time", std::format("{} ms", GW::Map::GetInstanceTime()));
                if (const auto* me = GW::Agents::GetControlledCharacter()) {
                    row("Player", std::format("#{}  ({:.0f}, {:.0f})", me->agent_id, me->pos.x, me->pos.y));
                }
                if (const auto* t = GW::Agents::GetTarget()) {
                    row("Target", std::format("#{}  ({:.0f}, {:.0f})", t->agent_id, t->pos.x, t->pos.y));
                    if (const auto* living = t->GetAsAgentLiving()) {
                        row("Target model", std::to_string(living->player_number));
                    }
                }
                ImGui::EndTable();
            }
            ImGui::TextDisabled("Click a value to copy it.");
        }
        ImGui::End();
    }
};

}

sdk::IModule* CreateInfo()
{
    return new Info();
}

}
