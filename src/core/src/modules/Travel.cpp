// Port of GWToolbox++ TravelWindow (MIT): searchable outpost list, district choice,
// favourite buttons, retry when the district is full and the /tp chat command.
#include "BuiltinModules.h"
#include "game/GameText.h"

#include <gwr/TextUtil.h>
#include <gwr/sdk/ModuleBase.h>
#include <gwr/ui/Theme.h>
#include <gwr/ui/Widgets.h>

#include <GWCA/Constants/Constants.h>
#include <GWCA/Constants/Maps.h>
#include <GWCA/GameEntities/Map.h>
#include <GWCA/Managers/ChatMgr.h>
#include <GWCA/Managers/GameThreadMgr.h>
#include <GWCA/Managers/MapMgr.h>
#include <GWCA/Managers/UIMgr.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <map>
#include <optional>

namespace gwr::core {

inline namespace travel_impl {

using MapID = GW::Constants::MapID;
using District = GW::Constants::District;

struct Destination {
    uint32_t map_id = 0;
    int district = 0;  // index into kDistricts
};

struct TravelSettings {
    int district = 0;  // index into kDistricts, chosen in the window and used by /tp
    bool close_on_travel = false;
    bool retry_when_full = true;
    std::vector<Destination> favorites = {
        {static_cast<uint32_t>(MapID::Temple_of_the_Ages)},       {static_cast<uint32_t>(MapID::Domain_of_Anguish)},
        {static_cast<uint32_t>(MapID::Kamadan_Jewel_of_Istan_outpost)}, {static_cast<uint32_t>(MapID::Embark_Beach)},
        {static_cast<uint32_t>(MapID::Vloxs_Falls)},              {static_cast<uint32_t>(MapID::Gadds_Encampment_outpost)},
        {static_cast<uint32_t>(MapID::Great_Temple_of_Balthazar_outpost)}, {static_cast<uint32_t>(MapID::Lions_Arch_outpost)},
    };
    std::map<std::string, Destination> aliases = {
        {"toa", {static_cast<uint32_t>(MapID::Temple_of_the_Ages)}},
        {"doa", {static_cast<uint32_t>(MapID::Domain_of_Anguish)}},
        {"eee", {static_cast<uint32_t>(MapID::Embark_Beach), 4}},
        {"gtob", {static_cast<uint32_t>(MapID::Great_Temple_of_Balthazar_outpost)}},
        {"la", {static_cast<uint32_t>(MapID::Lions_Arch_outpost)}},
        {"eotn", {static_cast<uint32_t>(MapID::Eye_of_the_North_outpost)}},
        {"kc", {static_cast<uint32_t>(MapID::Kaineng_Center_outpost)}},
        {"kama", {static_cast<uint32_t>(MapID::Kamadan_Jewel_of_Istan_outpost)}},
        {"eb", {static_cast<uint32_t>(MapID::Embark_Beach)}},
    };
};

struct DistrictDef {
    const char* label;
    District district;
    int number;
    const char* shorthand;
};

constexpr std::array kDistricts = {
    DistrictDef{"Current district", District::Current, 0, ""},
    DistrictDef{"International", District::International, 0, "int"},
    DistrictDef{"American", District::American, 0, "ae"},
    DistrictDef{"American district 1", District::American, 1, "ae1"},
    DistrictDef{"Europe English", District::EuropeEnglish, 0, "ee"},
    DistrictDef{"Europe French", District::EuropeFrench, 0, "fr"},
    DistrictDef{"Europe German", District::EuropeGerman, 0, "de"},
    DistrictDef{"Europe Italian", District::EuropeItalian, 0, "it"},
    DistrictDef{"Europe Spanish", District::EuropeSpanish, 0, "es"},
    DistrictDef{"Europe Polish", District::EuropePolish, 0, "pl"},
    DistrictDef{"Europe Russian", District::EuropeRussian, 0, "ru"},
    DistrictDef{"Asia Korean", District::AsiaKorean, 0, "kr"},
    DistrictDef{"Asia Chinese", District::AsiaChinese, 0, "cn"},
    DistrictDef{"Asia Japanese", District::AsiaJapanese, 0, "jp"},
};

bool IsOutpost(MapID id)
{
    const auto* info = GW::Map::GetMapInfo(id);
    if (!info || !info->name_id) return false;
    switch (info->type) {
    case GW::RegionType::City:
    case GW::RegionType::Challenge:
    case GW::RegionType::CompetitiveMission:
    case GW::RegionType::CooperativeMission:
    case GW::RegionType::EliteMission:
    case GW::RegionType::MissionOutpost:
    case GW::RegionType::Outpost: return true;
    default: return false;
    }
}

bool IsPreSearing(MapID id)
{
    const auto* info = GW::Map::GetMapInfo(id);
    return info && info->region == GW::Region_Presearing;
}

class Travel;
Travel* g_travel = nullptr;

class Travel final : public sdk::ModuleBase<TravelSettings> {
public:
    Travel() : ModuleBase("travel") {}

    void __cdecl Initialize() override
    {
        g_travel = this;
        GW::Chat::CreateCommand(&chat_entry_, L"tp", OnChatCommand);
        GW::Chat::CreateCommand(&chat_entry_, L"travel", OnChatCommand);
        for (const auto msg : {GW::UI::UIMessage::kErrorMessage, GW::UI::UIMessage::kMapChange}) {
            GW::UI::RegisterUIMessageCallback(&ui_entry_, msg, [this](GW::HookStatus* status, GW::UI::UIMessage id, void* wparam, void*) {
                OnUIMessage(status, id, wparam);
            }, 0x100);
        }
    }

    void __cdecl Terminate() override
    {
        GW::Chat::DeleteCommand(&chat_entry_);
        GW::UI::RemoveUIMessageCallback(&ui_entry_);
        g_travel = nullptr;
    }

    void __cdecl Update(float) override
    {
        if (retry_at_ && std::chrono::steady_clock::now() >= *retry_at_) {
            retry_at_.reset();
            SendTravel(pending_);
        }
    }

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible) return;
        ImGui::SetNextWindowSize(ImVec2(320, 0), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Travel##gwr", visible)) {
            ImGui::End();
            return;
        }
        BuildList();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::Combo("##district", &settings_.district, [](void*, int i) { return kDistricts[static_cast<size_t>(i)].label; },
                         nullptr, static_cast<int>(kDistricts.size()))) {
            RequestSave();
        }
        ui::SearchBox("##travel_search", &search_, "Search outpost...", ImGui::GetContentRegionAvail().x);
        if (!search_.empty()) {
            ImGui::BeginChild("##results", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 8), ImGuiChildFlags_Borders);
            for (const auto id : Matches(search_, 40)) {
                const auto& name = game_text::MapName(static_cast<uint32_t>(id));
                const bool unlocked = GW::Map::GetIsMapUnlocked(id);
                if (!unlocked) ImGui::PushStyleColor(ImGuiCol_Text, ui::color::TextMuted);
                if (ImGui::Selectable(std::format("{}##{}", name, static_cast<uint32_t>(id)).c_str())) {
                    TravelTo({static_cast<uint32_t>(id), settings_.district});
                    search_.clear();
                }
                if (!unlocked) ImGui::PopStyleColor();
                if (ImGui::BeginPopupContextItem()) {
                    if (ImGui::MenuItem("Add to favourites")) {
                        settings_.favorites.push_back({static_cast<uint32_t>(id), 0});
                        RequestSave();
                    }
                    ImGui::EndPopup();
                }
            }
            ImGui::EndChild();
        }

        const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        int remove = -1;
        for (size_t i = 0; i < settings_.favorites.size(); ++i) {
            const auto& fav = settings_.favorites[i];
            if (i % 2) ImGui::SameLine();
            auto name = game_text::MapName(fav.map_id);
            if (name.empty() || name == " ") name = std::format("Map {}", fav.map_id);
            if (fav.district > 0) name += std::format(" ({})", kDistricts[static_cast<size_t>(fav.district)].shorthand);
            if (ImGui::Button(std::format("{}##fav{}", name, i).c_str(), ImVec2(w, 0))) {
                TravelTo({fav.map_id, fav.district > 0 ? fav.district : settings_.district});
            }
            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::MenuItem("Remove")) remove = static_cast<int>(i);
                ImGui::EndPopup();
            }
        }
        if (remove >= 0) {
            settings_.favorites.erase(settings_.favorites.begin() + remove);
            RequestSave();
        }
        if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost && ImGui::SmallButton("+ Current outpost as favourite")) {
            settings_.favorites.push_back({static_cast<uint32_t>(GW::Map::GetMapID()), 0});
            RequestSave();
        }
        if (pending_.map_id && retrying_) {
            if (ImGui::Button(std::format("Stop retrying {}", game_text::MapName(pending_.map_id)).c_str())) StopRetry();
        }
        ImGui::TextDisabled("Right click: add/remove favourites · /tp <name|alias> [ae|ee|de|...]");
        ImGui::End();
        if (close_requested_) {
            *visible = false;
            close_requested_ = false;
        }
    }

    void __cdecl DrawSettings() override
    {
        bool c = false;
        c |= ImGui::Checkbox("Close the window after travelling", &settings_.close_on_travel);
        c |= ui::CheckboxHelp("Retry when the district is full", &settings_.retry_when_full, "Keeps trying every second until it works or you press Stop.");
        ImGui::SeparatorText("/tp aliases");
        std::string remove;
        for (auto& [alias, dest] : settings_.aliases) {
            ImGui::PushID(alias.c_str());
            ImGui::Text("%-8s", alias.c_str());
            ImGui::SameLine();
            ImGui::TextUnformatted(game_text::MapName(dest.map_id).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("X")) remove = alias;
            ImGui::PopID();
        }
        if (!remove.empty()) {
            settings_.aliases.erase(remove);
            c = true;
        }
        ImGui::SetNextItemWidth(80);
        ImGui::InputTextWithHint("##alias", "alias", &new_alias_);
        ImGui::SameLine();
        if (ImGui::Button("Add current outpost") && !new_alias_.empty() && GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost) {
            settings_.aliases[text::ToLowerAscii(new_alias_)] = {static_cast<uint32_t>(GW::Map::GetMapID()), 0};
            new_alias_.clear();
            c = true;
        }
        if (c) RequestSave();
    }

    // /tp <alias|outpost name> [district]
    void HandleCommand(int argc, const LPWSTR* argv)
    {
        if (argc < 2) {
            sdk::Toast(sdk::LogLevel::Info, "Usage: /tp <outpost or alias> [district: ae ae1 int ee fr de it es pl ru kr cn jp]");
            return;
        }
        std::vector<std::string> words;
        for (int i = 1; i < argc; ++i) words.push_back(text::ToLowerAscii(text::Narrow(argv[i])));
        int district = settings_.district;
        if (words.size() > 1) {
            const auto it = std::ranges::find_if(kDistricts, [&](const DistrictDef& d) { return *d.shorthand && words.back() == d.shorthand; });
            if (it != kDistricts.end()) {
                district = static_cast<int>(it - kDistricts.begin());
                words.pop_back();
            }
        }
        std::string query;
        for (const auto& w : words) query += (query.empty() ? "" : " ") + w;
        if (const auto alias = settings_.aliases.find(query); alias != settings_.aliases.end()) {
            TravelTo({alias->second.map_id, alias->second.district > 0 ? alias->second.district : district});
            return;
        }
        BuildList();
        const auto found = Matches(query, 1);
        if (found.empty()) {
            sdk::Toast(sdk::LogLevel::Warn, "No outpost matches \"" + query + "\"");
            return;
        }
        TravelTo({static_cast<uint32_t>(found.front()), district});
    }

protected:
    void OnSettingsLoaded() override
    {
        settings_.district = std::clamp(settings_.district, 0, static_cast<int>(kDistricts.size()) - 1);
    }

private:
    static void __cdecl OnChatCommand(GW::HookStatus*, const wchar_t*, int argc, const LPWSTR* argv)
    {
        if (g_travel) g_travel->HandleCommand(argc, argv);
    }

    void OnUIMessage(GW::HookStatus* status, GW::UI::UIMessage id, void* wparam)
    {
        if (id == GW::UI::UIMessage::kMapChange) {
            StopRetry();
            return;
        }
        // 0xb25 = "That district is full. Please select another."
        const auto* msg = static_cast<GW::UI::UIPacket::kErrorMessage*>(wparam);
        if (!(retrying_ && settings_.retry_when_full && msg && msg->message && *msg->message == 0xb25)) return;
        status->blocked = true;
        retry_at_ = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    }

    void BuildList()
    {
        if (!outposts_.empty()) return;
        for (uint32_t i = 1; i < static_cast<uint32_t>(MapID::Count); ++i) {
            const auto id = static_cast<MapID>(i);
            if (IsOutpost(id)) outposts_.push_back(id);
        }
    }

    std::vector<MapID> Matches(const std::string& query, size_t limit) const
    {
        std::vector<MapID> starts, contains;
        std::vector<std::string> seen;
        const bool pre = IsPreSearing(GW::Map::GetMapID());
        for (const auto id : outposts_) {
            if (IsPreSearing(id) != pre) continue;
            const auto& name = game_text::MapName(static_cast<uint32_t>(id));
            if (name.empty() || name == " " || std::ranges::find(seen, name) != seen.end()) continue;
            const auto lower = text::ToLowerAscii(name);
            if (lower.starts_with(query)) starts.push_back(id);
            else if (lower.find(query) != std::string::npos) contains.push_back(id);
            else continue;
            seen.push_back(name);
        }
        auto by_name = [](MapID a, MapID b) { return game_text::MapName(static_cast<uint32_t>(a)) < game_text::MapName(static_cast<uint32_t>(b)); };
        std::ranges::sort(starts, by_name);
        std::ranges::sort(contains, by_name);
        starts.insert(starts.end(), contains.begin(), contains.end());
        if (starts.size() > limit) starts.resize(limit);
        return starts;
    }

    void TravelTo(const Destination& dest)
    {
        const auto id = static_cast<MapID>(dest.map_id);
        if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Loading || !dest.map_id) return;
        if (!GW::Map::GetIsMapUnlocked(id)) {
            sdk::Toast(sdk::LogLevel::Warn, "This character has not unlocked " + game_text::MapName(dest.map_id));
            return;
        }
        const auto& d = kDistricts[static_cast<size_t>(std::clamp(dest.district, 0, static_cast<int>(kDistricts.size()) - 1))];
        if (GW::Map::GetInstanceType() == GW::Constants::InstanceType::Outpost && GW::Map::GetMapID() == id && d.district == District::Current) {
            sdk::Toast(sdk::LogLevel::Info, "You are already there");
            return;
        }
        pending_ = dest;
        retrying_ = true;
        SendTravel(dest);
        if (settings_.close_on_travel) close_requested_ = true;
    }

    static void SendTravel(const Destination& dest)
    {
        const auto& d = kDistricts[static_cast<size_t>(std::clamp(dest.district, 0, static_cast<int>(kDistricts.size()) - 1))];
        const auto id = static_cast<MapID>(dest.map_id);
        const auto district = d.district;
        const int number = d.number;
        GW::GameThread::Enqueue([id, district, number] { GW::Map::Travel(id, district, number); });
    }

    void StopRetry()
    {
        retrying_ = false;
        retry_at_.reset();
    }

    GW::HookEntry chat_entry_;
    GW::HookEntry ui_entry_;
    std::vector<MapID> outposts_;
    std::string search_;
    std::string new_alias_;
    Destination pending_{};
    bool retrying_ = false;
    bool close_requested_ = false;
    std::optional<std::chrono::steady_clock::time_point> retry_at_;
};

}

sdk::IModule* CreateTravel()
{
    return new Travel();
}

}
